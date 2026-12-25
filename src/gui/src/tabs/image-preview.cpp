#include "tabs/image-preview.h"
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QMenu>
#include <QMovie>
#include <QPainter>
#include <QRandomGenerator>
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
#include "image-context-menu.h"
#include "logger.h"
#include "models/image.h"
#include "models/profile.h"
#include "models/site.h"
#include "network/network-reply.h"
#include "ui/QAffiche.h"
#include "ui/QBouton.h"
#include "ui/ui-colors.h"
#include "ui/hover-player.h"
#include "ui/wall-tile.h"


QStringList getImageAlreadyExists(const QSharedPointer<Image> &img, Profile *profile)
{
	QSettings *settings = profile->getSettings();
	const QString path = settings->value("Save/path").toString().replace("\\", "/");
	const QString fn = settings->value("Save/filename").toString();

	if (Filename(fn).needExactTags(img->parentSite(), settings) == 0) {
		QStringList ret;
		QStringList files = img->paths(fn, path, 0);
		for (const QString &file : files) {
			if (QFile(file).exists()) {
				ret.append(file);
			}
		}
		if (!ret.isEmpty()) {
			return ret;
		}
	}

	return profile->md5Exists(img->md5());
}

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
		m_tile->setHasBrowser(!image->pageUrl().isEmpty());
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
		connect(m_tile, &WallTile::likeRequested, this, &ImagePreview::toggleLike);
		if (profile->getSettings()->value("Extras/playOnHover", true).toBool() && HoverPlayer::canPlay(image)) {
			connect(m_tile, &WallTile::hovered, this, [this]() { HoverPlayer::instance()->hover(m_tile, m_image); });
			connect(m_tile, &WallTile::left, this, [this]() { HoverPlayer::instance()->leave(m_tile); });
		}

		connect(m_tile, &WallTile::clicked, this, &ImagePreview::clicked);
		connect(m_tile, &WallTile::toggled, this, &ImagePreview::toggled);
		connect(m_tile, &WallTile::hovered, this, &ImagePreview::hovered);
		connect(m_tile, &WallTile::downloadRequested, this, &ImagePreview::saveImage);
		connect(m_tile, &WallTile::pixmapTooSmall, this, &ImagePreview::loadSharper);
		connect(m_tile, &WallTile::browserRequested, this, [this]() { QDesktopServices::openUrl(m_image->pageUrl()); });
	}

	container->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(container, &QWidget::customContextMenuRequested, this, &ImagePreview::customContextMenuRequested);
}

