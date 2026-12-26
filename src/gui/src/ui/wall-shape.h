#ifndef WALL_SHAPE_H
#define WALL_SHAPE_H

#include <QString>
#include <functional>


class QPushButton;
class QSettings;
class QWidget;

// 69: shape of the pictures on the wall: their own one, or the same square or rectangle for all of them
namespace WallShape
{
	double ratio(const QSettings *settings); // height / width, 0 when every picture keeps its own shape
	void next(QSettings *settings);
	QString name(const QSettings *settings);
	void setIcon(QPushButton *button, const QSettings *settings);
	void showMenu(QPushButton *button, QSettings *settings, const std::function<void()> &changed);
	void apply(const QSettings *settings); // for the tiles
}

#endif // WALL_SHAPE_H
