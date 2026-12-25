#ifndef IMAGE_VIEW_H
#define IMAGE_VIEW_H

#include <QImage>
#include <QList>
#include <QPixmap>
#include <QPointF>
#include <QWidget>
#include "site-extras.h"


class QTimer;

// 69: picture with zoom, drag and translation notes
class ImageView : public QWidget
{
	Q_OBJECT

	public:
		explicit ImageView(QWidget *parent = nullptr);
		void setPlaceholder(const QPixmap &pixmap, const QSize &fullSize); // small picture shown while the real one loads
		void setImage(const QImage &image, bool scaleUp);
		void setNotes(const QList<SiteNote> &notes, const QSize &fullSize);
		void setNotesVisible(bool visible);
		void setWheelZoom(bool zoom);
		bool isFit() const;
		void fit();
		void zoomBy(double factor, QPointF center = QPointF());
		void actualSize();

	signals:
		void wheelStep(int direction);
		void zoomChanged(int percent);
		void middleClicked();

	protected:
		void paintEvent(QPaintEvent *event) override;
		void resizeEvent(QResizeEvent *event) override;
		void wheelEvent(QWheelEvent *event) override;
		void mousePressEvent(QMouseEvent *event) override;
		void mouseMoveEvent(QMouseEvent *event) override;
		void mouseReleaseEvent(QMouseEvent *event) override;
		void mouseDoubleClickEvent(QMouseEvent *event) override;
		void leaveEvent(QEvent *event) override;

	private:
		QSizeF baseSize() const;
		double fitZoom() const;
		QRectF imageRect() const;
		void clampOffset();
		void refine();
		void updateCursor();
		int noteAt(const QPointF &pos) const;

		QImage m_image;
		QPixmap m_scaled; // smooth version for the current zoom
		double m_scaledZoom = 0;
		QPixmap m_placeholder;
		QSize m_placeholderSize;
		bool m_scaleUp = false;
		bool m_fit = true;
		double m_zoom = 1;
		QPointF m_offset;
		QPointF m_last;
		bool m_dragging = false;
		bool m_wheelZoom = false;
		int m_wheelSum = 0;
		QTimer *m_refineTimer;
		QList<SiteNote> m_notes;
		QSize m_notesSize;
		bool m_notesVisible = true;
		int m_hoverNote = -1;
};

#endif // IMAGE_VIEW_H
