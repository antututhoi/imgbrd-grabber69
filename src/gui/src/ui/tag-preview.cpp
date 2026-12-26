#include "ui/tag-preview.h"
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>
#include "extras69.h"
#include "models/image.h"
#include "models/page.h"
#include "models/profile.h"
#include "models/site.h"
#include "network/network-reply.h"
#include "tabs/search-tab.h"
#include "tags/tag-stylist.h"
#include "ui/ui-colors.h"

static const int THUMB = 118;
static const int COUNT = 9;


TagPreview::TagPreview(Profile *profile, const Tag &tag, Site *site, SearchTab *tab, const QList<SearchTab*> &tabs, QWidget *parent)
	: PopupBox(parent), m_profile(profile)
{
	const QString name = tag.text();
	const UiColors &c = uiColors();
	Extras69 *extras = Extras69::get(profile);
	TagStylist stylist(profile);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(16, 13, 16, 14);
	layout->setSpacing(9);

	auto *title = new QLabel(QString(name).replace('_', ' ').toHtmlEscaped(), this);
	title->setObjectName("panelTitle");
	title->setStyleSheet("color: " + stylist.color(stylist.styleKey(tag)).name());
	title->setWordWrap(true);
	title->setMaximumWidth(3 * THUMB + 12);
	layout->addWidget(title);

	m_status = new QLabel(tr("Loading from %1...").arg(site->name()), this);
	m_status->setObjectName("panelInfo");
	layout->addWidget(m_status);

	m_grid = new QGridLayout();
	m_grid->setSpacing(6);
	for (int i = 0; i < COUNT; ++i) {
		auto *label = new QLabel(this);
		label->setObjectName("previewThumb");
		label->setFixedSize(THUMB, THUMB);
		label->setAlignment(Qt::AlignCenter);
		m_grid->addWidget(label, i / 3, i % 3);
	}
	layout->addLayout(m_grid);

	auto addButton = [&](QHBoxLayout *row, const QString &icon, const QString &text, const std::function<void()> &action, bool main = false) {
		auto *button = new QPushButton(icon69(icon, main ? c.onAccent : c.onTonal), text, this);
		if (main) {
			button->setObjectName("mainAction");
		}
		button->setFocusPolicy(Qt::TabFocus);
		connect(button, &QPushButton::clicked, this, [this, action]() {
			action();
			close();
		});
		row->addWidget(button);
	};
	auto *first = new QHBoxLayout();
	addButton(first, "search", tr("Search"), [this, name]() { emit open(name); }, true);
	addButton(first, "plus", tr("New tab"), [this, name]() { emit openInNewTab(name); });
	layout->addLayout(first);
	auto *second = new QHBoxLayout();
	addButton(second, "plus", tr("Add"), [this, name]() { emit changeSearch(name, QString()); });
	addButton(second, "minus", tr("Exclude"), [this, name]() { emit changeSearch(name, "-"); });
	const bool marked = extras->markedTags().contains(name);
	addButton(second, marked ? "starFull" : "star", marked ? tr("Unmark") : tr("Mark"), [extras, name, marked]() { extras->setMarked(name, !marked); });
	const bool pinned = extras->pinnedTags().contains(name);
	addButton(second, "pin", pinned ? tr("Unpin") : tr("Pin"), [extras, name, pinned]() { extras->setPinned(name, !pinned); });
	layout->addLayout(second);

	// Tabs which already use it
	int found = 0;
	for (SearchTab *other : tabs) {
		if (other == tab || !other->tags().split(' ', Qt::SkipEmptyParts).contains(name)) {
			continue;
		}
		if (found++ == 0) {
			auto *label = new QLabel(tr("Tabs with this tag"), this);
			label->setObjectName("panelInfo");
			layout->addWidget(label);
		}
		if (found > 4) {
			break;
		}
		auto *button = new QPushButton(QFontMetrics(font()).elidedText(other->tags(), Qt::ElideRight, 3 * THUMB - 40), this);
		button->setObjectName("segment");
		QPointer<SearchTab> pointer(other);
		connect(button, &QPushButton::clicked, this, [this, pointer]() {
			if (pointer != nullptr) {
				emit goToTab(pointer);
			}
			close();
		});
		layout->addWidget(button);
	}

	m_page = QSharedPointer<Page>(new Page(profile, site, profile->getSites().values(), SearchQuery(QStringList { name }), 1, COUNT + 3, QStringList(), false, nullptr), &QObject::deleteLater);
	connect(m_page.data(), &Page::finishedLoading, this, &TagPreview::loaded);
	connect(m_page.data(), &Page::failedLoading, this, &TagPreview::loaded);
	m_page->load();
}

void TagPreview::showAt(const QPoint &pos)
{
	adjustSize();
	const QRect screen = parentWidget()->screen()->availableGeometry();
	QPoint corner(pos.x() - width() - 14, pos.y() - height() / 3);
	if (corner.x() < screen.left()) {
		corner.setX(pos.x() + 14);
	}
	corner.setX(qMin(corner.x(), screen.right() - width() - 6));
	corner.setY(qBound(screen.top() + 6, corner.y(), qMax(screen.top() + 6, screen.bottom() - height() - 6)));
	move(corner);
	show();
}

void TagPreview::loaded(Page *page)
{
	const auto &images = page->images();
	if (images.isEmpty()) {
		m_status->setText(tr("No picture found on %1").arg(page->site()->name()));
		return;
	}
	const int total = page->imagesCount();
	m_status->setText(total > 0 ? tr("%1 pictures on %2").arg(QLocale().toString(total), page->site()->name()) : page->site()->name());

	for (int i = 0; i < qMin(COUNT, images.count()); ++i) {
		const QSharedPointer<Image> img = images[i];
		auto *label = qobject_cast<QLabel*>(m_grid->itemAtPosition(i / 3, i % 3)->widget());
		Site *site = img->parentSite();
		NetworkReply *reply = site->get(site->fixUrl(img->url(Image::Size::Thumbnail).toString()), Site::QueryType::Thumbnail, img->parentUrl(), "preview");
		connect(reply, &NetworkReply::finished, label, [reply, label]() {
			reply->deleteLater();
			QPixmap pixmap;
			if (reply->error() != NetworkReply::NetworkError::NoError || !pixmap.loadFromData(reply->readAll())) {
				return;
			}
			const qreal ratio = label->devicePixelRatioF();
			const int size = qRound(THUMB * ratio);
			const QPixmap scaled = pixmap.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
			QPixmap rounded(size, size);
			rounded.fill(Qt::transparent);
			QPainter painter(&rounded);
			painter.setRenderHint(QPainter::Antialiasing);
			QPainterPath clip;
			clip.addRoundedRect(QRectF(0, 0, size, size), 10 * ratio, 10 * ratio);
			painter.setClipPath(clip);
			painter.drawPixmap((size - scaled.width()) / 2, (size - scaled.height()) / 4, scaled);
			painter.end();
			rounded.setDevicePixelRatio(ratio);
			label->setPixmap(rounded);
		});
	}
}
