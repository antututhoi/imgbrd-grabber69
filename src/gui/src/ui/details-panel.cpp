#include "ui/details-panel.h"
#include <QButtonGroup>
#include <QDateTime>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>
#include <functional>
#include "extras69.h"
#include "functions.h"
#include "models/image.h"
#include "models/profile.h"
#include "models/site.h"
#include "site-extras.h"
#include "tag-context-menu.h"
#include "ui/menu-row.h"
#include "ui/tag-cloud.h"
#include "ui/ui-colors.h"


PictureBox::PictureBox(QWidget *parent)
	: QWidget(parent)
{
	setCursor(Qt::PointingHandCursor);
	QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	policy.setHeightForWidth(true);
	setSizePolicy(policy);
}

void PictureBox::setPixmap(const QPixmap &pixmap, const QSize &shape)
{
	m_pixmap = pixmap;
	m_shape = shape.isEmpty() ? pixmap.size() : shape;
	updateGeometry();
	update();
}

bool PictureBox::hasHeightForWidth() const
{ return true; }
int PictureBox::heightForWidth(int width) const
{
	if (m_shape.isEmpty()) {
		return 0;
	}
	return qMin(360, qRound(static_cast<double>(width) * m_shape.height() / m_shape.width()));
}
QSize PictureBox::sizeHint() const
{ return { 220, heightForWidth(qMax(100, width())) }; }

void PictureBox::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	if (m_shape.isEmpty()) {
		return;
	}
	const UiColors &c = uiColors();
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	painter.setPen(Qt::NoPen);
	painter.setBrush(c.surf);
	painter.drawRoundedRect(QRectF(rect()), 14, 14);
	if (!m_pixmap.isNull()) {
		const QSizeF size = QSizeF(m_shape).scaled(QSizeF(this->size()), Qt::KeepAspectRatio);
		const QRectF target((width() - size.width()) / 2, (height() - size.height()) / 2, size.width(), size.height());
		QPainterPath clip;
		clip.addRoundedRect(target, 14, 14);
		painter.setClipPath(clip);
		painter.drawPixmap(target, m_pixmap, QRectF(m_pixmap.rect()));
	}
}

void PictureBox::mouseReleaseEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && rect().contains(event->pos())) {
		emit clicked();
	}
}


