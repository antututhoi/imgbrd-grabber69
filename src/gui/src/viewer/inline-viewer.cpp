#include "viewer/inline-viewer.h"
#include <QApplication>
#include <QDesktopServices>
#include <QFile>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSet>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QToolTip>
#include <QUuid>
#include <QVBoxLayout>
#include <QtConcurrent>
#include "downloader/download-queue.h"
#include "downloader/image-downloader.h"
#include "extras69.h"
#include "filename/filename.h"
#include "functions.h"
#include "logger.h"
#include "models/image.h"
#include "models/profile.h"
#include "models/site.h"
#include "site-extras.h"
#include "tabs/image-preview.h"
#include "tabs/search-tab.h"
#include "ui/ui-colors.h"
#include "viewer/film-strip.h"
#include "viewer/image-view.h"
#include "viewer/players/gif-player.h"
#include "viewer/players/video-player.h"


InlineViewer::InlineViewer(Profile *profile, DownloadQueue *downloadQueue, QWidget *parent)
	: QWidget(parent), m_profile(profile), m_downloadQueue(downloadQueue)
{
	setObjectName("inlineViewer");
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	setWindowTitle(QStringLiteral("Grabber"));
	hide();

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(4);

	// Top bar
	m_top = new QWidget(this);
	auto *top = new QHBoxLayout(m_top);
	top->setContentsMargins(8, 4, 8, 0);
	top->setSpacing(5);
	m_close = new QPushButton(m_top);
	m_close->setToolTip(tr("Back to the pictures (Esc)"));
	m_close->setFocusPolicy(Qt::NoFocus);
	top->addWidget(m_close);
	m_title = new QLabel(m_top);
	m_title->setObjectName("viewerTitle");
	m_title->setTextFormat(Qt::PlainText);
	m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	top->addWidget(m_title, 1);
	m_zoom = new QLabel(m_top);
	m_zoom->setObjectName("panelInfo");
	top->addWidget(m_zoom);
	m_select = addButton("select", tr("Select (X)"));
	m_select->setObjectName("viewerSelect");
	m_like = addButton("heart", tr("Like (L)"));
	m_save = addButton("download", tr("Download (S)"));
	m_notesButton = addButton("note", tr("Translation notes (N)"));
	m_notesButton->setCheckable(true);
	m_browser = addButton("browser", tr("Open in browser (B)"));
	m_slides = addButton("slides", tr("Slideshow (Space)"));
	m_separate = addButton("window", tr("Open in a new window (W)"));
	m_fullButton = addButton("full", tr("Full screen (F)"));
	layout->addWidget(m_top);

	m_progress = new QProgressBar(this);
	m_progress->setObjectName("viewerProgress");
	m_progress->setTextVisible(false);
	m_progress->setFixedHeight(3);
	layout->addWidget(m_progress);

	m_stack = new QStackedWidget(this);
	m_view = new ImageView(m_stack);
	m_stack->addWidget(m_view);
	layout->addWidget(m_stack, 1);

	m_strip = new FilmStrip(this);
	layout->addWidget(m_strip);

	m_message = new QLabel(m_stack);
	m_message->setObjectName("viewerMessage");
	m_message->setAlignment(Qt::AlignCenter);
	m_message->hide();
	m_previous = new QPushButton(m_stack);
	m_next = new QPushButton(m_stack);
	for (QPushButton *button : { m_previous, m_next }) {
		button->setObjectName("viewerArrow");
		button->setFocusPolicy(Qt::NoFocus);
		button->setFixedSize(42, 42);
	}
	connect(m_previous, &QPushButton::clicked, this, &InlineViewer::previous);
	connect(m_next, &QPushButton::clicked, this, &InlineViewer::next);

	connect(m_close, &QPushButton::clicked, this, &InlineViewer::closeViewer);
	connect(m_like, &QPushButton::clicked, this, &InlineViewer::toggleLike);
	connect(m_save, &QPushButton::clicked, this, &InlineViewer::save);
	connect(m_browser, &QPushButton::clicked, this, [this]() { QDesktopServices::openUrl(m_image->pageUrl()); });
	connect(m_slides, &QPushButton::clicked, this, &InlineViewer::toggleSlideshow);
	connect(m_fullButton, &QPushButton::clicked, this, &InlineViewer::toggleFull);
	connect(m_separate, &QPushButton::clicked, this, &InlineViewer::openSeparate);
	connect(m_select, &QPushButton::clicked, this, &InlineViewer::toggleSelected);
	connect(m_notesButton, &QPushButton::toggled, this, [this](bool checked) {
		m_profile->getSettings()->setValue("Extras/showNotes", checked);
		m_view->setNotesVisible(checked);
		refreshButtons();
		if (checked) {
			loadNotes();
		}
	});
	connect(m_strip, &FilmStrip::clicked, this, [this](int index) { show(index); });
	connect(m_view, &ImageView::wheelStep, this, &InlineViewer::step);
	connect(m_view, &ImageView::zoomChanged, this, [this](int percent) { m_zoom->setText(QStringLiteral("%1 %").arg(percent)); });
	connect(m_view, &ImageView::middleClicked, this, [this]() {
		if (m_profile->getSettings()->value("imageCloseMiddleClick", true).toBool()) {
			closeViewer();
		}
	});
	connect(&m_decoder, &QFutureWatcher<QImage>::finished, this, [this]() {
		if (m_decoding != m_image || !isVisible()) {
			return;
		}
		const QImage image = m_decoder.result();
		if (image.isNull()) {
			failed(tr("This file could not be opened."));
			return;
		}
		m_view->setImage(image, m_profile->getSettings()->value("Viewer/scaleUp", false).toBool());
		m_loaded = true;
		m_progress->setMaximum(1);
		m_progress->setValue(0);
		if (m_notesButton->isChecked()) {
			loadNotes();
		}
		scheduleSlide();
	});

	m_slideTimer = new QTimer(this);
	m_slideTimer->setSingleShot(true);
	connect(m_slideTimer, &QTimer::timeout, this, &InlineViewer::next);
	m_barTimer = new QTimer(this);
	m_barTimer->setSingleShot(true);
	m_barTimer->setInterval(2200);
	connect(m_barTimer, &QTimer::timeout, this, [this]() {
		// In full screen only the picture stays
		if (m_full && !m_top->underMouse() && !m_strip->underMouse()) {
			m_top->hide();
			m_strip->hide();
			m_previous->hide();
			m_next->hide();
			setCursor(Qt::BlankCursor);
		}
	});

	Extras69 *extras = Extras69::get(profile);
	connect(extras, &Extras69::likedChanged, this, &InlineViewer::refreshButtons);
	qApp->installEventFilter(this);
	refreshButtons();
}

