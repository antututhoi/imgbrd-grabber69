#ifndef IMAGE_PREVIEW_H
#define IMAGE_PREVIEW_H

#include <functional>
#include <QObject>
#include <QPixmap>
#include <QPoint>
#include <QPointer>
#include <QSharedPointer>
#include <QString>
#include <QUrl>


class DownloadQueue;
class Image;
class ImageDownloader;
class MainWindow;
class NetworkReply;
class Profile;
class QBouton;
class QMenu;
class QMovie;
class QWidget;
class WallTile;

class ImagePreview : public QObject
{
	Q_OBJECT

	public:
		ImagePreview(QSharedPointer<Image> image, QWidget *container, Profile *profile, DownloadQueue *downloadQueue, MainWindow *mainWindow, QObject *parent = nullptr);
		~ImagePreview() override;
		void setCustomContextMenu(std::function<void (QMenu *, const QSharedPointer<Image> &)> customContextMenu);

	public slots:
		void load();
		void abort();
		void setChecked(bool checked);
		void setDownloadProgress(qint64 v1, qint64 v2);
		void saveImage(); // 69: download unless we already have it
		void refreshSaved();
		void refreshExtras();
		void toggleLike();
		void watchDownload(ImageDownloader *downloader); // shows its progress on the picture
		bool applyHide(); // returns true if the picture is hidden by the switches
		void runButton(const QString &button); // one of the round buttons, or something else from the keyboard
		void showMenu(const QPoint &pos);

	protected:
		void showLoadingMessage();
		void finishedLoading();

	public:
		WallTile *tile() const;
		bool isHidden() const;
		const QSharedPointer<Image> &image() const;

	protected slots:
		void loadSharper(int width);
		void finishedLoadingPreview();
		void customContextMenuRequested();
		void toggledWithId(int id, bool toggle, bool range);

	signals:
		void finished();
		void clicked();
		void toggled(bool toggle, bool range);
		void hovered();
		void windowRequested(); // open in a new window
		void queueRequested(); // add to the Downloads page
		void pixmapChanged();
		void downloaded();
		void gone(); // it is being deleted, but everything still works

	private:
		QSharedPointer<Image> m_image;
		QWidget *m_container;
		Profile *m_profile;
		DownloadQueue *m_downloadQueue;
		MainWindow *m_mainWindow;
		static QMovie *m_loadingMovie;

		NetworkReply *m_reply = nullptr;
		bool m_aborted = false;
		bool m_checked = false;
		QPointer<WallTile> m_tile;
		QPointer<NetworkReply> m_sharpReply;

		QUrl m_thumbnailUrl;
		QString m_name;
		QString m_counter;
		QPointer<QBouton> m_bouton = nullptr;
		std::function<void (QMenu *, const QSharedPointer<Image> &)> m_customContextMenu = nullptr;
};

#endif // IMAGE_PREVIEW_H