DetailsPanel::DetailsPanel(Profile *profile, QWidget *parent)
	: QWidget(parent), m_profile(profile)
{
	setObjectName("detailsPanel");
	setMinimumWidth(200);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(4, 4, 6, 4);
	layout->setSpacing(8);

	// Picture / Page tags
	auto *modes = new QHBoxLayout();
	modes->setSpacing(4);
	auto *group = new QButtonGroup(this);
	auto addMode = [&](const QString &text) {
		auto *button = new QPushButton(text, this);
		button->setObjectName("segment");
		button->setCheckable(true);
		button->setFocusPolicy(Qt::TabFocus);
		group->addButton(button);
		modes->addWidget(button, 1);
		return button;
	};
	m_buttonPage = addMode(tr("Page tags"));
	m_buttonPicture = addMode(tr("Picture"));
	m_buttonComments = addMode(tr("Comments"));
	m_buttonComments->hide();
	// The page tags first, or what was chosen the last time
	m_mode = profile->getSettings()->value("Interface/detailsPicture", false).toBool() ? Picture : PageTags;
	auto choose = [this](Mode mode) {
		m_profile->getSettings()->setValue("Interface/detailsPicture", mode == Picture);
		m_backToPage = false;
		setMode(mode);
	};
	connect(m_buttonPicture, &QPushButton::clicked, this, [choose]() { choose(Picture); });
	connect(m_buttonPage, &QPushButton::clicked, this, [choose]() { choose(PageTags); });
	connect(m_buttonComments, &QPushButton::clicked, this, [this]() { setMode(Comments); });
	layout->addLayout(modes);

	m_scroll = new QScrollArea(this);
	m_scroll->setObjectName("detailsScroll");
	m_scroll->setWidgetResizable(true);
	m_scroll->setFrameShape(QFrame::NoFrame);
	m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *content = new QWidget(m_scroll);
	content->setObjectName("detailsContent");
	auto *column = new QVBoxLayout(content);
	column->setContentsMargins(0, 0, 4, 0);
	column->setSpacing(9);

	m_picture = new PictureBox(content);
	column->addWidget(m_picture);
	m_title = new QLabel(content);
	m_title->setObjectName("panelTitle");
	m_title->setTextInteractionFlags(Qt::TextSelectableByMouse);
	column->addWidget(m_title);
	m_info = new QLabel(content);
	m_info->setObjectName("panelInfo");
	m_info->setWordWrap(true);
	column->addWidget(m_info);

	m_actions = new QWidget(content);
	auto *actions = new QHBoxLayout(m_actions);
	actions->setContentsMargins(0, 0, 0, 0);
	actions->setSpacing(6);
	m_download = new QPushButton(tr("Download"), m_actions);
	m_download->setObjectName("mainAction");
	m_like = new QPushButton(m_actions);
	m_like->setToolTip(tr("Like"));
	m_openImage = new QPushButton(m_actions);
	m_openImage->setToolTip(tr("Open the picture"));
	m_browser = new QPushButton(m_actions);
	m_browser->setToolTip(tr("Open in browser"));
	for (QPushButton *button : { m_download, m_like, m_openImage, m_browser }) {
		button->setFocusPolicy(Qt::TabFocus);
		actions->addWidget(button, button == m_download ? 1 : 0);
	}
	column->addWidget(m_actions);

	m_hint = new QLabel(content);
	m_hint->setObjectName("panelInfo");
	m_hint->setWordWrap(true);
	column->addWidget(m_hint);

	m_comments = new QLabel(content);
	m_comments->setWordWrap(true);
	m_comments->setTextFormat(Qt::RichText);
	m_comments->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_comments->hide();
	column->addWidget(m_comments);

	m_tags = new TagCloud(profile, content);
	column->addWidget(m_tags);
	column->addStretch(1);
	m_scroll->setWidget(content);
	layout->addWidget(m_scroll, 1);

	auto openImage = [this]() {
		if (!m_image.isNull() && !m_locked) {
			emit this->openImage(m_image);
		}
	};
	connect(m_picture, &PictureBox::clicked, this, openImage);
	connect(m_openImage, &QPushButton::clicked, this, openImage);
	connect(m_download, &QPushButton::clicked, this, [this]() {
		if (!m_image.isNull()) {
			emit saveImage(m_image);
		}
	});
	connect(m_like, &QPushButton::clicked, this, [this]() {
		if (!m_image.isNull()) {
			Extras69 *extras = Extras69::get(m_profile);
			extras->setLiked(m_image, !extras->isLiked(m_image));
		}
	});
	connect(Extras69::get(profile), &Extras69::likedChanged, this, &DetailsPanel::refreshIcons);
	connect(Extras69::get(profile), &Extras69::tagsChanged, this, &DetailsPanel::refresh);
	connect(m_browser, &QPushButton::clicked, this, [this]() {
		if (m_image != nullptr) {
			QDesktopServices::openUrl(m_image->pageUrl());
		}
	});
	connect(m_tags, &TagCloud::tagClicked, this, &DetailsPanel::open);
	connect(m_tags, &TagCloud::tagNewTab, this, &DetailsPanel::openInNewTab);
	connect(m_tags, &TagCloud::tagMenu, this, &DetailsPanel::tagMenu);

	// A short delay, so moving the mouse from a picture to this panel does not change it
	m_hoverTimer = new QTimer(this);
	m_hoverTimer->setSingleShot(true);
	m_hoverTimer->setInterval(180);
	connect(m_hoverTimer, &QTimer::timeout, this, &DetailsPanel::showHovered);

	refreshIcons();
	refresh();
}

void DetailsPanel::refreshIcons()
{
	const UiColors &c = uiColors();
	m_download->setIcon(icon69("download", c.onAccent));
	m_openImage->setIcon(icon69("image"));
	m_browser->setIcon(icon69("browser"));
	const bool liked = !m_image.isNull() && Extras69::get(m_profile)->isLiked(m_image);
	m_like->setIcon(liked ? icon69("heartFull", QColor("#ff5b7f")) : icon69("heart"));
}

