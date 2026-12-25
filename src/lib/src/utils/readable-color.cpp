#include "utils/readable-color.h"
#include <QCoreApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QVariant>
#include <QtMath>


// The theme loader stores the real background in the "themeBackground" property (a style sheet does not change the palette).
QColor themeBackground()
{
	auto *app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
	if (app == nullptr) {
		return Qt::white;
	}
	const QColor color = app->property("themeBackground").value<QColor>();
	return color.isValid() ? color : QGuiApplication::palette().color(QPalette::Window);
}

static double luminance(const QColor &color)
{
	auto channel = [](double v) { return v <= 0.03928 ? v / 12.92 : qPow((v + 0.055) / 1.055, 2.4); };
	return 0.2126 * channel(color.redF()) + 0.7152 * channel(color.greenF()) + 0.0722 * channel(color.blueF());
}

double contrastRatio(const QColor &a, const QColor &b)
{
	const double la = luminance(a);
	const double lb = luminance(b);
	return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}

// Only dark backgrounds are corrected: the default colours were chosen for a white one.
QColor readableColor(const QColor &color, const QColor &background, double minimum)
{
	if (!color.isValid() || luminance(background) > 0.18 || contrastRatio(color, background) >= minimum) {
		return color;
	}

	// Black and greys (usually "just normal text") become light grey
	if (color.hslSaturationF() < 0.12) {
		return color.lightnessF() < 0.12 ? QColor("#e6e6ec") : QColor("#a4a4ae");
	}

	QColor result = color;
	for (int i = 1; i <= 40; ++i) {
		const double t = i / 40.0;
		result = QColor::fromRgbF(
			static_cast<float>(color.redF() + (1 - color.redF()) * t),
			static_cast<float>(color.greenF() + (1 - color.greenF()) * t),
			static_cast<float>(color.blueF() + (1 - color.blueF()) * t)
		);
		if (contrastRatio(result, background) >= minimum) {
			break;
		}
	}
	return result;
}

QColor readableColor(const QColor &color)
{ return readableColor(color, themeBackground()); }

QString readableColor(const QString &color)
{
	const QColor parsed(color);
	return parsed.isValid() ? readableColor(parsed).name() : color;
}
