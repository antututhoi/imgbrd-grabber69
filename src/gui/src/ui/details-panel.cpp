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
#include <QTimer>
#include <QVBoxLayout>
#include "functions.h"
#include "models/image.h"
#include "models/profile.h"
#include "models/site.h"
#include "tag-context-menu.h"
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
		button->setFocusPolicy(Qt::NoFocus);
		group->addButton(button);
		modes->addWidget(button, 1);
		return button;
	};
	m_buttonPicture = addMode(tr("Picture"));
	m_buttonPage = addMode(tr("Page tags"));
	m_buttonPicture->setChecked(true);
	connect(m_buttonPicture, &QPushButton::clicked, this, [this]() { m_pageMode = false; refresh(); });
	connect(m_buttonPage, &QPushButton::clicked, this, [this]() { m_pageMode = true; refresh(); });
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
	m_openImage = new QPushButton(m_actions);
	m_openImage->setToolTip(tr("Open the picture"));
	m_browser = new QPushButton(m_actions);
	m_browser->setToolTip(tr("Open in browser"));
	for (QPushButton *button : { m_download, m_openImage, m_browser }) {
		button->setFocusPolicy(Qt::NoFocus);
		actions->addWidget(button, button == m_download ? 1 : 0);
	}
	column->addWidget(m_actions);

	m_hint = new QLabel(content);
	m_hint->setObjectName("panelInfo");
	m_hint->setWordWrap(true);
	column->addWidget(m_hint);

	m_tags = new TagCloud(profile, content);
	column->addWidget(m_tags);
	column->addStretch(1);
	m_scroll->setWidget(content);
	layout->addWidget(m_scroll, 1);

	auto openImage = [this]() {
		if (m_tab != nullptr && m_image != nullptr) {
			m_tab->openImage(m_image);
		}
	};
	connect(m_picture, &PictureBox::clicked, this, openImage);
	connect(m_openImage, &QPushButton::clicked, this, openImage);
	connect(m_download, &QPushButton::clicked, this, [this]() {
		if (m_tab != nullptr && m_image != nullptr) {
			m_tab->saveImage(m_image);
		}
	});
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

void DetailsPanel::tabChanged(SearchTab *tab)
{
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
	if (sender() != m_tab || !isVisible()) {
		return;
	}
	m_nextImage = img;
	m_nextPixmap = pixmap;
	m_hoverTimer->start();
}

void DetailsPanel::showHovered()
{
	// Only if the mouse is still over the pictures, not on its way to this panel
	if (m_nextImage.isNull() || rect().contains(mapFromGlobal(QCursor::pos()))) {
		return;
	}
	const bool same = m_image == m_nextImage;
	m_image = m_nextImage;
	m_pixmap = m_tab != nullptr ? m_tab->pictureOf(m_image) : m_nextPixmap;
	if (!m_pageMode) {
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
	const bool picture = !m_pageMode && !m_image.isNull();

	m_picture->setVisible(picture);
	m_title->setVisible(picture);
	m_info->setVisible(picture);
	m_actions->setVisible(picture);
	m_hint->setVisible(!picture);
	m_tags->setActive(m_tab != nullptr ? m_tab->tags().split(' ', Qt::SkipEmptyParts) : QStringList());

	if (!picture) {
		if (pageTags.isEmpty()) {
			m_hint->setText(tr("Search something, then move the mouse over a picture to see its details and tags here."));
		} else {
			m_hint->setText(m_pageMode ? tr("Tags on this page") : tr("Move the mouse over a picture to see its details. Tags on this page:"));
		}
		m_tags->setTags(pageTags);
		return;
	}

	const QSize size = m_image->size();
	m_picture->setPixmap(m_pixmap, size);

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
	if (m_tab == nullptr) {
		return;
	}
	const QList<Tag> tags = !m_pageMode && !m_image.isNull() ? m_image->tags() : m_tab->results();
	TagContextMenu menu(tag, tags, QUrl(), m_profile, m_tab->loadSites(), false, this);
	connect(&menu, &TagContextMenu::openNewTab, this, [this, tag]() { emit openInNewTab(tag); });

	QAction *first = menu.actions().isEmpty() ? nullptr : menu.actions().first();
	const QStringList search = m_tab->tags().split(' ', Qt::SkipEmptyParts);
	auto insert = [&](const QString &icon, const QString &text, const QString &prefix) {
		auto *action = new QAction(icon69(icon, uiColors().text), text, &menu);
		connect(action, &QAction::triggered, this, [this, tag, prefix]() { changeSearch(tag, prefix); }, Qt::QueuedConnection);
		menu.insertAction(first, action);
	};
	if (!search.contains(tag)) {
		insert("plus", tr("Add to this search"), "");
	} else {
		insert("close", tr("Remove from this search"), "remove");
	}
	if (!search.contains("-" + tag)) {
		insert("minus", tr("Exclude from this search"), "-");
	}
	menu.insertSeparator(first);
	menu.exec(QCursor::pos());
	refresh(); // a tag can have become a favorite, blacklisted...
}