InlineViewer::~InlineViewer()
{
	m_decoder.waitForFinished();
}

QPushButton *InlineViewer::addButton(const QString &icon, const QString &tooltip)
{
	auto *button = new QPushButton(m_top);
	button->setProperty("icon69", icon);
	button->setToolTip(tooltip);
	button->setFocusPolicy(Qt::NoFocus);
	button->setIconSize(QSize(18, 18));
	m_top->layout()->addWidget(button);
	return button;
}

QSharedPointer<Image> InlineViewer::image() const
{ return m_image; }
const QList<QSharedPointer<Image>> &InlineViewer::images() const
{ return m_images; }
SearchTab *InlineViewer::tab() const
{ return m_tab; }
bool InlineViewer::isFull() const
{ return m_full; }


void InlineViewer::open(const QList<QSharedPointer<Image>> &images, const QSharedPointer<Image> &image, SearchTab *tab)
{
	QSettings *settings = m_profile->getSettings();
	if (m_tab != tab || !m_selectionConnection) {
		disconnect(m_selectionConnection);
		m_tab = tab;
		if (tab != nullptr) {
			m_selectionConnection = connect(tab, &SearchTab::selectionChanged, this, &InlineViewer::refreshSelection);
			connect(tab, &QObject::destroyed, this, &InlineViewer::refreshSelection, Qt::UniqueConnection); // nothing to select anymore
		}
	}
	m_images = images;
	if (!m_images.contains(image)) {
		m_images = { image };
	}
	m_view->setWheelZoom(!settings->value("imageNavigateScroll", true).toBool());
	{
		const QSignalBlocker blocker(m_notesButton);
		m_notesButton->setChecked(settings->value("Extras/showNotes", true).toBool());
		m_view->setNotesVisible(m_notesButton->isChecked());
	}
	m_strip->setImages(m_images);
	m_strip->setVisible(m_images.count() > 1 && settings->value("Extras/filmStrip", true).toBool());
	m_index = -1;
	refreshSelection();

	QWidget::show();
	raise();
	setFocus();
	placeOverlays();
	show(m_images.indexOf(image));
}

