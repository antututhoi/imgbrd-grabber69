#include "tabs/image-preview.h"
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QLabel>
#include <QMenu>
#include <QMovie>
#include <QPainter>
#include <QSettings>
#include <QtMath>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include "downloader/download-queue.h"
#include "downloader/image-downloader.h"
#include "extras69.h"
#include "functions.h"
#include "helpers.h"
#include "image-actions.h"
#include "image-context-menu.h"
#include "logger.h"
#include "models/image.h"
#include "models/profile.h"
#include "models/site.h"
#include "network/network-reply.h"
#include "tabs/search-tab.h"
#include "ui/QAffiche.h"
#include "ui/QBouton.h"
#include "ui/ui-colors.h"
#include "ui/hover-player.h"
#include "ui/wall-tile.h"


QMovie *ImagePreview::m_loadingMovie = nullptr;

ImagePreview::ImagePreview(QSharedPointer<Image> image, QWidget *container, Profile *profile, DownloadQueue *downloadQueue, MainWindow *mainWindow, QObject *parent)
	: QObject(parent), m_image(image), m_container(container), m_profile(profile), m_downloadQueue(downloadQueue), m_mainWindow(mainWindow)
{
	if (m_profile->getSettings()->value("thumbnailSmartSize", true).toBool()) {
		const qreal upscale = m_profile->getSettings()->value("thumbnailUpscale", 1.0).toDouble();
		const int imageSize = isWorkspace(m_profile->getSettings()) ? 360 : qFloor(150 * upscale);
		m_thumbnailUrl = image->mediaForSize(QSize(imageSize, imageSize), true).url;
	} else {
		m_thumbnailUrl = image->url(Image::Size::Thumbnail);
	}

	m_name = image->name();
	m_counter = image->counter();

	auto *layout = new QVBoxLayout();
	layout->setContentsMargins(0, 0, 0, 0);
	container->setLayout(layout);

	// 69: picture wall
	if (isWorkspace(profile->getSettings())) {
		const QSize size = image->size();
		const QSize thumbSize = image->size(Image::Size::Thumbnail);
		const QSize shape = size.isEmpty() ? thumbSize : size;
		container->setProperty("wallRatio", shape.isEmpty() ? 1.25 : qBound(0.45, static_cast<double>(shape.height()) / shape.width(), 2.1));

		m_tile = new WallTile(container);
		m_tile->setInvertToggle(profile->getSettings()->value("invertToggle", false).toBool());
		m_tile->setToolTip(image->tooltip());
		m_tile->setTitle(m_name);
		m_tile->setCounter(m_counter);
		m_tile->setMark(image->color());
		QStringList unavailable;
		if (image->pageUrl().isEmpty()) {
			unavailable.append({ "browser", "link" });
		}
		if (image->isGallery()) {
			unavailable.append({ "like", "window", "queue", "saveAs" });
		}
		m_tile->setUnavailable(unavailable);
		if (image->isVideo()) {
			m_tile->setBadge("VIDEO");
		} else if (!image->isGallery()) {
			const QString animated = image->isAnimated();
			m_tile->setBadge(animated.isEmpty() ? QString() : animated.toUpper());
		}
		if (!size.isEmpty()) {
			m_tile->setCaption(QStringLiteral("%1×%2").arg(size.width()).arg(size.height()));
		}
		layout->addWidget(m_tile);
		refreshExtras();
		Extras69 *extras = Extras69::get(profile);
		connect(extras, &Extras69::tagsChanged, this, &ImagePreview::refreshExtras);
		connect(extras, &Extras69::likedChanged, this, &ImagePreview::refreshExtras);
		connect(extras, &Extras69::downloaded, this, [this](const QSharedPointer<Image> &img) {
			if (img == m_image || (!img->md5().isEmpty() && img->md5() == m_image->md5())) {
				refreshSaved();
			}
		});
		if (profile->getSettings()->value("Extras/playOnHover", true).toBool() && HoverPlayer::canPlay(image)) {
			connect(m_tile, &WallTile::hovered, this, [this]() { HoverPlayer::instance()->hover(m_tile, m_image); });
			connect(m_tile, &WallTile::left, this, [this]() { HoverPlayer::instance()->leave(m_tile); });
		}

		connect(m_tile, &WallTile::clicked, this, &ImagePreview::clicked);
		connect(m_tile, &WallTile::toggled, this, &ImagePreview::toggled);
		connect(m_tile, &WallTile::hovered, this, &ImagePreview::hovered);
		connect(m_tile, &WallTile::buttonClicked, this, &ImagePreview::runButton);
		connect(m_tile, &WallTile::middleClicked, this, [this]() {
			if (m_image->isGallery()) {
				emit clicked();
			} else {
				emit windowRequested();
			}
		});
		connect(m_tile, &WallTile::pixmapTooSmall, this, &ImagePreview::loadSharper);
	}

	container->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(container, &QWidget::customContextMenuRequested, this, &ImagePreview::customContextMenuRequested);
}