ImagePreview::~ImagePreview()
{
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


void ImagePreview::customContextMenuRequested()
{
	QMenu *menu = new ImageContextMenu(m_profile->getSettings(), m_image, m_mainWindow, m_container);
	QAction *first = menu->actions().first();

	// Save image
	QAction *actionSave;
	if (!getImageAlreadyExists(m_image, m_profile).isEmpty()) {
		actionSave = new QAction(QIcon(":/images/status/error.png"), tr("Delete"), menu);
	} else {
		actionSave = new QAction(QIcon(":/images/icons/save.png"), tr("Save"), menu);
	}
	connect(actionSave, &QAction::triggered, this, &ImagePreview::contextSaveImage);
	menu->insertAction(first, actionSave);

	// Save image as...
	QAction *actionSaveAs = new QAction(QIcon(":/images/icons/save-as.png"), tr("Save as..."), menu);
	connect(actionSaveAs, &QAction::triggered, this, &ImagePreview::contextSaveImageAs);
	menu->insertAction(first, actionSaveAs);

	// 69: like
	if (m_tile != nullptr && !m_image->isGallery()) {
		const bool liked = Extras69::get(m_profile)->isLiked(m_image);
		auto *actionLike = new QAction(icon69(liked ? "heartFull" : "heart", liked ? QColor("#ff5b7f") : uiColors().text), liked ? tr("Remove from liked pictures") : tr("Like"), menu);
		connect(actionLike, &QAction::triggered, this, &ImagePreview::toggleLike);
		menu->insertAction(first, actionLike);
	}

	// Custom elements
	if (m_customContextMenu != nullptr) {
		m_customContextMenu(menu, m_image);
	}

	menu->insertSeparator(first);

	menu->exec(QCursor::pos());
}

void ImagePreview::refreshSaved()
{
	if (m_tile != nullptr && !m_image->isGallery()) {
		m_tile->setSaved(!getImageAlreadyExists(m_image, m_profile).isEmpty());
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
			|| (on("downloaded") && !getImageAlreadyExists(m_image, m_profile).isEmpty());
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
	if (getImageAlreadyExists(m_image, m_profile).isEmpty()) {
		contextSaveImage();
	} else {
		refreshSaved();
	}
}

void ImagePreview::contextSaveImage()
{
	QStringList already = getImageAlreadyExists(m_image, m_profile);
	if (!already.isEmpty()) {
		m_image->remove(already);
		refreshSaved();
	} else {
		QSettings *settings = m_profile->getSettings();
		const QString fn = settings->value("Save/filename").toString();
		const QString path = settings->value("Save/path").toString();

		auto *downloader = new ImageDownloader(m_profile, m_image, fn, path, 1, true, true, m_downloadQueue);
		connect(downloader, &ImageDownloader::downloadProgress, this, &ImagePreview::contextSaveImageProgress);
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
		m_downloadQueue->add(DownloadQueue::Manual, downloader);
	}
}

void ImagePreview::contextSaveImageAs()
{
	QSettings *settings = m_profile->getSettings();

	Filename format(settings->value("Save/filename").toString());
	QString tmpPath;

	// If we need detailed tags for the filename, we first load them
	const int needTags = format.needExactTags(m_image->parentSite(), settings);
	if (needTags == 2 || (needTags == 1 && m_image->hasUnknownTag())) {
		QEventLoop loop;
		m_image->loadDetails();
		connect(m_image.data(), &Image::finishedLoadingTags, &loop, &QEventLoop::quit);
		loop.exec();
	}

	// If the MD5 is required for the filename, we first download the image
	if (format.needTemporaryFile(m_image->tokens(m_profile))) {
		tmpPath = QDir::temp().absoluteFilePath("grabber-saveAs-" + QString::number(QRandomGenerator::global()->generate(), 16));

		QEventLoop loop;
		ImageDownloader downloader(m_profile, m_image, { tmpPath }, 1, true, true, this);
		connect(&downloader, &ImageDownloader::saved, &loop, &QEventLoop::quit);
		downloader.save();
		loop.exec();
	}

	const QStringList filenames = format.path(*m_image, m_profile);
	const QString filename = filenames.first().section(QDir::separator(), -1);
	const QString lastDir = settings->value("Viewer/lastDir").toString();

	QString path = QFileDialog::getSaveFileName(m_container, tr("Save image"), QDir::toNativeSeparators(lastDir + "/" + filename), "Images (*.png *.gif *.jpg *.jpeg)");
	if (!path.isEmpty()) {
		path = QDir::toNativeSeparators(path);
		settings->setValue("Viewer/lastDir", path.section(QDir::separator(), 0, -2));

		if (!tmpPath.isEmpty()) {
			QFile::rename(tmpPath, path);
		} else {
			auto *downloader = new ImageDownloader(m_profile, m_image, { path }, 1, true, true, this, true, false, Image::Size::Unknown, true, true);
			connect(downloader, &ImageDownloader::downloadProgress, this, &ImagePreview::contextSaveImageProgress);
			m_downloadQueue->add(DownloadQueue::Manual, downloader);
		}
	} else if (!tmpPath.isEmpty()) {
		QFile::remove(tmpPath);
	}
}

void ImagePreview::contextSaveImageProgress(const QSharedPointer<Image> &img, qint64 v1, qint64 v2)
{
	Q_UNUSED(img)
	setDownloadProgress(v1, v2);
}

void ImagePreview::setCustomContextMenu(std::function<void (QMenu *, const QSharedPointer<Image> &)> customContextMenu)
{
	m_customContextMenu = std::move(customContextMenu);
}
