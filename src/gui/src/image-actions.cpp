#include "image-actions.h"
#include <QApplication>
#include <QDesktopServices>
#include <QToolTip>
#include <QClipboard>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QImageReader>
#include <QMimeData>
#include <QObject>
#include <QPointer>
#include <QRandomGenerator>
#include <QSettings>
#include <QUrl>
#include <QWidget>
#include "downloader/download-queue.h"
#include "downloader/image-downloader.h"
#include "filename/filename.h"
#include "functions.h"
#include "models/image.h"
#include "models/profile.h"


QStringList ImageActions::existingFiles(const QSharedPointer<Image> &img, Profile *profile)
{
	QSettings *settings = profile->getSettings();
	const QString path = settings->value("Save/path").toString().replace("\\", "/");
	const QString fn = settings->value("Save/filename").toString();

	if (Filename(fn).needExactTags(img->parentSite(), settings) == 0) {
		QStringList ret;
		const QStringList files = img->paths(fn, path, 0);
		for (const QString &file : files) {
			if (QFile::exists(file)) {
				ret.append(file);
			}
		}
		if (!ret.isEmpty()) {
			return ret;
		}
	}

	return profile->md5Exists(img->md5());
}

QString ImageActions::localFile(const QSharedPointer<Image> &img, Profile *profile)
{
	const QString shown = img->savePath(img->preferredDisplaySize());
	if (!shown.isEmpty() && QFile::exists(shown)) {
		return shown;
	}
	const QStringList files = existingFiles(img, profile);
	for (const QString &file : files) {
		if (QFile::exists(file)) {
			return file;
		}
	}
	return {};
}

static void start(DownloadQueue *queue, ImageDownloader *downloader, const ImageActions::Watcher &watcher)
{
	if (watcher) {
		watcher(downloader);
	}
	queue->add(DownloadQueue::Manual, downloader);
}

void ImageActions::save(Profile *profile, DownloadQueue *queue, const QSharedPointer<Image> &img, const Watcher &watcher)
{
	QSettings *settings = profile->getSettings();
	start(queue, new ImageDownloader(profile, img, settings->value("Save/filename").toString(), settings->value("Save/path").toString(), 1, true, true, queue), watcher);
}

void ImageActions::saveTo(Profile *profile, DownloadQueue *queue, const QSharedPointer<Image> &img, const QString &folder, const Watcher &watcher)
{
	if (folder.isEmpty()) {
		return;
	}
	rememberFolder(profile->getSettings(), folder);
	start(queue, new ImageDownloader(profile, img, profile->getSettings()->value("Save/filename").toString(), folder, 1, true, true, queue), watcher);
}

void ImageActions::saveAs(Profile *profile, DownloadQueue *queue, const QSharedPointer<Image> &img, QWidget *window, const Watcher &watcher)
{
	// The page can change while the file is chosen
	const QSharedPointer<Image> image = img;
	const QPointer<QWidget> parent = window;
	QSettings *settings = profile->getSettings();
	const Filename format(settings->value("Save/filename").toString());
	QString tmpPath;

	// If we need detailed tags for the filename, we first load them
	const int needTags = format.needExactTags(image->parentSite(), settings);
	if (needTags == 2 || (needTags == 1 && image->hasUnknownTag())) {
		QEventLoop loop;
		bool done = false; // the answer can come before we start waiting
		QObject::connect(image.data(), &Image::finishedLoadingTags, &loop, [&]() { done = true; loop.quit(); });
		image->loadDetails();
		if (!done) {
			loop.exec();
		}
	}

	// If the MD5 is required for the filename, we first download the image
	if (format.needTemporaryFile(image->tokens(profile))) {
		tmpPath = QDir::temp().absoluteFilePath("grabber-saveAs-" + QString::number(QRandomGenerator::global()->generate(), 16));

		QEventLoop loop;
		bool done = false;
		ImageDownloader downloader(profile, image, { tmpPath }, 1, true, true);
		QObject::connect(&downloader, &ImageDownloader::saved, &loop, [&]() { done = true; loop.quit(); });
		downloader.save();
		if (!done) {
			loop.exec();
		}
	}

	const QStringList filenames = format.path(*image, profile);
	const QString filename = filenames.isEmpty() ? QString() : filenames.first().section(QDir::separator(), -1);
	const QString lastDir = settings->value("Viewer/lastDir").toString();

	QString path = QFileDialog::getSaveFileName(parent, QObject::tr("Save image"), QDir::toNativeSeparators(lastDir + "/" + filename), "Images (*.png *.gif *.jpg *.jpeg)");
	if (path.isEmpty()) {
		if (!tmpPath.isEmpty()) {
			QFile::remove(tmpPath);
		}
		return;
	}
	path = QDir::toNativeSeparators(path);
	settings->setValue("Viewer/lastDir", path.section(QDir::separator(), 0, -2));
	rememberFolder(settings, path.section(QDir::separator(), 0, -2));

	if (!tmpPath.isEmpty()) {
		QFile::remove(path); // the user already said yes to replacing it
		QFile::rename(tmpPath, path);
	} else {
		start(queue, new ImageDownloader(profile, image, { path }, 1, true, true, queue, true, false, Image::Size::Unknown, true, true), watcher);
	}
}