void DetailsPanel::changeEvent(QEvent *event)
{
	if (event->type() == QEvent::StyleChange) {
		QTimer::singleShot(0, this, [this]() {
			refreshIcons();
			refresh();
		});
	}
	QWidget::changeEvent(event);
}

void DetailsPanel::setMode(Mode mode)
{
	m_mode = mode;
	m_scroll->verticalScrollBar()->setValue(0);
	refresh();
}

DetailsPanel::Mode DetailsPanel::mode() const
{ return m_mode == PageTags && m_tab == nullptr ? Picture : m_mode; }

void DetailsPanel::setPage(QWidget *page)
{
	if (m_page == page) {
		return;
	}
	auto *tab = qobject_cast<SearchTab*>(page);
	if (tab == nullptr) {
		tabChanged(nullptr);
	}
	m_page = page;
}

void DetailsPanel::lockImage(const QSharedPointer<Image> &img, const QPixmap &pixmap)
{
	const bool same = m_image == img;
	m_locked = true;
	m_hoverTimer->stop();
	m_image = img;
	m_pixmap = pixmap;
	if (m_mode == PageTags) {
		m_backToPage = true; // when the viewer is closed
		setMode(Picture);
	} else {
		refresh();
	}
	if (!same) {
		m_scroll->verticalScrollBar()->setValue(0);
	}
}
void DetailsPanel::unlockImage()
{
	m_locked = false;
	if (m_backToPage) {
		m_backToPage = false;
		setMode(PageTags);
	} else {
		refresh();
	}
}

// Comments are only asked when they are looked at
void DetailsPanel::loadComments()
{
	if (m_image.isNull() || m_commentsOf == m_image.data()) {
		return;
	}
	const auto img = m_image;
	m_commentsOf = img.data();
	m_comments->setText(tr("Loading the comments..."));
	SiteExtras::comments(img, this, [this, img](bool ok, const QList<SiteComment> &comments) {
		if (img != m_image) {
			return;
		}
		if (!ok) {
			m_comments->setText(tr("The site did not send the comments. Some sites need an account (Options > Sources)."));
			return;
		}
		if (comments.isEmpty()) {
			m_comments->setText(tr("No comments."));
			return;
		}
		const UiColors &c = uiColors();
		QString html;
		for (const SiteComment &comment : comments) {
			html += QStringLiteral("<p style='margin:0 0 3px 0'><b style='color:%1'>%2</b> <span style='color:%3; font-size:8pt'>%4%5</span></p><p style='margin:0 0 14px 0'>%6</p>")
				.arg(c.accent.name(), comment.author.isEmpty() ? tr("Anonymous") : comment.author.toHtmlEscaped(), c.dim.name(), comment.date.toHtmlEscaped(),
					comment.score != 0 ? QStringLiteral(" · ") + (comment.score > 0 ? "+" : "") + QString::number(comment.score) : QString(),
					comment.body.toHtmlEscaped().replace("\n", "<br/>"));
		}
		m_comments->setText(html);
	});
}

void DetailsPanel::tabChanged(SearchTab *tab)
{
	if (tab != nullptr && m_tab == tab && m_page == tab) {
		return;
	}
	m_page = tab;
	if (m_tagsConnection) {
		disconnect(m_tagsConnection);
	}
	if (m_picturesConnection) {
		disconnect(m_picturesConnection);
	}
	if (m_destroyedConnection) {
		disconnect(m_destroyedConnection);
	}
	m_tab = tab;
	m_hoverTimer->stop();
	m_image.clear();
	m_nextImage.clear();
	m_pixmap = QPixmap();
	if (tab != nullptr) {
		m_tagsConnection = connect(tab, &SearchTab::tagsChanged, this, [this]() {
			// A new search starts: forget the picture of the old one
			if (m_tab != nullptr && m_tab->results().isEmpty() && !m_tab->hasImage(m_image)) {
				m_image.clear();
				m_pixmap = QPixmap();
			}
			refresh();
		});
		m_picturesConnection = connect(tab, &SearchTab::previewsChanged, this, &DetailsPanel::updatePicture);
		m_destroyedConnection = connect(tab, &QObject::destroyed, this, [this]() {
			m_hoverTimer->stop();
			m_image.clear();
			m_nextImage.clear();
			m_pixmap = QPixmap();
			m_tab = nullptr;
			refresh();
		});
	}
	refresh();
}