void InlineViewer::show(int index)
{
	if (index < 0 || index >= m_images.count()) {
		return;
	}
	if (m_image != nullptr) {
		disconnect(m_image.data(), &Image::finishedLoadingTags, this, nullptr);
		m_image->leaveTags();
	}
	m_slideTimer->stop();
	m_index = index;
	m_image = m_images[index];
	m_loaded = false;
	m_message->hide();
	if (m_gif != nullptr) {
		m_gif->unload();
	}
	if (m_video != nullptr) {
		m_video->unload();
	}

	// The small picture first, so there is always something to see
	const QPixmap small = m_tab != nullptr ? m_tab->pictureOf(m_image) : m_image->previewImage();
	m_view->setPlaceholder(small, m_image->size());
	m_stack->setCurrentWidget(m_view);
	m_strip->setCurrent(index);
	m_saved = false;
	for (const QString &path : m_profile->md5Exists(m_image->md5())) {
		m_saved = m_saved || QFile::exists(path);
	}
	refreshButtons();
	placeOverlays();
	emit imageChanged(m_image, small);

	// Same automatic downloads as the original viewer
	QSettings *settings = m_profile->getSettings();
	bool whitelisted = false;
	const QStringList whitelist = settings->value("whitelistedtags").toString().split(' ', Qt::SkipEmptyParts);
	for (const Tag &tag : m_image->tags()) {
		whitelisted = whitelisted || whitelist.contains(tag.text());
	}
	if (settings->value("autodownload", false).toBool() || (whitelisted && settings->value("whitelist_download", "image").toString() == "image")) {
		save();
	}

	// Exact tags, for the details panel
	const auto img = m_image;
	connect(img.data(), &Image::finishedLoadingTags, this, [this, img]() {
		disconnect(img.data(), &Image::finishedLoadingTags, this, nullptr);
		if (img == m_image && isVisible()) {
			emit imageChanged(m_image, m_tab != nullptr ? m_tab->pictureOf(m_image) : m_image->previewImage());
		}
	});
	img->loadDetails();

	download(m_image, true);
	preload();
}

void InlineViewer::download(const QSharedPointer<Image> &img, bool now)
{
	const Image::Size size = img->preferredDisplaySize();

	// Already here?
	QString path = img->savePath(size);
	if (path.isEmpty() || !QFile::exists(path)) {
		path.clear();
		for (const QString &existing : m_profile->md5Exists(img->md5())) {
			if (QFile::exists(existing)) {
				path = existing;
				break;
			}
		}
	}
	if (!path.isEmpty()) {
		if (now) {
			display(path);
		}
		return;
	}

	QPointer<ImageDownloader> downloader = m_downloaders.value(img.data());
	if (downloader == nullptr) {
		const Filename filename(QUuid::createUuid().toString().mid(1, 36) + ".%ext%");
		const QStringList paths = filename.path(*img.data(), m_profile, m_profile->tempPath(), 1, Filename::ExpandConditionals | Filename::Path);
		downloader = new ImageDownloader(m_profile, img, paths, 1, false, false, this, true, false, size, false, true);
		m_downloaders.insert(img.data(), downloader);

		connect(downloader, &ImageDownloader::downloadProgress, this, [this](const QSharedPointer<Image> &image, qint64 current, qint64 total) {
			if (image == m_image) {
				m_progress->setMaximum(total > 0 ? 1000 : 0);
				m_progress->setValue(total > 0 ? static_cast<int>(current * 1000 / total) : 0);
			}
		});
		ImageDownloader *raw = downloader;
		connect(downloader, &ImageDownloader::saved, this, [this, raw](const QSharedPointer<Image> &image, const QList<ImageSaveResult> &results) {
			m_downloaders.remove(image.data());
			raw->deleteLater();
			const ImageSaveResult result = results.first();
			const bool ok = result.result != 500 && result.result != Image::SaveResult::NotFound && result.result != Image::SaveResult::NetworkError
				&& result.result != Image::SaveResult::DetailsLoadError && result.result != Image::SaveResult::Error && QFile::exists(result.path);
			if (ok) {
				image->setTemporaryPath(result.path, result.size);
			}
			if (image != m_image || !isVisible()) {
				return;
			}
			if (ok) {
				display(result.path);
			} else {
				failed(result.result == Image::SaveResult::NotFound ? tr("The site says this file does not exist.") : (result.result == 500 ? tr("This file is too big.") : tr("The picture could not be loaded.")));
			}
		});
		downloader->save();
	}
	if (now) {
		m_progress->setMaximum(0); // moving bar until the size is known
	}
}

