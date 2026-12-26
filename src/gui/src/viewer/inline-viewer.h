#ifndef INLINE_VIEWER_H
#define INLINE_VIEWER_H

#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QHash>
#include <QImage>
#include <QList>
#include <QPointer>
#include <QSharedPointer>
#include <QWidget>
#include "shortcuts/shortcuts.h"


class DownloadQueue;
class FilmStrip;
class GifPlayer;
class Image;
class ImageDownloader;
class ImageView;
class Profile;
class QLabel;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTimer;
class SearchTab;
class VideoPlayer;

// 69: viewer inside the main window, over the pictures
class InlineViewer : public QWidget, public ShortcutHost
{
	Q_OBJECT

	public:
		InlineViewer(Profile *profile, DownloadQueue *downloadQueue, QWidget *parent);
		~InlineViewer() override;
		void open(const QList<QSharedPointer<Image>> &images, const QSharedPointer<Image> &image, SearchTab *tab);
		QSharedPointer<Image> image() const;
		const QList<QSharedPointer<Image>> &images() const;
		SearchTab *tab() const;
		bool isFull() const;
		void setOwnWindow(QPushButton **details); // in a separate window; gives the button of the details panel
		void stop();

		// The window around it asks it too; alone in full screen
		bool isPicture(const QWidget *widget) const;
		QStringList shortcutAreas(const ShortcutTrigger &trigger) override;
		bool canRunShortcut(const QString &id, const ShortcutTrigger &trigger) override;
		void runShortcut(const QString &id, const ShortcutTrigger &trigger) override;

	public slots:
		void next();
		void previous();
		void closeViewer();
		void toggleFull();
		void toggleSlideshow();
		void toggleSelected();
		void openSeparate();

	signals:
		void imageChanged(const QSharedPointer<Image> &img, const QPixmap &pixmap);
		void closed();
		void separateWindow(const QList<QSharedPointer<Image>> &images, const QSharedPointer<Image> &img, SearchTab *tab);
		void contextMenu(const QSharedPointer<Image> &img, const QPoint &pos);
		void queueRequested(const QSharedPointer<Image> &img);

	protected:
		bool eventFilter(QObject *object, QEvent *event) override;
		void resizeEvent(QResizeEvent *event) override;
		void paintEvent(QPaintEvent *event) override;
		void mouseMoveEvent(QMouseEvent *event) override;
		void contextMenuEvent(QContextMenuEvent *event) override;
		void closeEvent(QCloseEvent *event) override;
		void changeEvent(QEvent *event) override;

	private:
		void show(int index);
		void step(int direction);
		void download(const QSharedPointer<Image> &img, bool display);
		void display(const QString &path);
		void failed(const QString &message);
		void preload();
		void abortDownloads(const QList<const Image*> &keep);
		void save();
		void toggleLike();
		void loadNotes();
		void refreshButtons();
		void refreshSelection();
		void refreshMarks();
		void showBars();
		void placeOverlays();
		void fitTitle();
		void scheduleSlide();
		QPushButton *addButton(const QString &icon, const QString &tooltip, const QString &action);

		Profile *m_profile;
		DownloadQueue *m_downloadQueue;
		QPointer<SearchTab> m_tab;
		QList<QSharedPointer<Image>> m_images;
		QSharedPointer<Image> m_image;
		int m_index = -1;
		QString m_titleText;
		QString m_badFile; // a downloaded file which can't be played here, for example AV1 without the right decoder
		QHash<const Image*, QPointer<ImageDownloader>> m_downloaders;
		QFutureWatcher<QImage> m_decoder;
		QSharedPointer<Image> m_decoding;

		QWidget *m_top, *m_home = nullptr;
		QLabel *m_title, *m_message, *m_zoom;
		QStackedWidget *m_stack;
		ImageView *m_view;
		GifPlayer *m_gif = nullptr;
		VideoPlayer *m_video = nullptr;
		FilmStrip *m_strip;
		QProgressBar *m_progress;
		QPushButton *m_previous, *m_next;
		QPushButton *m_select, *m_panel = nullptr;
		QMetaObject::Connection m_selectionConnection, m_destroyedConnection;
		bool m_ownWindow = false;
		QPushButton *m_like, *m_save, *m_notesButton, *m_browser, *m_slides, *m_fullButton, *m_separate, *m_close;
		QTimer *m_slideTimer, *m_barTimer;
		bool m_slideshow = false;
		bool m_full = false;
		bool m_loaded = false;
		bool m_saved = false;
};

#endif // INLINE_VIEWER_H