void DetailsPanel::hoverImage(const QSharedPointer<Image> &img, const QPixmap &pixmap)
{
	if (m_locked || sender() != m_page || !isVisible()) {
		return;
	}
	m_nextImage = img;
	m_nextPixmap = pixmap;
	m_hoverTimer->start();
}

void DetailsPanel::showHovered()
{
	// Only if the mouse is still over the pictures, not on its way to this panel
	if (m_locked || m_nextImage.isNull() || rect().contains(mapFromGlobal(QCursor::pos()))) {
		return;
	}
	const bool same = m_image == m_nextImage;
	m_image = m_nextImage;
	m_pixmap = m_tab != nullptr ? m_tab->pictureOf(m_image) : m_nextPixmap;
	if (mode() != PageTags) {
		refresh();
		if (!same) {
			m_scroll->verticalScrollBar()->setValue(0);
		}
	}
}

// The picture can arrive (or become sharper) after the details are shown
void DetailsPanel::updatePicture()
{
	if (m_tab == nullptr || m_image.isNull()) {
		return;
	}
	const QPixmap pixmap = m_tab->pictureOf(m_image);
	if (pixmap.cacheKey() != m_pixmap.cacheKey()) {
		m_pixmap = pixmap;
		m_picture->setPixmap(m_pixmap, m_image->size());
	}
}

void DetailsPanel::refresh()
{
	const QList<Tag> pageTags = m_tab != nullptr ? m_tab->results() : QList<Tag>();
	m_buttonPage->setVisible(m_tab != nullptr);
	const bool canComment = !m_image.isNull() && m_image->id() != 0 && !m_image->isGallery() && SiteExtras::hasComments(m_image->parentSite());
	m_buttonComments->setVisible(canComment);
	const bool comments = m_mode == Comments && canComment;
	const bool picture = mode() != PageTags && !m_image.isNull();
	(comments ? m_buttonComments : (mode() == PageTags ? m_buttonPage : m_buttonPicture))->setChecked(true);

	m_picture->setVisible(picture);
	m_title->setVisible(picture);
	m_info->setVisible(picture);
	m_actions->setVisible(picture);
	m_hint->setVisible(!picture);
	m_comments->setVisible(comments);
	m_tags->setVisible(!comments);
	m_tags->setActive(m_tab != nullptr ? m_tab->tags().split(' ', Qt::SkipEmptyParts) : QStringList());

	if (!picture) {
		if (pageTags.isEmpty()) {
			m_hint->setText(tr("Search something, then move the mouse over a picture to see its details and tags here."));
		} else {
			m_hint->setText(mode() == PageTags ? tr("Tags on this page") : tr("Move the mouse over a picture to see its details. Tags on this page:"));
		}
		m_tags->setTags(pageTags);
		return;
	}

	const QSize size = m_image->size();
	m_picture->setVisible(!m_locked); // the viewer already shows it
	m_picture->setPixmap(m_pixmap, size);
	m_openImage->setVisible(!m_locked);
	refreshIcons();
	if (comments) {
		loadComments();
	}

	const QString name = m_image->name();
	m_title->setText(!name.isEmpty() ? name : (m_image->id() != 0 ? QStringLiteral("#%1").arg(m_image->id()) : m_image->parentSite()->name()));
	m_title->setWordWrap(!name.isEmpty());

	QStringList info;
	if (!size.isEmpty()) {
		info.append(QStringLiteral("%1 × %2").arg(size.width()).arg(size.height()));
	}
	if (m_image->fileSize() > 0) {
		info.append(formatFilesize(m_image->fileSize()));
	}
	if (!m_image->extension().isEmpty() && !m_image->isGallery()) {
		info.append(m_image->extension().toUpper());
	}
	const QString rating = m_image->token<QString>("rating");
	if (!rating.isEmpty()) {
		info.append(rating.left(1).toUpper() + rating.mid(1));
	}
	const QString score = m_image->token<QString>("score");
	if (!score.isEmpty()) {
		info.append(tr("Score %1").arg(score));
	}
	const QDateTime date = m_image->createdAt();
	if (date.isValid()) {
		info.append(QLocale().toString(date.toLocalTime().date(), QLocale::ShortFormat));
	}
	info.append(m_image->parentSite()->name());
	m_info->setText(info.join(QStringLiteral("  ·  ")).toHtmlEscaped());

	m_download->setVisible(!m_image->isGallery());
	m_browser->setVisible(!m_image->pageUrl().isEmpty());
	m_tags->setTags(m_image->tags(), pageTags);
}