void InlineViewer::display(const QString &path)
{
	QSettings *settings = m_profile->getSettings();
	m_progress->setMaximum(1);
	m_progress->setValue(0);

	if (m_image->isVideo()) {
		if (!settings->value("Viewer/useVideoPlayer", true).toBool()) {
			failed(tr("The video player is switched off in the options. Double click opens the file."));
			return;
		}
		if (m_video == nullptr) {
			m_video = new VideoPlayer(settings, m_stack);
			m_stack->addWidget(m_video);
		}
		m_stack->setCurrentWidget(m_video);
		m_video->load(path);
		m_loaded = true;
		m_zoom->clear();
		placeOverlays();
		scheduleSlide();
		return;
	}
	if (!m_image->isAnimated().isEmpty()) {
		if (m_gif == nullptr) {
			m_gif = new GifPlayer(settings, Qt::AlignCenter, m_stack);
			m_stack->addWidget(m_gif);
		}
		m_stack->setCurrentWidget(m_gif);
		m_gif->load(path);
		m_loaded = true;
		m_zoom->clear();
		placeOverlays();
		scheduleSlide();
		return;
	}

	// Big pictures take a moment to decode: not in the main thread
	m_decoding = m_image;
	m_decoder.setFuture(QtConcurrent::run([path]() {
		QImageReader reader(path);
		reader.setAutoTransform(true);
		reader.setDecideFormatFromContent(true);
		reader.setAllocationLimit(1024);
		return reader.read();
	}));
}

void InlineViewer::failed(const QString &message)
{
	m_progress->setMaximum(1);
	m_progress->setValue(0);
	m_message->setText(message);
	m_message->show();
	placeOverlays();
	scheduleSlide();
}

// Loads the pictures before and after, and stops the downloads which are not useful anymore
void InlineViewer::preload()
{
	const int count = qBound(1, m_profile->getSettings()->value("preload", 0).toInt(), 10);
	QList<const Image*> keep { m_image.data() };
	QList<int> wanted;
	for (int i = 1; i <= count; ++i) {
		wanted.append(m_index + i);
	}
	wanted.append(m_index - 1);
	for (int index : qAsConst(wanted)) {
		if (index >= 0 && index < m_images.count()) {
			keep.append(m_images[index].data());
		}
	}
	abortDownloads(keep);
	for (int index : qAsConst(wanted)) {
		if (index >= 0 && index < m_images.count() && !m_images[index]->isGallery() && m_images[index]->fileSize() < 30 * 1024 * 1024) {
			download(m_images[index], false);
		}
	}
}

void InlineViewer::abortDownloads(const QList<const Image*> &keep)
{
	const auto keys = m_downloaders.keys();
	for (const Image *img : keys) {
		if (!keep.contains(img)) {
			QPointer<ImageDownloader> downloader = m_downloaders.take(img);
			if (downloader != nullptr) {
				disconnect(downloader, nullptr, this, nullptr);
				downloader->abort();
				downloader->deleteLater();
			}
		}
	}
}


void InlineViewer::step(int direction)
{
	if (m_images.count() < 2) {
		return;
	}
	// Skip the blacklisted pictures
	int index = m_index;
	for (int i = 0; i < m_images.count(); ++i) {
		index = (index + direction + m_images.count()) % m_images.count();
		if (!m_images[index]->isGallery() && m_profile->getBlacklist().match(m_images[index]->tokens(m_profile)).isEmpty()) {
			break;
		}
	}
	show(index);
}
void InlineViewer::next()
{ step(1); }
void InlineViewer::previous()
{ step(-1); }

