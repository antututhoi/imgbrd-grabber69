#include "ui/ui-colors.h"
#include <QApplication>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QSettings>
#include <QWidget>


static UiColors s_colors;
static bool s_colorsSet = false;

QColor mixColors(const QColor &a, const QColor &b, double t)
{
	return QColor::fromRgbF(
		static_cast<float>(a.redF() * (1 - t) + b.redF() * t),
		static_cast<float>(a.greenF() * (1 - t) + b.greenF() * t),
		static_cast<float>(a.blueF() * (1 - t) + b.blueF() * t));
}

const UiColors &uiColors()
{
	if (!s_colorsSet) {
		guessUiColors();
	}
	return s_colors;
}

void setUiColors(const UiColors &colors)
{
	s_colors = colors;
	s_colorsSet = true;
	qApp->setProperty("themeBackground", colors.bg);
}

void guessUiColors()
{
	// A style sheet changes the palette of the widgets it applies to, so we look at one
	QWidget probe;
	probe.ensurePolished();
	const QPalette pal = probe.palette();

	UiColors c;
	c.bg = pal.color(QPalette::Window);
	c.text = pal.color(QPalette::WindowText);
	c.dark = c.bg.lightnessF() < 0.5;
	c.surf = mixColors(c.bg, c.text, 0.05);
	c.surf2 = mixColors(c.bg, c.text, 0.11);
	c.field = c.bg;
	c.dim = mixColors(c.bg, c.text, 0.62);
	c.dim2 = mixColors(c.bg, c.text, 0.4);
	c.outline = mixColors(c.bg, c.text, 0.18);
	c.outline2 = mixColors(c.bg, c.text, 0.32);
	c.accent = pal.color(QPalette::Highlight);
	c.onAccent = pal.color(QPalette::HighlightedText);
	c.tonal = mixColors(c.bg, c.accent, c.dark ? 0.35 : 0.2);
	c.tonalHover = mixColors(c.bg, c.accent, c.dark ? 0.48 : 0.32);
	c.onTonal = c.text;
	setUiColors(c);
}

bool isWorkspace(const QSettings *settings)
{
	return settings->value("Interface/workspace69", true).toBool();
}


// M, L, C and Z like in SVG (absolute coordinates), "O x y r" is a circle and "R x y w h r" a rounded rectangle
static QPainterPath parseIcon(const QString &data)
{
	QPainterPath path;
	const QStringList parts = data.split(' ', Qt::SkipEmptyParts);
	int i = 0;
	auto next = [&]() { return i < parts.count() ? parts[i++].toDouble() : 0.0; };
	while (i < parts.count()) {
		const QChar command = parts[i++].at(0);
		if (command == 'M') {
			const double x = next(), y = next();
			path.moveTo(x, y);
		} else if (command == 'L') {
			const double x = next(), y = next();
			path.lineTo(x, y);
		} else if (command == 'C') {
			const double a = next(), b = next(), c = next(), d = next(), e = next(), f = next();
			path.cubicTo(a, b, c, d, e, f);
		} else if (command == 'O') {
			const double x = next(), y = next(), r = next();
			path.addEllipse(QPointF(x, y), r, r);
		} else if (command == 'R') {
			const double x = next(), y = next(), w = next(), h = next(), r = next();
			path.addRoundedRect(QRectF(x, y, w, h), r, r);
		} else if (command == 'Z') {
			path.closeSubpath();
		}
	}
	return path;
}

