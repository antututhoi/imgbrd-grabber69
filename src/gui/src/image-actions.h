#ifndef IMAGE_ACTIONS_H
#define IMAGE_ACTIONS_H

#include <QList>
#include <QPair>
#include <QSharedPointer>
#include <QString>
#include <QStringList>
#include <functional>


class DownloadQueue;
class Image;
class ImageDownloader;
class Profile;
class QSettings;
class QWidget;

// 69: what can be done with one picture, shared by the wall, the viewer, the windows and the menus
namespace ImageActions
{
	typedef std::function<void(ImageDownloader*)> Watcher; // to show the progress somewhere

	QStringList existingFiles(const QSharedPointer<Image> &img, Profile *profile);
	QString localFile(const QSharedPointer<Image> &img, Profile *profile); // a file of this picture on this computer, or nothing

	void save(Profile *profile, DownloadQueue *queue, const QSharedPointer<Image> &img, const Watcher &watcher = nullptr);
	void saveAs(Profile *profile, DownloadQueue *queue, const QSharedPointer<Image> &img, QWidget *window, const Watcher &watcher = nullptr);
	void saveTo(Profile *profile, DownloadQueue *queue, const QSharedPointer<Image> &img, const QString &folder, const Watcher &watcher = nullptr);
	QString askFolder(Profile *profile, QWidget *window); // for saveTo

	QStringList recentFolders(const QSettings *settings);
	void rememberFolder(QSettings *settings, const QString &folder);

	void copyPicture(const QSharedPointer<Image> &img, Profile *profile);
	void copyFile(const QSharedPointer<Image> &img, Profile *profile);
	bool quick(const QString &id, const QSharedPointer<Image> &img, Profile *profile, QWidget *at); // link, tags, browser, copyPicture, copyFile; false for anything else

	// The round buttons which can be shown on the pictures of the wall: id, icon and text
	struct Button
	{
		QString id, icon, text;
	};
	const QList<Button> &buttons();
	QStringList shownButtons(const QSettings *settings);
}

#endif // IMAGE_ACTIONS_H
