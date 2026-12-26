#ifndef WALL_TILE_H
#define WALL_TILE_H

#include <QColor>
#include <QPixmap>
#include <QStringList>
#include <QWidget>


// 69: one picture of the picture wall
class WallTile : public QWidget
{
	Q_OBJECT

	public:
		explicit WallTile(QWidget *parent = nullptr);
		~WallTile() override;
		void setPixmap(const QPixmap &pixmap);
		const QPixmap &pixmap() const;
		void setError(bool error);
		void setBadge(const QString &badge);
		void setCounter(const QString &counter);
		void setCaption(const QString &caption);
		void setTitle(const QString &title);
		void setMark(const QColor &color);
		void setSaved(bool saved);
		bool isSaved() const;
		void setWasSaved(bool was); // downloaded one day, but the file is somewhere else now
		void setLiked(bool liked);
		void setMarked(const QStringList &tags);
		void setFrame(const QPixmap &frame); // moving picture, on top of the normal one
		void setChecked(bool checked);
		bool isChecked() const;
		void setSelecting(bool selecting);
		void setInvertToggle(bool invertToggle);
		void setProgress(qint64 current, qint64 max);
		void setUnavailable(const QStringList &buttons); // buttons which make no sense for this picture
		void setSelectable(bool selectable);
		void setPlain(bool plain); // no buttons at all, the check stays visible
		void setCurrent(bool current); // frame of the keyboard
		static void setTooltipsEnabled(bool enabled);
		static void setWhole(bool whole); // the whole picture, else it fills the tile
		static void setMarks(int style, const QColor &saved, const QColor &liked); // for downloaded and liked pictures, see below
		enum MarkStyle { FrameAndSign, SignOnly, FrameAndDark };
		static QColor savedColor();
		static QColor likedColor();
		static void setButtons(const QStringList &buttons, bool check); // from the corner to the left, for every picture

	signals:
		void clicked();
		void toggled(bool checked, bool range);
		void buttonClicked(const QString &button);
		void middleClicked();
		void hovered();
		void left();
		void pixmapTooSmall(int width);

	protected:
		bool event(QEvent *event) override;
		void enterEvent(QEnterEvent *event) override;
		void leaveEvent(QEvent *event) override;
		void keyPressEvent(QKeyEvent *event) override;
		void mouseMoveEvent(QMouseEvent *event) override;
		void mousePressEvent(QMouseEvent *event) override;
		void mouseReleaseEvent(QMouseEvent *event) override;
		void paintEvent(QPaintEvent *event) override;

	private:
		enum Zone { None = -3, Picture = -2, Check = -1 }; // 0 and more: the buttons
		QRectF zoneRect(int zone) const;
		int zoneAt(const QPointF &pos) const;
		QStringList visibleButtons() const;
		void updateCache();
		void drawPill(QPainter &painter, const QRectF &rect, const QColor &color) const;

		QPixmap m_pixmap;
		QPixmap m_cache;
		QPixmap m_frame;
		QSize m_cacheSize;
		bool m_cacheWhole = false;
		QString m_badge, m_counter, m_caption, m_title;
		QColor m_mark;
		bool m_error = false;
		bool m_saved = false;
		bool m_wasSaved = false;
		bool m_liked = false;
		bool m_marked = false;
		bool m_checked = false;
		bool m_selecting = false;
		bool m_invertToggle = false;
		bool m_hover = false;
		bool m_plain = false;
		bool m_current = false;
		bool m_selectable = true;
		QStringList m_unavailable;
		int m_askedWidth = 0;
		qint64 m_progress = 0;
		qint64 m_progressMax = 0;
		int m_zone = None;
		int m_pressed = None;
		static bool s_tooltips, s_check, s_whole;
		static int s_marks;
		static QColor s_savedColor, s_likedColor;
		static QStringList s_buttons;
};

#endif // WALL_TILE_H
