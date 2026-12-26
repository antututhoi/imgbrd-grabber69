#ifndef UI_COLORS_H
#define UI_COLORS_H

#include <QColor>
#include <QIcon>
#include <QString>


class QPainter;
class QRectF;
class QSettings;

// 69: the colours of the current theme, for widgets that paint themselves
struct UiColors
{
	QColor bg, surf, surf2, field, text, dim, dim2, outline, outline2, accent, onAccent, tonal, tonalHover, onTonal;
	bool dark = false;
};

const UiColors &uiColors();
void setUiColors(const UiColors &colors);
void guessUiColors(); // for the themes which are only a style sheet

QColor mixColors(const QColor &a, const QColor &b, double t);

// Line icons drawn on a 24x24 grid: always the right colour, sharp at any size, and the same thickness everywhere
void drawIcon69(QPainter &painter, const QString &name, const QRectF &rect, const QColor &color);
QIcon icon69(const QString &name, const QColor &color = QColor()); // for buttons
QIcon menuIcon69(const QString &name); // for menus and lists

// New layout (icon rail, tab list, details panel, picture wall) or the original one
bool isWorkspace(const QSettings *settings);

#endif // UI_COLORS_H
