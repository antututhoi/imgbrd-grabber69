#ifndef READABLE_COLOR_H
#define READABLE_COLOR_H

#include <QColor>
#include <QString>


// 69: keeps coloured text readable, whatever the theme.
QColor themeBackground();
double contrastRatio(const QColor &a, const QColor &b);
QColor readableColor(const QColor &color, const QColor &background, double minimum = 4.5);
QColor readableColor(const QColor &color);
QString readableColor(const QString &color);

#endif // READABLE_COLOR_H