void drawIcon69(QPainter &painter, const QString &name, const QRectF &rect, const QColor &color)
{
	static const QHash<QString, QString> icons {
		{ "search", "O 10.5 10.5 6.5 M 15.5 15.5 L 20.5 20.5" },
		{ "star", "M 12 3.5 L 14.6 8.9 L 20.5 9.7 L 16.2 13.8 L 17.3 19.7 L 12 16.9 L 6.7 19.7 L 7.8 13.8 L 3.5 9.7 L 9.4 8.9 Z" },
		{ "starFull", "M 12 3.5 L 14.6 8.9 L 20.5 9.7 L 16.2 13.8 L 17.3 19.7 L 12 16.9 L 6.7 19.7 L 7.8 13.8 L 3.5 9.7 L 9.4 8.9 Z" },
		{ "heart", "M 12 20 C 5 15 3 11.8 3 8.6 C 3 6 5 4 7.5 4 C 9.4 4 11.1 5 12 6.8 C 12.9 5 14.6 4 16.5 4 C 19 4 21 6 21 8.6 C 21 11.8 19 15 12 20 Z" },
		{ "heartFull", "M 12 20 C 5 15 3 11.8 3 8.6 C 3 6 5 4 7.5 4 C 9.4 4 11.1 5 12 6.8 C 12.9 5 14.6 4 16.5 4 C 19 4 21 6 21 8.6 C 21 11.8 19 15 12 20 Z" },
		{ "eye", "M 2.5 12 C 6 6.5 9 5.2 12 5.2 C 15 5.2 18 6.5 21.5 12 C 18 17.5 15 18.8 12 18.8 C 9 18.8 6 17.5 2.5 12 Z O 12 12 2.9" },
		{ "eyeOff", "M 2.5 12 C 6 6.5 9 5.2 12 5.2 C 15 5.2 18 6.5 21.5 12 C 18 17.5 15 18.8 12 18.8 C 9 18.8 6 17.5 2.5 12 Z M 4 20 L 20 4" },
		{ "clock", "O 12 12 8.5 M 12 7 L 12 12 L 15.5 14" },
		{ "pin", "M 9 3.5 L 15 3.5 L 14.2 10 L 17.5 13.5 L 6.5 13.5 L 9.8 10 Z M 12 13.5 L 12 20.5" },
		{ "comment", "M 4 5.5 C 4 4.7 4.7 4 5.5 4 L 18.5 4 C 19.3 4 20 4.7 20 5.5 L 20 15 C 20 15.8 19.3 16.5 18.5 16.5 L 11 16.5 L 6.5 20.5 L 6.5 16.5 L 5.5 16.5 C 4.7 16.5 4 15.8 4 15 Z" },
		{ "note", "R 4 4 16 16 2.5 M 8 9 L 16 9 M 8 13 L 13 13" },
		{ "full", "M 4 9 L 4 4 L 9 4 M 15 4 L 20 4 L 20 9 M 20 15 L 20 20 L 15 20 M 9 20 L 4 20 L 4 15" },
		{ "slides", "R 3.5 4.5 17 12 2 M 10 8 L 14.5 10.5 L 10 13 Z M 8 20 L 16 20" },
		{ "window", "R 4 7.5 12.5 12.5 2 M 9 7.5 L 9 5.5 C 9 4.7 9.7 4 10.5 4 L 18.5 4 C 19.3 4 20 4.7 20 5.5 L 20 13.5 C 20 14.3 19.3 15 18.5 15 L 16.5 15" },
		{ "sort", "M 7 5 L 7 19 M 3.8 15.8 L 7 19 L 10.2 15.8 M 13.5 6.5 L 20 6.5 M 13.5 12 L 18.5 12 M 13.5 17.5 L 16.5 17.5" },
		{ "retry", "M 19 12 C 19 16 16 19 12 19 C 8 19 5 16 5 12 C 5 8 8 5 12 5 C 14.6 5 16.8 6.2 18 8.2 M 18.5 4 L 18.5 8.5 L 14 8.5" },
		{ "trash", "M 4.5 6.5 L 19.5 6.5 M 9 6.5 L 9 4 L 15 4 L 15 6.5 M 6.5 6.5 L 7.5 20 L 16.5 20 L 17.5 6.5" },
		{ "download", "M 12 4 L 12 15 M 7 10.5 L 12 15.5 L 17 10.5 M 4.5 19.5 L 19.5 19.5" },
		{ "bell", "M 6 16.5 L 6 11 C 6 7.2 8.6 4.5 12 4.5 C 15.4 4.5 18 7.2 18 11 L 18 16.5 M 4 16.5 L 20 16.5 M 10 19.8 C 10.8 20.8 13.2 20.8 14 19.8" },
		{ "log", "R 4.5 3.5 15 17 2.5 M 8.5 8.5 L 15.5 8.5 M 8.5 12 L 15.5 12 M 8.5 15.5 L 12.5 15.5" },
		{ "gear", "O 12 12 3 M 12 3 L 12 5.5 M 12 18.5 L 12 21 M 3 12 L 5.5 12 M 18.5 12 L 21 12 M 5.6 5.6 L 7.4 7.4 M 16.6 16.6 L 18.4 18.4 M 5.6 18.4 L 7.4 16.6 M 16.6 7.4 L 18.4 5.6 O 12 12 6.5" },
		{ "folder", "M 3.5 18 L 3.5 6.5 C 3.5 5.7 4.2 5 5 5 L 9.5 5 L 11.8 7.5 L 19 7.5 C 19.8 7.5 20.5 8.2 20.5 9 L 20.5 18 C 20.5 18.8 19.8 19.5 19 19.5 L 5 19.5 C 4.2 19.5 3.5 18.8 3.5 18 Z" },
		{ "folderOpen", "M 3.5 17.5 L 3.5 6.5 C 3.5 5.7 4.2 5 5 5 L 9 5 L 11 7.5 L 17 7.5 C 17.9 7.5 18.5 8.1 18.5 9 L 18.5 10.5 M 3.8 18.6 L 6.6 11.4 C 6.8 10.8 7.3 10.5 7.9 10.5 L 20.2 10.5 C 21 10.5 21.5 11.2 21.2 12 L 18.9 18 C 18.6 18.7 18 19 17.4 19 L 4.6 19 C 4 19 3.6 18.9 3.5 17.5" },
		{ "panels", "R 3.5 4.5 17 15 2.5 M 9 4.5 L 9 19.5 M 15 4.5 L 15 19.5" },
		{ "plus", "M 12 5 L 12 19 M 5 12 L 19 12" },
		{ "minus", "M 5 12 L 19 12" },
		{ "filter", "M 4 5.5 L 20 5.5 L 14 12.8 L 14 18.5 L 10 20.5 L 10 12.8 Z" },
		{ "close", "M 6 6 L 18 18 M 18 6 L 6 18" },
		{ "check", "M 5 12.5 L 10 17.5 L 19.5 7" },
		{ "browser", "O 12 12 8.5 M 3.5 12 L 20.5 12 M 12 3.5 C 7.8 8 7.8 16 12 20.5 M 12 3.5 C 16.2 8 16.2 16 12 20.5" },
		{ "play", "M 8.5 5.5 L 18.5 12 L 8.5 18.5 Z" },
		{ "pause", "M 9 6 L 9 18 M 15 6 L 15 18" },
		{ "lock", "R 5.5 10.5 13 9.5 2.5 M 8.5 10.5 L 8.5 8 C 8.5 3.4 15.5 3.4 15.5 8 L 15.5 10.5" },
		{ "left", "M 14.5 6 L 8.5 12 L 14.5 18" },
		{ "right", "M 9.5 6 L 15.5 12 L 9.5 18" },
		{ "first", "M 12.5 6 L 6.5 12 L 12.5 18 M 18.5 6 L 12.5 12 L 18.5 18" },
		{ "last", "M 5.5 6 L 11.5 12 L 5.5 18 M 11.5 6 L 17.5 12 L 11.5 18" },
		{ "image", "R 3.5 4.5 17 15 2.5 O 8.7 9.5 1.6 M 4 17.5 L 9.5 13 L 12.5 15.5 L 16 11.5 L 20.2 16" },
		{ "tune", "M 4 7.5 L 11 7.5 M 17 7.5 L 20 7.5 O 14 7.5 2.4 M 4 16.5 L 7 16.5 M 13 16.5 L 20 16.5 O 10 16.5 2.4" },
		{ "queue", "M 4 6.5 L 20 6.5 M 4 12 L 20 12 M 4 17.5 L 11 17.5 M 17 14.5 L 17 20.5 M 14 17.5 L 20 17.5" },
		{ "all", "R 3.5 3.5 7 7 1.5 R 13.5 3.5 7 7 1.5 R 3.5 13.5 7 7 1.5 R 13.5 13.5 7 7 1.5" },
		{ "small", "R 8 8 8 8 1.5" },
		{ "tag", "M 3.5 11.5 L 3.5 5 C 3.5 4.2 4.2 3.5 5 3.5 L 11.5 3.5 L 20.5 12.5 L 12.5 20.5 Z O 8 8 1.3" },
		{ "copy", "R 8.5 8.5 12 12 2.5 M 15.5 8.5 L 15.5 6 C 15.5 4.6 14.4 3.5 13 3.5 L 6 3.5 C 4.6 3.5 3.5 4.6 3.5 6 L 3.5 13 C 3.5 14.4 4.6 15.5 6 15.5 L 8.5 15.5" },
		{ "hash", "M 9.7 4 L 7.7 20 M 16.3 4 L 14.3 20 M 4.5 9 L 20 9 M 4 15 L 19.5 15" },
		{ "link", "M 9.5 14.5 L 14.5 9.5 M 11 7 L 13.2 4.8 C 14.9 3.1 17.5 3.1 19.2 4.8 C 20.9 6.5 20.9 9.1 19.2 10.8 L 17 13 M 13 17 L 10.8 19.2 C 9.1 20.9 6.5 20.9 4.8 19.2 C 3.1 17.5 3.1 14.9 4.8 13.2 L 7 11" },
		{ "edit", "M 4 20 L 5 15.5 L 16 4.5 C 16.8 3.7 18.2 3.7 19 4.5 L 19.5 5 C 20.3 5.8 20.3 7.2 19.5 8 L 8.5 19 Z M 14 6.5 L 17.5 10" },
		{ "saveAs", "M 10.5 4 L 10.5 13 M 6.5 9.5 L 10.5 13.5 L 14.5 9.5 M 4 19.5 L 10.5 19.5 M 13.8 20.2 L 14.4 17.4 L 18.8 13 L 21 15.2 L 16.6 19.6 Z" },
		{ "tabPlus", "M 11.5 19.5 L 5.5 19.5 C 4.4 19.5 3.5 18.6 3.5 17.5 L 3.5 6.5 C 3.5 5.4 4.4 4.5 5.5 4.5 L 11 4.5 L 12.5 8.5 L 18.5 8.5 C 19.6 8.5 20.5 9.4 20.5 10.5 L 20.5 12 M 17.5 14.5 L 17.5 20.5 M 14.5 17.5 L 20.5 17.5" },
		{ "undo", "M 8.5 5 L 4.5 9 L 8.5 13 M 4.5 9 L 14 9 C 17.3 9 19.5 11.2 19.5 14 C 19.5 16.8 17.3 19 14 19 L 8 19" },
		{ "info", "O 12 12 8.5 M 12 11.2 L 12 16.2 M 12 7.8 L 12 7.9" },
		{ "warning", "M 12 4 L 21 19.5 L 3 19.5 Z M 12 10 L 12 14 M 12 16.7 L 12 16.8" },
		{ "bug", "R 8 8 8 12 4 M 9 8.3 C 9 4 15 4 15 8.3 M 4 8.5 L 8 11 M 20 8.5 L 16 11 M 3.5 14.5 L 8 14.5 M 16 14.5 L 20.5 14.5 M 4.8 20 L 8.6 17.6 M 19.2 20 L 15.4 17.6" },
		{ "code", "M 8.5 7 L 3.5 12 L 8.5 17 M 15.5 7 L 20.5 12 L 15.5 17" },
		{ "exit", "M 10 4 L 6 4 C 4.9 4 4 4.9 4 6 L 4 18 C 4 19.1 4.9 20 6 20 L 10 20 M 9.5 12 L 20 12 M 16 8 L 20 12 L 16 16" },
		{ "ban", "O 12 12 8.5 M 6 6 L 18 18" },
		{ "up", "M 6 14.5 L 12 8.5 L 18 14.5" },
		{ "down", "M 6 9.5 L 12 15.5 L 18 9.5" },
		{ "top", "M 6 18 L 12 12 L 18 18 M 6 12 L 12 6 L 18 12" },
		{ "bottom", "M 6 6 L 12 12 L 18 6 M 6 12 L 12 18 L 18 12" },
		{ "select", "R 4 4 16 16 4.5" },
		{ "selected", "R 4 4 16 16 4.5 M 8 12.3 L 11 15.3 L 16.3 9.3" },
		{ "wide", "R 3 6.5 18 11 2" },
		{ "tall", "R 6.5 3 11 18 2" },
		{ "file", "M 13.5 3.5 L 7 3.5 C 5.9 3.5 5 4.4 5 5.5 L 5 18.5 C 5 19.6 5.9 20.5 7 20.5 L 17 20.5 C 18.1 20.5 19 19.6 19 18.5 L 19 9 Z M 13.5 3.5 L 13.5 9 L 19 9" },
		{ "folderPlus", "M 12 19.5 L 5 19.5 C 4.2 19.5 3.5 18.8 3.5 18 L 3.5 6.5 C 3.5 5.7 4.2 5 5 5 L 9.5 5 L 11.8 7.5 L 19 7.5 C 19.8 7.5 20.5 8.2 20.5 9 L 20.5 12 M 17.5 14.5 L 17.5 20.5 M 14.5 17.5 L 20.5 17.5" },
		{ "dotFull", "O 12 12 5" },
		{ "masonry", "R 3.5 3.5 7 10 1.5 R 13.5 3.5 7 5.5 1.5 R 3.5 16.5 7 4 1.5 R 13.5 12 7 8.5 1.5" },
		{ "drive", "M 3.5 14.5 L 6 6.5 C 6.2 5.6 6.9 5 7.8 5 L 16.2 5 C 17.1 5 17.8 5.6 18 6.5 L 20.5 14.5 R 3.5 13.5 17 6 2 M 16.5 16.5 L 16.5 16.6" },
		{ "keyboard", "R 2.5 6 19 12.5 2.5 M 6.3 10 L 6.3 10.1 M 10.1 10 L 10.1 10.1 M 13.9 10 L 13.9 10.1 M 17.7 10 L 17.7 10.1 M 8 14.5 L 16 14.5" },
		{ "mouse", "R 7 3.5 10 17 5 M 12 7 L 12 10" },
		{ "stack", "M 7.5 3.5 L 18.5 3.5 C 19.6 3.5 20.5 4.4 20.5 5.5 L 20.5 16.5 R 3.5 7.5 13 13 2.5" },
	};
	static QHash<QString, QPainterPath> cache;

	auto it = cache.constFind(name);
	if (it == cache.constEnd()) {
		it = cache.insert(name, parseIcon(icons.value(name)));
	}

	// The lines have the same thickness on the screen for every icon, only the big drawings are a bit thicker
	const qreal size = qMax<qreal>(1, rect.width());
	const qreal line = size <= 13 ? 1.4 : (size <= 26 ? 1.6 : 1.6 + (size - 26) * 0.04);

	painter.save();
	painter.setRenderHint(QPainter::Antialiasing);
	painter.translate(rect.topLeft());
	painter.scale(size / 24.0, rect.height() / 24.0);
	painter.setBrush(name == QLatin1String("play") || name.endsWith(QLatin1String("Full")) ? QBrush(color) : QBrush(Qt::NoBrush));
	painter.setPen(QPen(color, line * 24.0 / size, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	painter.drawPath(it.value());
	painter.restore();
}


// Draws the icon when it is needed: always sharp, and it follows the colours of the theme
class IconEngine69 : public QIconEngine
{
	public:
		IconEngine69(QString name, const QColor &color, bool menu)
			: m_name(std::move(name)), m_color(color), m_menu(menu)
		{}

		void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
		{
			Q_UNUSED(state)
			const UiColors &c = uiColors();
			QColor color = m_color.isValid() ? m_color : (m_menu && mode != QIcon::Selected && mode != QIcon::Active ? c.text : c.onTonal);
			if (mode == QIcon::Disabled) {
				color = c.dim2;
			}
			const qreal size = qMin(rect.width(), rect.height());
			drawIcon69(*painter, m_name, QRectF(rect.x() + (rect.width() - size) / 2, rect.y() + (rect.height() - size) / 2, size, size), color);
		}
		QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
		{ return scaledPixmap(size, mode, state, 1.0); }
		QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state, qreal scale) override
		{
			// "scale" is the zoom of the screen in Windows (1.25, 1.5...), "size" does not include it
			QPixmap pixmap((QSizeF(size) * scale).toSize());
			pixmap.fill(Qt::transparent);
			pixmap.setDevicePixelRatio(scale);
			QPainter painter(&pixmap);
			paint(&painter, QRect(QPoint(0, 0), size), mode, state);
			return pixmap;
		}
		QSize actualSize(const QSize &size, QIcon::Mode mode, QIcon::State state) override
		{ Q_UNUSED(mode) Q_UNUSED(state) return size; }
		QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override
		{ Q_UNUSED(mode) Q_UNUSED(state) return { QSize(16, 16), QSize(18, 18), QSize(20, 20), QSize(24, 24) }; }
		bool isNull() override
		{ return false; }
		QString key() const override
		{ return QStringLiteral("icon69"); }
		QIconEngine *clone() const override
		{ return new IconEngine69(m_name, m_color, m_menu); }

	private:
		QString m_name;
		QColor m_color;
		bool m_menu;
};

QIcon icon69(const QString &name, const QColor &color)
{ return QIcon(new IconEngine69(name, color, false)); }
QIcon menuIcon69(const QString &name)
{ return QIcon(new IconEngine69(name, QColor(), true)); }
