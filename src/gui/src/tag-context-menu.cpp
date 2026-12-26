#include "tag-context-menu.h"
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QProcess>
#include "functions.h"
#include "models/profile.h"
#include "models/site.h"
#include "tags/tag.h"
#include "ui/menu-row.h"
#include "ui/ui-colors.h"


TagContextMenu::TagContextMenu(QString tag, QList<Tag> allTags, QUrl browserUrl, Profile *profile, QList<Site *> sites, bool setImage, QWidget *parent)
	: QMenu(parent), m_tag(std::move(tag)), m_allTags(std::move(allTags)), m_browserUrl(std::move(browserUrl)), m_profile(profile), m_sites(std::move(sites))
{
	const bool favorite = profile->getFavorites().contains(Favorite(m_tag));
	const bool later = profile->getKeptForLater().contains(m_tag, Qt::CaseInsensitive);
	const bool blacklisted = profile->getBlacklist().contains(m_tag);
	const bool siteBlacklisted = !m_sites.isEmpty() && profile->getBlacklist().contains({ "website:" + m_sites[0]->url(), m_tag });

	// What is used all the time
	auto *row = new MenuRow(this);
	row->add("tabPlus", tr("Open in a new tab"), [this]() { openInNewTab(); });
	row->add(favorite ? "starFull" : "star", favorite ? tr("Remove from favorites") : tr("Add to favorites"), [this, favorite]() {
		if (favorite) {
			unfavorite();
		} else {
			this->favorite();
		}
	}, favorite ? QColor("#ffc83d") : QColor());
	row->add("clock", later ? tr("Don't keep for later") : tr("Keep for later"), [this, later]() {
		if (later) {
			unviewitlater();
		} else {
			viewitlater();
		}
	}, later ? QColor("#ffc83d") : QColor());
	row->add("ban", blacklisted ? tr("Don't blacklist") : tr("Blacklist"), [this, blacklisted]() {
		if (blacklisted) {
			unblacklist();
		} else {
			blacklist();
		}
	}, blacklisted ? QColor("#ff5b5b") : QColor());
	row->add("copy", tr("Copy tag"), [this]() { copyTagToClipboard(); });

	addAction(menuIcon69("window"), tr("Open in a new window"), this, SLOT(openInNewWindow()));
	if (!browserUrl.isEmpty()) {
		addAction(menuIcon69("browser"), tr("Open in browser"), this, SLOT(openInBrowser()));
	}
	if (favorite && setImage) {
		addAction(menuIcon69("image"), tr("Choose as image"), this, SLOT(setfavorite()));
	}

	// Hide the pictures or only the tag
	QMenu *hide = addMenu(menuIcon69("eyeOff"), tr("Hide"));
	auto addSwitch = [hide](const QString &text, const QString &tooltip, bool on) {
		QAction *action = hide->addAction(text);
		action->setCheckable(true);
		action->setChecked(on);
		action->setToolTip(tooltip);
		return action;
	};
	hide->setToolTipsVisible(true);
	connect(addSwitch(tr("Blacklist"), tr("Pictures with this tag are hidden or marked"), blacklisted), &QAction::triggered, this, blacklisted ? &TagContextMenu::unblacklist : static_cast<void (TagContextMenu::*)()>(&TagContextMenu::blacklist));
	if (!m_sites.isEmpty()) {
		connect(addSwitch(tr("Blacklist on this site only"), QString(), siteBlacklisted), &QAction::triggered, this, siteBlacklisted ? &TagContextMenu::unblacklistSite : static_cast<void (TagContextMenu::*)()>(&TagContextMenu::blacklistSite));
	}
	const bool ignored = profile->getIgnored().contains(m_tag, Qt::CaseInsensitive);
	connect(addSwitch(tr("Ignore"), tr("The tag is grey in the lists and never used in file names"), ignored), &QAction::triggered, this, ignored ? &TagContextMenu::unignore : static_cast<void (TagContextMenu::*)()>(&TagContextMenu::ignore));
	const bool removed = profile->getRemovedTags().contains(m_tag);
	connect(addSwitch(tr("Remove"), tr("The tag is not shown at all"), removed), &QAction::triggered, this, removed ? &TagContextMenu::unremove : static_cast<void (TagContextMenu::*)()>(&TagContextMenu::remove));

	// Copy
	if (!m_allTags.isEmpty()) {
		QMenu *copy = addMenu(menuIcon69("copy"), tr("Copy"));
		copy->addAction(menuIcon69("tag"), tr("This tag"), this, SLOT(copyTagToClipboard()));
		copy->addAction(menuIcon69("tag"), tr("All the tags"), this, SLOT(copyAllTagsToClipboard()));
		copy->addAction(menuIcon69("tag"), tr("All the tags with their type"), this, SLOT(copyAllTagsWithNamespacesToClipboard()));
	}
}

void TagContextMenu::favorite()
{
	Favorite fav(m_tag);
	fav.setSites(m_sites);
	m_profile->addFavorite(fav);
	emit setFavoriteImage();
}
void TagContextMenu::setfavorite()
{
	emit setFavoriteImage();
}
void TagContextMenu::unfavorite()
{
	m_profile->removeFavorite(Favorite(m_tag));
}

void TagContextMenu::viewitlater()
{
	m_profile->addKeptForLater(m_tag);
}
void TagContextMenu::unviewitlater()
{
	m_profile->removeKeptForLater(m_tag);
}

void TagContextMenu::ignore()
{
	m_profile->addIgnored(m_tag);
}
void TagContextMenu::unignore()
{
	m_profile->removeIgnored(m_tag);
}

void TagContextMenu::remove()
{
	m_profile->getRemovedTags().add(m_tag);
}
void TagContextMenu::unremove()
{
	m_profile->getRemovedTags().remove(m_tag);
}

void TagContextMenu::blacklist()
{
	m_profile->addBlacklistedTag(m_tag);
}
void TagContextMenu::blacklistSite()
{
	for (const Site *site : qAsConst(m_sites)) {
		m_profile->addBlacklistedTags({ "website:" + site->url(), m_tag });
	}
}
void TagContextMenu::unblacklist()
{
	m_profile->removeBlacklistedTag(m_tag);
}
void TagContextMenu::unblacklistSite()
{
	for (const Site *site : qAsConst(m_sites)) {
		m_profile->removeBlacklistedTags({ "website:" + site->url(), m_tag });
	}
}

void TagContextMenu::openInNewTab()
{
	emit openNewTab(m_tag);
}
void TagContextMenu::openInNewWindow()
{
	#if !defined(QT_NO_PROCESS)
		QProcess::startDetached(qApp->arguments().at(0), QStringList(m_tag));
	#endif
}
void TagContextMenu::openInBrowser()
{
	QDesktopServices::openUrl(m_browserUrl);
}
void TagContextMenu::copyTagToClipboard()
{
	QApplication::clipboard()->setText(m_tag);
}
void TagContextMenu::copyAllTagsToClipboard()
{
	QStringList tags;
	tags.reserve(m_allTags.count());
	for (const Tag &tag : qAsConst(m_allTags)) {
		tags.append(tag.text());
	}

	QApplication::clipboard()->setText(tags.join(' '));
}
void TagContextMenu::copyAllTagsWithNamespacesToClipboard()
{
	QStringList tags;
	tags.reserve(m_allTags.count());
	for (const Tag &tag : qAsConst(m_allTags)) {
		const QString nspace = !tag.type().isUnknown() ? tag.type().name() + ":" : QString();
		tags.append(nspace + tag.text());
	}

	QApplication::clipboard()->setText(tags.join(' '));
}