ImagePreview::~ImagePreview()
{
	emit gone();

	if (m_reply != nullptr) {
		m_reply->deleteLater();
		m_reply = nullptr;
	}
	if (m_sharpReply != nullptr) {
		m_sharpReply->deleteLater();
	}

	// We don't own the button, but it will likely be deleted soon as well
	m_bouton = nullptr;
}


void ImagePreview::showLoadingMessage()
{
	if (m_tile != nullptr) {
		return; // the tile has its own placeholder
	}

	if (m_loadingMovie == nullptr) {
		auto *loadingMovie = new QMovie(":/images/loading.gif");
		if (m_loadingMovie == nullptr) {
			m_loadingMovie = loadingMovie;
			m_loadingMovie->start();
		} else {
			loadingMovie->deleteLater();
		}
	}

	auto *loadingLabel = new QLabel();
	loadingLabel->setMovie(m_loadingMovie);
	loadingLabel->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
	loadingLabel->setScaledContents(true);

	auto *layout = m_container->layout();
	layout->addWidget(loadingLabel);
}

void ImagePreview::load()
{
	if (m_thumbnailUrl.isValid()) {
		if (m_reply != nullptr) {
			m_reply->deleteLater();
		} else {
			showLoadingMessage();
		}

		Site *site = m_image->parentSite();
		m_reply = site->get(site->fixUrl(m_thumbnailUrl.toString()), Site::QueryType::Thumbnail, m_image->parentUrl(), "preview");
		connect(m_reply, &NetworkReply::finished, this, &ImagePreview::finishedLoadingPreview);
	} else {
		finishedLoading();
	}
}

void ImagePreview::abort()
{
	m_aborted = true;
	if (m_reply != nullptr && m_reply->isRunning()) {
		m_reply->abort();
	}
	if (m_sharpReply != nullptr && m_sharpReply->isRunning()) {
		m_sharpReply->abort();
	}
}

void ImagePreview::setChecked(bool checked)
{
	m_checked = checked;

	if (m_bouton != nullptr) {
		m_bouton->setChecked(checked);
	}
	if (m_tile != nullptr) {
		m_tile->setChecked(checked);
	}
}

void ImagePreview::setDownloadProgress(qint64 v1, qint64 v2)
{
	if (m_bouton != nullptr) {
		m_bouton->setProgress(v1, v2);
	}
	if (m_tile != nullptr) {
		m_tile->setProgress(v1, v2);
	}
}


