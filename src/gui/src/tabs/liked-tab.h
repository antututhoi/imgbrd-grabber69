#ifndef LIKED_TAB_H
#define LIKED_TAB_H

#include <QHash>
#include <QList>
#include <QPixmap>
#include <QSharedPointer>
#include <QWidget>


class DownloadQueue;
class FixedSizeGridLayout;
class Image;
class ImagePreview;
class MainWindow;
class Profile;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;
class VerticalScrollArea;
class WallCursor;

// 69: page with the pictures the user likes
class LikedTab : public QWidget
{
	Q_OBJECT

	public:
		LikedTab(Profile *profile, DownloadQueue *downloadQueue, MainWindow *parent);
		WallCursor *wallCursor() const;
		void zoomWall(int direction);
		void focusFilter();
		void applyShape();

	signals:
		void imageHovered(const QSharedPointer<Image> &img, const QPixmap &pixmap);

	protected:
		void showEvent(QShowEvent *event) override;

	private:
		void refresh();
		void showMore();

		Profile *m_profile;
		DownloadQueue *m_downloadQueue;
		MainWindow *m_parent;
		QLabel *m_count, *m_empty;
		QLineEdit *m_filter;
		QComboBox *m_order;
		QPushButton *m_downloadAll, *m_more, *m_shape;
		VerticalScrollArea *m_scroll;
		WallCursor *m_wallCursor;
		QWidget *m_wallWidget;
		FixedSizeGridLayout *m_wall = nullptr;
		QTimer *m_timer;
		QList<QSharedPointer<Image>> m_images;
		QList<ImagePreview*> m_previews;
		int m_shown = 0;
		bool m_dirty = true;
};

#endif // LIKED_TAB_H