void InlineViewer::closeViewer()
{
	if (m_full) {
		toggleFull();
	}
	stop();
	hide();
	emit closed();
}

void InlineViewer::stop()
{
	m_slideshow = false;
	m_slideTimer->stop();
	m_barTimer->stop();
	abortDownloads({});
	if (m_gif != nullptr) {
		m_gif->unload();
	}
	if (m_video != nullptr) {
		m_video->unload();
	}
}

// The buttons are a bit different when the viewer has its own window
void InlineViewer::setOwnWindow(QPushButton **details)
{
	m_ownWindow = true;
	m_separate->hide();
	m_close->hide();
	m_panel = addButton("panels", tr("Details and tags (I)"));
	m_panel->setCheckable(true);
	*details = m_panel;
	refreshButtons();
}

void InlineViewer::openSeparate()
{
	if (m_ownWindow || m_image.isNull()) {
		return;
	}
	const auto images = m_images;
	const auto img = m_image;
	const QPointer<SearchTab> tab = m_tab;
	closeViewer();
	emit separateWindow(images, img, tab);
}

void InlineViewer::toggleSelected()
{
	if (m_tab != nullptr && !m_image.isNull()) {
		m_tab->setSelected(m_image, !m_tab->isSelected(m_image));
	}
}

void InlineViewer::refreshSelection()
{
	const bool possible = m_tab != nullptr;
	const int count = possible ? m_tab->selectionCount() : 0;
	const bool selected = possible && m_tab->isSelected(m_image);
	m_select->setVisible(possible);
	m_select->setIcon(icon69(selected ? "selected" : "select", selected ? uiColors().onAccent : QColor()));
	m_select->setText(count > 0 ? QString::number(count) : QString());
	m_select->setToolTip((selected ? tr("Unselect (X)") : tr("Select (X)")) + (count > 0 ? "\n" + tr("%n selected", "", count) : QString()));
	if (m_select->property("active").toBool() != selected) {
		m_select->setProperty("active", selected);
	}
	m_select->style()->unpolish(m_select);
	m_select->style()->polish(m_select);

	QSet<int> marks;
	if (count > 0) {
		for (int i = 0; i < m_images.count(); ++i) {
			if (m_tab->isSelected(m_images[i])) {
				marks.insert(i);
			}
		}
	}
	m_strip->setSelected(marks);
}

void InlineViewer::toggleFull()
{
	m_full = !m_full;
	if (m_full) {
		m_home = parentWidget();
		const QRect screen = window()->screen()->geometry();
		setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
		setGeometry(screen);
		showFullScreen();
		m_barTimer->start();
	} else {
		unsetCursor();
		m_barTimer->stop();
		const QRect area = m_home->rect();
		setWindowFlags(Qt::Widget);
		setParent(m_home);
		setGeometry(area);
		QWidget::show();
		raise();
	}
	showBars();
	refreshButtons();
	setFocus();
	activateWindow();
	QTimer::singleShot(60, this, [this]() {
		m_view->fit();
		placeOverlays();
	});
}

void InlineViewer::toggleSlideshow()
{
	m_slideshow = !m_slideshow;
	refreshButtons();
	if (m_slideshow) {
		scheduleSlide();
	} else {
		m_slideTimer->stop();
	}
}

void InlineViewer::scheduleSlide()
{
	if (!m_slideshow || !isVisible()) {
		return;
	}
	const int seconds = m_profile->getSettings()->value("slideshow", 0).toInt();
	int wait = (seconds > 0 ? seconds : 4) * 1000;
	if (m_loaded && m_video != nullptr && m_stack->currentWidget() == m_video) {
		wait = qMax(wait, m_video->duration());
	}
	m_slideTimer->start(wait);
}

void InlineViewer::save()
{
	if (m_saved || m_image.isNull()) {
		return;
	}
	if (m_tab != nullptr && m_tab->hasImage(m_image)) {
		m_tab->saveImage(m_image);
	} else {
		QSettings *settings = m_profile->getSettings();
		auto *downloader = new ImageDownloader(m_profile, m_image, settings->value("Save/filename").toString(), settings->value("Save/path").toString(), 1, true, true, m_downloadQueue);
		m_downloadQueue->add(DownloadQueue::Manual, downloader);
	}
	m_saved = true;
	refreshButtons();
}