void ImagePreview::finishedLoadingPreview()
{
	if (m_aborted) {
		return;
	}

	// Aborted
	if (m_reply->error() == NetworkReply::NetworkError::OperationCanceledError) {
		return;
	}

	// Check redirection
	QUrl redirection = m_reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
	if (!redirection.isEmpty()) {
		m_thumbnailUrl = redirection;
		load();
		return;
	}

	// Loading error
	if (m_reply->error() != NetworkReply::NetworkError::NoError) {
		// Retry with JPG in case the original thumbnail had a weird extension
		const QString ext = getExtension(m_reply->url());
		if (!ext.isEmpty() && ext != "jpg") {
			log(QStringLiteral("Error loading thumbnail (%1), new try with extension JPG").arg(m_reply->errorString()), Logger::Warning);
			m_thumbnailUrl = setExtension(m_reply->url(), "jpg");
			load();
			return;
		}

		log(QStringLiteral("Error loading thumbnail (%1)").arg(m_reply->errorString()), Logger::Error);
		finishedLoading();
		return;
	}

	// Load preview from result
	QPixmap thumbnail;
	thumbnail.loadFromData(m_reply->readAll());
	if (thumbnail.isNull()) {
		log(QStringLiteral("One of the thumbnails is empty (`%1`).").arg(m_reply->url().toString()), Logger::Error);
		finishedLoading();
		return;
	}
	m_image->setPreviewImage(thumbnail);

	finishedLoading();
}

bool ImagePreview::isHidden() const
{ return m_container->property("wallHidden").toBool(); }
WallTile *ImagePreview::tile() const
{ return m_tile; }
const QSharedPointer<Image> &ImagePreview::image() const
{ return m_image; }

// The thumbnail is too small for the tile (called only for the tiles which are on the screen)
void ImagePreview::loadSharper(int width)
{
	if (m_aborted || m_image->isGallery() || !m_profile->getSettings()->value("Interface/wallSharp", true).toBool()) {
		return;
	}
	const QUrl url = m_image->mediaForWidth(width);
	if (url.isEmpty() || (m_sharpReply != nullptr && m_sharpReply->isRunning())) {
		return;
	}

	Site *site = m_image->parentSite();
	NetworkReply *reply = site->get(site->fixUrl(url.toString()), Site::QueryType::Thumbnail, m_image->parentUrl(), "preview");
	m_sharpReply = reply;
	connect(reply, &NetworkReply::finished, this, [this, reply, width]() {
		reply->deleteLater();
		if (m_aborted || m_tile == nullptr || reply->error() != NetworkReply::NetworkError::NoError) {
			return;
		}
		QPixmap pixmap;
		pixmap.loadFromData(reply->readAll());
		if (pixmap.isNull() || pixmap.width() <= m_tile->pixmap().width()) {
			return;
		}
		// Keep only what is needed, a page can have hundreds of pictures
		const int keep = qMax(480, qRound(width * 1.3));
		if (pixmap.width() > keep) {
			pixmap = pixmap.scaledToWidth(keep, Qt::SmoothTransformation);
		}
		m_tile->setPixmap(pixmap);
		emit pixmapChanged();
	});
}

