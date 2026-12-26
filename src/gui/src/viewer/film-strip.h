#ifndef FILM_STRIP_H
#define FILM_STRIP_H

#include <QHash>
#include <QList>
#include <QPixmap>
#include <QSet>
#include <QSharedPointer>
#include <QWidget>


class Image;
class QVariantAnimation;

// 69: row of small pictures under the viewer
class FilmStrip : public QWidget
{
	Q_OBJECT

	public:
		explicit FilmStrip(QWidget *parent = nullptr);
		void setImages(const QList<QSharedPointer<Image>> &images);
		void setCurrent(int index);
		void setSelected(const QSet<int> &selected); // pictures with a check mark
		void setMarks(const QSet<int> &downloaded, const QSet<int> &liked); // same as on the wall
		QSize sizeHint() const override;

	signals:
		void clicked(int index);

	protected:
		void paintEvent(QPaintEvent *event) override;
		void wheelEvent(QWheelEvent *event) override;
		void mouseMoveEvent(QMouseEvent *event) override;
		void mouseReleaseEvent(QMouseEvent *event) override;
		void leaveEvent(QEvent *event) override;

	private:
		QRect itemRect(int index) const;
		int itemAt(const QPoint &pos) const;
		void clampScroll();

		QList<QSharedPointer<Image>> m_images;
		QHash<const Image*, QPixmap> m_cache;
		QVariantAnimation *m_animation;
		QSet<int> m_selected, m_downloaded, m_liked;
		int m_current = -1;
		int m_hover = -1;
		double m_scroll = 0;
};

#endif // FILM_STRIP_H