QString ImageActions::askFolder(Profile *profile, QWidget *window)
{
	const QStringList recent = recentFolders(profile->getSettings());
	const QString folder = QFileDialog::getExistingDirectory(window, QObject::tr("Choose a save folder"), recent.isEmpty() ? profile->getSettings()->value("Save/path").toString() : recent.first());
	return folder.isEmpty() ? QString() : QDir::toNativeSeparators(folder);
}

QStringList ImageActions::recentFolders(const QSettings *settings)
{
	QStringList folders;
	for (const QString &folder : settings->value("Extras/recentFolders").toStringList()) {
		if (!folder.isEmpty() && QDir(folder).exists()) {
			folders.append(folder);
		}
	}
	return folders;
}

void ImageActions::rememberFolder(QSettings *settings, const QString &folder)
{
	const QString clean = QDir::toNativeSeparators(QDir::cleanPath(folder));
	QStringList folders = settings->value("Extras/recentFolders").toStringList();
	for (int i = folders.count() - 1; i >= 0; --i) {
		if (folders[i].isEmpty() || folders[i].compare(clean, Qt::CaseInsensitive) == 0) {
			folders.removeAt(i);
		}
	}
	folders.prepend(clean);
	settings->setValue("Extras/recentFolders", QStringList(folders.mid(0, 12)));
}

void ImageActions::copyPicture(const QSharedPointer<Image> &img, Profile *profile)
{
	const QString file = localFile(img, profile);
	QImageReader reader(file);
	reader.setAutoTransform(true);
	reader.setDecideFormatFromContent(true);
	reader.setAllocationLimit(1024);
	const QImage image = file.isEmpty() ? QImage() : reader.read();
	if (!image.isNull()) {
		QApplication::clipboard()->setImage(image);
	}
}

void ImageActions::copyFile(const QSharedPointer<Image> &img, Profile *profile)
{
	const QString file = localFile(img, profile);
	if (!file.isEmpty()) {
		auto *data = new QMimeData();
		data->setUrls({ QUrl::fromLocalFile(file) });
		QApplication::clipboard()->setMimeData(data);
	}
}


// These have nothing to see when they are done, so a small text says it
bool ImageActions::quick(const QString &id, const QSharedPointer<Image> &img, Profile *profile, QWidget *at)
{
	auto tell = [at](const QString &text) {
		if (at != nullptr) {
			QToolTip::showText(at->mapToGlobal(QPoint(at->width() / 2 - 40, at->height() / 2 - 20)), text, at, QRect(), 1500);
		}
	};
	if (id == QLatin1String("link")) {
		QApplication::clipboard()->setText(img->pageUrl().toString());
		tell(QObject::tr("Link copied"));
	} else if (id == QLatin1String("tags")) {
		QApplication::clipboard()->setText(img->tagsString().join(' '));
		tell(QObject::tr("Tags copied"));
	} else if (id == QLatin1String("browser")) {
		QDesktopServices::openUrl(img->pageUrl());
	} else if (id == QLatin1String("copyPicture") || id == QLatin1String("copyFile")) {
		const bool picture = id == QLatin1String("copyPicture");
		if (localFile(img, profile).isEmpty()) {
			tell(QObject::tr("Download it first"));
		} else if (picture && img->isVideo()) {
			tell(QObject::tr("A video can only be copied as a file"));
		} else if (picture) {
			copyPicture(img, profile);
			tell(QObject::tr("Picture copied"));
		} else {
			copyFile(img, profile);
			tell(QObject::tr("File copied"));
		}
	} else {
		return false;
	}
	return true;
}


const QList<ImageActions::Button> &ImageActions::buttons()
{
	static const QList<Button> all {
		{ "download", "download", QObject::tr("Download") },
		{ "like", "heart", QObject::tr("Like") },
		{ "window", "window", QObject::tr("Open in a new window") },
		{ "browser", "browser", QObject::tr("Open in browser") },
		{ "queue", "queue", QObject::tr("Add to the Downloads page") },
		{ "saveAs", "saveAs", QObject::tr("Save as...") },
		{ "link", "link", QObject::tr("Copy the link") },
		{ "tags", "tag", QObject::tr("Copy the tags") },
	};
	return all;
}

QStringList ImageActions::shownButtons(const QSettings *settings)
{
	static const QStringList def { "download", "like", "window", "browser" };
	const QVariant value = settings->value("Interface/tileButtons");
	if (!value.isValid()) {
		return def;
	}
	QStringList known;
	for (const QString &id : value.toString().split(' ', Qt::SkipEmptyParts)) {
		for (const Button &button : buttons()) {
			if (button.id == id && !known.contains(id)) {
				known.append(id);
			}
		}
	}
	return known;
}