void InlineViewer::toggleLike()
{
	if (m_image.isNull()) {
		return;
	}
	Extras69 *extras = Extras69::get(m_profile);
	const bool like = !extras->isLiked(m_image);
	extras->setLiked(m_image, like);
	if (like && m_profile->getSettings()->value("Extras/downloadOnLike", false).toBool()) {
		save();
	}
}

void InlineViewer::loadNotes()
{
	if (m_image.isNull() || !SiteExtras::hasNotes(m_image->parentSite()) || m_image->id() == 0) {
		return;
	}
	// Ask only when the site says there are notes; most pictures have none
	const QString flag = m_image->token<QString>("has_note");
	const QString other = m_image->token<QString>("has_notes");
	if (flag == QLatin1String("false") || flag == QLatin1String("0") || other == QLatin1String("false")) {
		return;
	}
	const auto img = m_image;
	SiteExtras::notes(img, this, [this, img](bool ok, const QList<SiteNote> &notes) {
		if (ok && img == m_image && !notes.isEmpty()) {
			m_view->setNotes(notes, img->size());
			m_notesButton->setToolTip(tr("%n translation note(s): move the mouse over the boxes (N)", "", notes.count()));
		}
	});
}


void InlineViewer::refreshButtons()
{
	const UiColors &c = uiColors();
	m_close->setIcon(icon69("left"));
	m_previous->setIcon(icon69("left", Qt::white));
	m_next->setIcon(icon69("right", Qt::white));
	m_previous->setIconSize(QSize(24, 24));
	m_next->setIconSize(QSize(24, 24));
	for (QPushButton *button : { m_browser, m_slides, m_separate, m_fullButton }) {
		button->setIcon(icon69(button->property("icon69").toString()));
	}
	m_notesButton->setIcon(icon69("note", m_notesButton->isChecked() ? c.onAccent : QColor()));
	if (m_panel != nullptr) {
		m_panel->setIcon(icon69("panels", m_panel->isChecked() ? c.onAccent : QColor()));
	}
	refreshSelection();
	if (m_slideshow) {
		m_slides->setIcon(icon69("pause"));
	}
	if (m_image.isNull()) {
		return;
	}

	const bool liked = Extras69::get(m_profile)->isLiked(m_image);
	m_like->setIcon(liked ? icon69("heartFull", QColor("#ff5b7f")) : icon69("heart"));
	m_save->setIcon(m_saved ? icon69("check", QColor("#3fbf73")) : icon69("download"));
	m_save->setToolTip(m_saved ? tr("Downloaded") : tr("Download (S)"));
	m_browser->setEnabled(!m_image->pageUrl().isEmpty());
	m_notesButton->setVisible(SiteExtras::hasNotes(m_image->parentSite()));

	QStringList info;
	if (m_images.count() > 1) {
		info.append(QStringLiteral("%1 / %2").arg(m_index + 1).arg(m_images.count()));
	}
	info.append(!m_image->name().isEmpty() ? m_image->name() : QStringLiteral("#%1").arg(m_image->id()));
	if (!m_image->size().isEmpty()) {
		info.append(QStringLiteral("%1 × %2").arg(m_image->width()).arg(m_image->height()));
	}
	if (m_image->fileSize() > 0) {
		info.append(formatFilesize(m_image->fileSize()));
	}
	m_titleText = info.join(QStringLiteral("   ·   "));
	QTimer::singleShot(0, this, &InlineViewer::fitTitle); // when the buttons have their place
}

// The end of the title is left out when there is no room, the full one is in the tooltip
void InlineViewer::fitTitle()
{
	const QString text = m_title->fontMetrics().elidedText(m_titleText, Qt::ElideRight, qMax(0, m_title->contentsRect().width() - 12));
	m_title->setText(text);
	m_title->setToolTip(text != m_titleText ? m_titleText : QString());
}

