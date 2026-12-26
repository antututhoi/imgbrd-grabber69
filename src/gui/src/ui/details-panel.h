#ifndef DETAILS_PANEL_H
#define DETAILS_PANEL_H

#include <QList>
#include <QMetaObject>
#include <QPixmap>
#include <QPointer>
#include <QSharedPointer>
#include <QWidget>
#include "tabs/search-tab.h"


class Image;
class Profile;
class QLabel;
class QPushButton;
class QScrollArea;
class QTimer;
class Site;
class Tag;
class TagCloud;

// The picture at the top of the panel
class PictureBox : public QWidget
{
	Q_OBJECT

	public:
		explicit PictureBox(QWidget *parent = nullptr);
		void setPixmap(const QPixmap &pixmap, const QSize &shape);
		bool hasHeightForWidth() const override;
		int heightForWidth(int width) const override;
		QSize sizeHint() const override;

	signals:
		void clicked();

	protected:
		void paintEvent(QPaintEvent *event) override;
		void mouseReleaseEvent(QMouseEvent *event) override;

	private:
		QPixmap m_pixmap;
		QSize m_shape;
};

// 69: picture under the mouse with its details and tags, or the tags of the whole page
class DetailsPanel : public QWidget
{
	Q_OBJECT

	public:
		explicit DetailsPanel(Profile *profile, QWidget *parent = nullptr);

	public slots:
		void tabChanged(SearchTab *tab);
		void setPage(QWidget *page); // the page with the pictures: a search tab or the liked pictures
		void lockImage(const QSharedPointer<Image> &img, const QPixmap &pixmap); // shown by the viewer
		void unlockImage();
		void hoverImage(const QSharedPointer<Image> &img, const QPixmap &pixmap);

	signals:
		void open(const QString &tag);
		void openInNewTab(const QString &tag);
		void openImage(const QSharedPointer<Image> &img);
		void saveImage(const QSharedPointer<Image> &img);
		void previewTag(const Tag &tag, Site *site);

	protected:
		void changeEvent(QEvent *event) override;

	public slots:
		void changeSearch(const QString &tag, const QString &prefix);

	private:
		enum Mode { Picture, PageTags, Comments };
		void setMode(Mode mode);
		Mode mode() const; // there are no page tags without a page
		void loadComments();
		void showHovered();
		void updatePicture();
		void refresh();
		void refreshIcons();
		void tagMenu(const QString &tag);

		Profile *m_profile;
		QPointer<SearchTab> m_tab;
		QPointer<QWidget> m_page;
		bool m_locked = false;
		const Image *m_commentsOf = nullptr;
		QMetaObject::Connection m_tagsConnection;
		QMetaObject::Connection m_destroyedConnection;
		QMetaObject::Connection m_picturesConnection;
		QTimer *m_hoverTimer;
		QSharedPointer<Image> m_nextImage, m_image;
		QPixmap m_nextPixmap, m_pixmap;
		Mode m_mode = Picture;
		bool m_backToPage = false;

		QPushButton *m_buttonPicture, *m_buttonPage, *m_buttonComments;
		QScrollArea *m_scroll;
		PictureBox *m_picture;
		QLabel *m_title, *m_info, *m_hint, *m_comments;
		QWidget *m_actions;
		QPushButton *m_download, *m_openImage, *m_browser, *m_like;
		TagCloud *m_tags;
};

#endif // DETAILS_PANEL_H