void ImagePreview::finishedLoading()
{
	if (m_tile != nullptr) {
		const QPixmap &thumbnail = m_image->previewImage();
		if (!thumbnail.isNull()) {
			// Correct the shape if the site did not give the size
			if (m_image->size().isEmpty()) {
				const double ratio = qBound(0.45, static_cast<double>(thumbnail.height()) / thumbnail.width(), 2.1);
				if (qAbs(ratio - m_container->property("wallRatio").toDouble()) > 0.02) {
					m_container->setProperty("wallRatio", ratio);
					m_container->updateGeometry();
				}
			}
			m_tile->setPixmap(thumbnail);
		} else {
			m_tile->setError(true);
		}
		m_tile->setChecked(m_checked);
		QTimer::singleShot(0, this, &ImagePreview::refreshSaved);
		emit finished();
		emit pixmapChanged();
		return;
	}

	auto *layout = m_container->layout();

	clearLayout(layout);

	if (m_reply != nullptr) {
		QSettings *settings = m_profile->getSettings();
		const bool resizeInsteadOfCropping = settings->value("resizeInsteadOfCropping", true).toBool();
		const bool resultsScrollArea = settings->value("resultsScrollArea", true).toBool();
		const int borderSize = settings->value("borders", 3).toInt();
		const qreal upscale = settings->value("thumbnailUpscale", 1.0).toDouble();
		const int imageSize = qFloor(150 * upscale);
		const QSize bounds(imageSize, imageSize);

		QBouton *l = new QBouton(0, resizeInsteadOfCropping, resultsScrollArea, borderSize, m_image->color(), m_container);
		l->setCheckable(true);
		l->setFlat(true);
		l->setChecked(m_checked);
		l->setInvertToggle(settings->value("invertToggle", false).toBool());
		l->setToolTip(m_image->tooltip());

		const QPixmap &thumbnail = m_image->previewImage();
		if (thumbnail.isNull()) {
			if (m_image->hasTag(QStringLiteral("flash"))) {
				l->scale(QPixmap(":/images/flash.png"), bounds);
			} else {
				l->scale(QPixmap(":/images/noimage.png"), bounds);
			}
		} else if (m_image->isVideo() && settings->value("Interface/previewVideoIndicator", false).toBool()) {
			static const QPixmap overlay(":/images/thumbnail-video-overlay.png");
			const int overlaySize = qMin(qMin(overlay.width(), thumbnail.width()), qMin(overlay.height(), thumbnail.height()));

			QPixmap withOverlay(thumbnail);
			QPainter painter(&withOverlay);
			painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
			painter.drawPixmap(qMax(0, (thumbnail.width() - overlaySize) / 2), qMax(0, (thumbnail.height() - overlaySize) / 2), overlaySize, overlaySize, overlay);

			l->scale(withOverlay, bounds);
		} else {
			l->scale(thumbnail, bounds);
		}
		if (!m_counter.isEmpty()) {
			l->setCounter(m_counter);
		}

		connect(l, SIGNAL(appui(int)), this, SIGNAL(clicked()));
		connect(l, SIGNAL(toggled(int,bool,bool)), this, SLOT(toggledWithId(int,bool,bool)));

		layout->addWidget(l);
		m_bouton = l;
	}

	if (!m_name.isEmpty()) {
		auto *label = new QAffiche(0);
		label->setText(m_name);
		connect(label, SIGNAL(clicked(int)), this, SIGNAL(clicked()));
		layout->addWidget(label);
	}

	emit finished();
}

void ImagePreview::toggledWithId(int id, bool toggle, bool range)
{
	Q_UNUSED(id)

	emit toggled(toggle, range);
}


// One of the round buttons of the picture
void ImagePreview::runButton(const QString &button)
{
	if (button == QLatin1String("download")) {
		saveImage();
	} else if (button == QLatin1String("like")) {
		toggleLike();
	} else if (button == QLatin1String("window")) {
		emit windowRequested();
	} else if (button == QLatin1String("queue")) {
		emit queueRequested();
	} else if (button == QLatin1String("saveAs") || button == QLatin1String("saveTo")) {
		const QPointer<ImagePreview> self = this;
		const auto watcher = [self](ImageDownloader *downloader) {
			if (self != nullptr) {
				self->watchDownload(downloader);
			}
		};
		if (button == QLatin1String("saveAs")) {
			ImageActions::saveAs(m_profile, m_downloadQueue, m_image, m_container, watcher);
		} else {
			ImageActions::saveTo(m_profile, m_downloadQueue, m_image, ImageActions::askFolder(m_profile, m_container), watcher);
		}
	} else {
		ImageActions::quick(button, m_image, m_profile, m_tile != nullptr ? static_cast<QWidget*>(m_tile) : m_container);
	}
}

void ImagePreview::customContextMenuRequested()
{ showMenu(QCursor::pos()); }

