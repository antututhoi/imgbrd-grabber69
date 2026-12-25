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
		void hoverImage(const QSharedPointer<Image> &img, const QPixmap &pixmap);

	signals:
		void open(const QString &tag);
		void openInNewTab(const QString &tag);

	protected:
		void changeEvent(QEvent *event) override;

	private:
		void showHovered();
		void updatePicture();
		void refresh();
		void refreshIcons();
		void tagMenu(const QString &tag);
		void changeSearch(const QString &tag, const QString &prefix);

		Profile *m_profile;
		QPointer<SearchTab> m_tab;
		QMetaObject::Connection m_tagsConnection;
		QMetaObject::Connection m_destroyedConnection;
		QMetaObject::Connection m_picturesConnection;
		QTimer *m_hoverTimer;
		QSharedPointer<Image> m_nextImage, m_image;
		QPixmap m_nextPixmap, m_pixmap;
		bool m_pageMode = false;

		QPushButton *m_buttonPicture, *m_buttonPage;
		QScrollArea *m_scroll;
		PictureBox *m_picture;
		QLabel *m_title, *m_info, *m_hint;
		QWidget *m_actions;
		QPushButton *m_download, *m_openImage, *m_browser;
		TagCloud *m_tags;
};

#endif // DETAILS_PANEL_H