void InlineViewer::placeOverlays()
{
	fitTitle();
	const QSize area = m_stack->size();
	const bool several = m_images.count() > 1;
	const bool bars = !m_full || m_top->isVisible();
	m_previous->move(12, (area.height() - m_previous->height()) / 2);
	m_next->move(area.width() - m_next->width() - 12, (area.height() - m_next->height()) / 2);
	m_previous->setVisible(several && bars);
	m_next->setVisible(several && bars);
	m_previous->raise();
	m_next->raise();
	if (m_message->isVisible()) {
		m_message->adjustSize();
		m_message->move((area.width() - m_message->width()) / 2, area.height() - m_message->height() - 24);
		m_message->raise();
	}
}

void InlineViewer::showBars()
{
	if (!m_full) {
		unsetCursor();
	} else if (cursor().shape() == Qt::BlankCursor) {
		unsetCursor();
	}
	const bool strip = m_images.count() > 1 && m_profile->getSettings()->value("Extras/filmStrip", true).toBool();
	if (!m_top->isVisible() || m_strip->isVisible() != strip) {
		m_top->show();
		m_strip->setVisible(strip);
		QTimer::singleShot(0, this, &InlineViewer::placeOverlays);
	}
	if (m_full) {
		m_barTimer->start();
	}
}


bool InlineViewer::eventFilter(QObject *object, QEvent *event)
{
	if (m_full && isVisible() && event->type() == QEvent::MouseMove) {
		auto *widget = qobject_cast<QWidget*>(object);
		if (widget != nullptr && (widget == this || isAncestorOf(widget))) {
			static QPoint last;
			const QPoint pos = QCursor::pos();
			if (pos != last) { // hiding the bars sends a fake move
				last = pos;
				showBars();
			}
		}
	}
	return QWidget::eventFilter(object, event);
}

void InlineViewer::keyPressEvent(QKeyEvent *event)
{
	switch (event->key())
	{
		case Qt::Key_Right:
		case Qt::Key_PageDown:
			next();
			break;
		case Qt::Key_Left:
		case Qt::Key_PageUp:
			previous();
			break;
		case Qt::Key_Home: show(0); break;
		case Qt::Key_End: show(m_images.count() - 1); break;
		case Qt::Key_Escape:
			if (m_full) {
				toggleFull();
			} else {
				closeViewer();
			}
			break;
		case Qt::Key_Space: toggleSlideshow(); break;
		case Qt::Key_F:
		case Qt::Key_F11: toggleFull(); break;
		case Qt::Key_L: toggleLike(); break;
		case Qt::Key_S: save(); break;
		case Qt::Key_N: m_notesButton->toggle(); break;
		case Qt::Key_X: toggleSelected(); break;
		case Qt::Key_W: openSeparate(); break;
		case Qt::Key_I:
			if (m_panel != nullptr) {
				m_panel->toggle();
			}
			break;
		case Qt::Key_B: QDesktopServices::openUrl(m_image->pageUrl()); break;
		case Qt::Key_Plus:
		case Qt::Key_Equal: m_view->zoomBy(1.25); break;
		case Qt::Key_Minus: m_view->zoomBy(0.8); break;
		case Qt::Key_0: m_view->fit(); break;
		case Qt::Key_1: m_view->actualSize(); break;
		default: QWidget::keyPressEvent(event); return;
	}
	event->accept();
}

void InlineViewer::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	QTimer::singleShot(0, this, &InlineViewer::placeOverlays);
}
void InlineViewer::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	const QColor custom(m_profile->getSettings()->value("imageBackgroundColor", "").toString());
	QPainter(this).fillRect(rect(), m_full ? QColor(Qt::black) : (custom.isValid() ? custom : uiColors().bg));
}
void InlineViewer::mouseMoveEvent(QMouseEvent *event)
{ event->accept(); }
void InlineViewer::contextMenuEvent(QContextMenuEvent *event)
{
	if (!m_image.isNull()) {
		emit contextMenu(m_image);
	}
	event->accept();
}
void InlineViewer::closeEvent(QCloseEvent *event)
{
	// Alt+F4 in full screen closes the viewer, not the program
	if (m_full) {
		event->ignore();
		QTimer::singleShot(0, this, &InlineViewer::toggleFull);
	}
}
void InlineViewer::changeEvent(QEvent *event)
{
	if (event->type() == QEvent::StyleChange) {
		QTimer::singleShot(0, this, &InlineViewer::refreshButtons);
	}
	QWidget::changeEvent(event);
}