void ImagePreview::showMenu(const QPoint &pos)
{
	const QPointer<ImagePreview> self = this;
	auto *tab = qobject_cast<SearchTab*>(QObject::parent());
	auto *menu = new ImageContextMenu(m_profile, m_downloadQueue, m_image, m_mainWindow, tab, m_container);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->setWatcher([self](ImageDownloader *downloader) {
		if (self != nullptr) {
			self->watchDownload(downloader);
		}
	});
	connect(menu, &ImageContextMenu::filesChanged, this, &ImagePreview::refreshSaved);
	connect(menu, &ImageContextMenu::openWindow, this, &ImagePreview::windowRequested);

	// Custom elements
	if (m_customContextMenu != nullptr) {
		m_customContextMenu(menu, m_image);
	}

	menu->popup(pos);
}

void ImagePreview::refreshSaved()
{
	if (m_tile != nullptr && !m_image->isGallery()) {
		const bool here = !ImageActions::existingFiles(m_image, m_profile).isEmpty();
		m_tile->setSaved(here);
		m_tile->setWasSaved(here || Extras69::get(m_profile)->wasDownloaded(m_image));
	}
}

void ImagePreview::refreshExtras()
{
	if (m_tile != nullptr) {
		Extras69 *extras = Extras69::get(m_profile);
		m_tile->setLiked(!m_image->isGallery() && extras->isLiked(m_image));
		m_tile->setMarked(extras->markedIn(m_image->tags()));
	}
}

bool ImagePreview::applyHide()
{
	if (m_tile == nullptr) {
		return false;
	}
	QSettings *settings = m_profile->getSettings();
	auto on = [settings](const char *name) { return settings->value(QStringLiteral("Extras/hide_") + name, false).toBool(); };

	bool hide = false;
	if (!m_image->isGallery()) {
		Extras69 *extras = Extras69::get(m_profile);
		hide = (on("video") && m_image->isVideo())
			|| (on("gif") && !m_image->isVideo() && !m_image->isAnimated().isEmpty())
			|| (on("ai") && Extras69::isAi(m_image->tags()))
			|| (on("liked") && extras->isLiked(m_image))
			|| (on("unmarked") && !extras->markedTags().isEmpty() && extras->markedIn(m_image->tags()).isEmpty())
			|| (on("blacklisted") && !m_profile->getBlacklist().match(m_image->tokens(m_profile)).isEmpty())
			|| (on("downloaded") && (extras->wasDownloaded(m_image) || !ImageActions::existingFiles(m_image, m_profile).isEmpty()));
	}
	if (m_container->property("wallHidden").toBool() != hide) {
		m_container->setProperty("wallHidden", hide);
		m_container->setVisible(!hide);
		m_container->updateGeometry();
	}
	return hide;
}

void ImagePreview::toggleLike()
{
	if (m_image->isGallery()) {
		return;
	}
	Extras69 *extras = Extras69::get(m_profile);
	const bool like = !extras->isLiked(m_image);
	extras->setLiked(m_image, like);
	if (like && m_profile->getSettings()->value("Extras/downloadOnLike", false).toBool()) {
		saveImage();
	}
}

void ImagePreview::saveImage()
{
	if (ImageActions::existingFiles(m_image, m_profile).isEmpty()) {
		ImageActions::save(m_profile, m_downloadQueue, m_image, [this](ImageDownloader *downloader) { watchDownload(downloader); });
	} else {
		refreshSaved();
	}
}

void ImagePreview::watchDownload(ImageDownloader *downloader)
{
	connect(downloader, &ImageDownloader::downloadProgress, this, [this](const QSharedPointer<Image> &img, qint64 v1, qint64 v2) {
		Q_UNUSED(img)
		setDownloadProgress(v1, v2);
	});
	connect(downloader, &ImageDownloader::saved, this, [this]() {
		setDownloadProgress(0, 0);
		refreshSaved();
		if (m_tile != nullptr && m_tile->isSaved()) {
			if (m_profile->getSettings()->value("Extras/likeOnDownload", false).toBool()) {
				Extras69::get(m_profile)->setLiked(m_image, true);
			}
			emit downloaded();
		}
	});
}

void ImagePreview::setCustomContextMenu(std::function<void (QMenu *, const QSharedPointer<Image> &)> customContextMenu)
{
	m_customContextMenu = std::move(customContextMenu);
}
