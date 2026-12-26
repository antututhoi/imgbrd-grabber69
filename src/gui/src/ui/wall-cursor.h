#ifndef WALL_CURSOR_H
#define WALL_CURSOR_H

#include <QList>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QRect>
#include <functional>


class Image;
class ImagePreview;
class QScrollArea;
struct ShortcutTrigger;

// 69: the picture of the wall which is used by the keyboard, with a frame around it
class WallCursor : public QObject
{
	Q_OBJECT

	public:
		WallCursor(QScrollArea *area, std::function<QList<ImagePreview*>()> previews, QObject *parent);
		ImagePreview *target(const ShortcutTrigger &trigger) const; // the picture for an action
		ImagePreview *current() const;
		void setCurrent(ImagePreview *preview, bool frame);
		void showImage(const Image *image, bool frame); // after the viewer
		void mouseOver(ImagePreview *preview);
		void focus();
		void showStart(); // frame on the picture where the arrows begin
		QWidget *area() const;
		bool contains(const QWidget *widget) const;

		void move(int right, int down);
		void movePage(int direction);
		void moveToEnd(bool last);

	private:
		QList<ImagePreview*> previews() const; // which can be seen on the wall
		QRect place(const ImagePreview *preview) const;
		QRect screen() const;
		ImagePreview *start() const;

		QPointer<QScrollArea> m_area;
		std::function<QList<ImagePreview*>()> m_previews;
		QPointer<ImagePreview> m_current;
		QMetaObject::Connection m_goneConnection;
		bool m_frame = false;
		QPoint m_mouse;
};

#endif // WALL_CURSOR_H