void DetailsPanel::changeSearch(const QString &tag, const QString &prefix)
{
	if (m_tab == nullptr) {
		return;
	}
	QStringList tags = m_tab->tags().split(' ', Qt::SkipEmptyParts);
	tags.removeAll(tag);
	tags.removeAll("-" + tag);
	if (prefix != "remove") {
		tags.append(prefix + tag);
	}
	m_tab->setTags(tags.join(' '));
}

void DetailsPanel::tagMenu(const QString &tag)
{
	if (m_tab == nullptr && m_image.isNull()) {
		return;
	}
	const QList<Tag> tags = mode() != PageTags && !m_image.isNull() ? m_image->tags() : (m_tab != nullptr ? m_tab->results() : QList<Tag>());
	const QList<Site*> sites = m_tab != nullptr ? m_tab->loadSites() : QList<Site*> { m_image->parentSite() };
	TagContextMenu menu(tag, tags, QUrl(), m_profile, sites, false, this);
	connect(&menu, &TagContextMenu::openNewTab, this, [this, tag]() { emit openInNewTab(tag); });

	QAction *first = MenuRow::placeForMore(&menu);
	const QStringList search = m_tab == nullptr ? QStringList() : m_tab->tags().split(' ', Qt::SkipEmptyParts);
	auto insert = [&](const QString &icon, const QString &text, const QString &prefix) {
		auto *action = new QAction(menuIcon69(icon), text, &menu);
		connect(action, &QAction::triggered, this, [this, tag, prefix]() { changeSearch(tag, prefix); }, Qt::QueuedConnection);
		menu.insertAction(first, action);
	};
	Site *site = mode() != PageTags && !m_image.isNull() ? m_image->parentSite() : (sites.isEmpty() ? nullptr : sites.first());
	if (site != nullptr) {
		Tag full(tag);
		for (const Tag &known : tags) {
			if (known.text() == tag) {
				full = known;
			}
		}
		auto *preview = new QAction(menuIcon69("image"), tr("Preview..."), &menu);
		connect(preview, &QAction::triggered, this, [this, full, site]() { emit previewTag(full, site); }, Qt::QueuedConnection);
		menu.insertAction(first, preview);
		menu.insertSeparator(first);
	}
	if (m_tab != nullptr) {
		if (!search.contains(tag)) {
			insert("plus", tr("Add to this search"), "");
		} else {
			insert("close", tr("Remove from this search"), "remove");
		}
		if (!search.contains("-" + tag)) {
			insert("minus", tr("Exclude from this search"), "-");
		}
		menu.insertSeparator(first);
	}
	Extras69 *extras = Extras69::get(m_profile);
	auto insertToggle = [&](const QString &icon, const QString &text, const std::function<void()> &action) {
		auto *item = new QAction(menuIcon69(icon), text, &menu);
		connect(item, &QAction::triggered, this, action, Qt::QueuedConnection);
		menu.insertAction(first, item);
	};
	const bool marked = extras->markedTags().contains(tag);
	const bool pinned = extras->pinnedTags().contains(tag);
	insertToggle(marked ? "starFull" : "star", marked ? tr("Don't mark this tag anymore") : tr("Mark pictures with this tag"), [=]() { extras->setMarked(tag, !marked); });
	insertToggle("pin", pinned ? tr("Unpin this tag") : tr("Pin under the search field"), [=]() { extras->setPinned(tag, !pinned); });
	menu.insertSeparator(first);
	menu.exec(QCursor::pos());
	refresh(); // a tag can have become a favorite, blacklisted...
}
