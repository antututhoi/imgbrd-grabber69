#ifndef WALL_TILE_H
#define WALL_TILE_H

#include <QColor>
#include <QPixmap>
#include <QWidget>


// 69: one picture of the picture wall
class WallTile : public QWidget
{
	Q_OBJECT

	public:
		explicit WallTile(QWidget *parent = nullptr);
		void setPixmap(const QPixmap &pixmap);
		const QPixmap &pixmap() const;
		void setError(bool error);
		void setBadge(const QString &badge);
		void setCounter(const QString &counter);
		void setCaption(const QString &caption);
		void setTitle(const QString &title);
		void setMark(const QColor &color);
		void setSaved(bool saved);
		void setChecked(bool checked);
		bool isChecked() const;
		void setSelecting(bool selecting);
		void setInvertToggle(bool invertToggle);
		void setProgress(qint64 current, qint64 max);
		void setHasBrowser(bool hasBrowser);
		static void setTooltipsEnabled(bool enabled);

	signals:
		void clicked();
		void toggled(bool checked, bool range);
		void downloadRequested();
		void browserRequested();
		void hovered();
		void pixmapTooSmall(int width);

	protected:
		bool event(QEvent *event) override;
		void enterEvent(QEnterEvent *event) override;
		void leaveEvent(QEvent *event) override;
		void mouseMoveEvent(QMouseEvent *event) override;
		void mousePressEvent(QMouseEvent *event) override;
		void mouseReleaseEvent(QMouseEvent *event) override;
		void paintEvent(QPaintEvent *event) override;

	private:
		enum Zone { None, Picture, Check, Download, Browser };
		QRectF zoneRect(Zone zone) const;
		Zone zoneAt(const QPointF &pos) const;
		void updateCache();
		void drawPill(QPainter &painter, const QRectF &rect, const QColor &color) const;

		QPixmap m_pixmap;
		QPixmap m_cache;
		QSize m_cacheSize;
		QString m_badge, m_counter, m_caption, m_title;
		QColor m_mark;
		bool m_error = false;
		bool m_saved = false;
		bool m_checked = false;
		bool m_selecting = false;
		bool m_invertToggle = false;
		bool m_hover = false;
		bool m_hasBrowser = true;
		int m_askedWidth = 0;
		qint64 m_progress = 0;
		qint64 m_progressMax = 0;
		Zone m_zone = None;
		Zone m_pressed = None;
		static bool s_tooltips;
};

#endif // WALL_TILE_H
