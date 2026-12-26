#include "theme-loader.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QImage>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPointer>
#include <QStyle>
#include <QScreen>
#include <QSettings>
#include <cmath>
#include <functional>
#include "ui/ui-colors.h"


ThemeLoader::ThemeLoader(QString path, QSettings *settings, QObject *parent)
	: QObject(parent), m_path(std::move(path)), m_settings(settings)
{
	connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &ThemeLoader::themeFileChanged);
}

QStringList ThemeLoader::getAllThemes() const
{
	return QDir(m_path).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
}


// 69: helpers for the "69 Material" themes ------------------------------------------------------------
namespace
{
	QColor mix(const QColor &a, const QColor &b, double t) // NOLINT
	{
		return QColor::fromRgbF(
			static_cast<float>(a.redF() * (1 - t) + b.redF() * t),
			static_cast<float>(a.greenF() * (1 - t) + b.greenF() * t),
			static_cast<float>(a.blueF() * (1 - t) + b.blueF() * t));
	}

	// draws one indicator image at 1x and 2x (name.png and name@2x.png, picked by Qt on high-DPI screens)
	void savePng(const QString &dir, const QString &name, int w, int h, const std::function<void(QPainter &)> &draw)
	{
		for (int scale : {1, 2}) {
			QImage img(w * scale, h * scale, QImage::Format_ARGB32_Premultiplied);
			img.fill(Qt::transparent);
			QPainter p(&img);
			p.setRenderHint(QPainter::Antialiasing, true);
			p.scale(scale, scale);
			draw(p);
			p.end();
			img.save(dir + "/" + name + (scale == 2 ? "@2x" : "") + ".png");
		}
	}

	void drawSwitch(QPainter &p, bool on, const QColor &track, const QColor &border, const QColor &thumb, double thumbR, const QColor &check)
	{
		const QRectF r(1, 1, 38, 22);
		QPainterPath path;
		path.addRoundedRect(r, 11, 11);
		p.setPen(on ? Qt::NoPen : QPen(border, 2));
		p.setBrush(track);
		p.drawPath(path);
		const QPointF c(on ? 28 : 12, 12);
		p.setPen(Qt::NoPen);
		p.setBrush(thumb);
		p.drawEllipse(c, thumbR, thumbR);
		if (on && check.isValid()) {
			QPen pen(check, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
			p.setPen(pen);
			p.setBrush(Qt::NoBrush);
			QPainterPath ck;
			ck.moveTo(c + QPointF(-3.6, 0.2));
			ck.lineTo(c + QPointF(-1.0, 2.8));
			ck.lineTo(c + QPointF(3.8, -2.4));
			p.drawPath(ck);
		}
	}

	void drawChevron(QPainter &p, const QColor &c, int dir) // 0 down, 1 up, 2 right
	{
		p.setPen(QPen(c, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		p.setBrush(Qt::NoBrush);
		QPainterPath path;
		if (dir == 0) { path.moveTo(2.5, 4.5); path.lineTo(6, 8); path.lineTo(9.5, 4.5); }
		else if (dir == 1) { path.moveTo(2.5, 7.5); path.lineTo(6, 4); path.lineTo(9.5, 7.5); }
		else { path.moveTo(4.5, 2.5); path.lineTo(8, 6); path.lineTo(4.5, 9.5); }
		p.drawPath(path);
	}
}

// Menus with round corners: Windows draws a square behind them unless they are see-through before they are shown
class MenuShaper : public QObject
{
	public:
		using QObject::QObject;

	protected:
		bool eventFilter(QObject *object, QEvent *event) override
		{
			if (event->type() == QEvent::Polish && object->isWidgetType()) {
				auto *menu = qobject_cast<QMenu*>(object);
				if (menu != nullptr && !menu->isVisible() && !menu->testAttribute(Qt::WA_TranslucentBackground)) {
					menu->setWindowFlags(menu->windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
					menu->setAttribute(Qt::WA_TranslucentBackground);
				}
			}
			return QObject::eventFilter(object, event);
		}
};

static void shapeMenus(bool enabled)
{
	#ifdef Q_OS_WIN
		const bool possible = true;
	#else
		const bool possible = qEnvironmentVariableIsSet("GRABBER_ROUND_MENUS"); // needs a compositor
	#endif
	static QPointer<MenuShaper> shaper;
	if (enabled && possible && shaper == nullptr) {
		shaper = new MenuShaper(qApp);
		qApp->installEventFilter(shaper);
	} else if (!enabled && shaper != nullptr) {
		delete shaper;
	}
}

// Fills the @tokens@ of a "69 Material" style sheet and draws its images. Returns false if the theme has no palette.ini.
bool ThemeLoader::buildMaterial(const QString &dir, QString &css)
{
	const QString paletteFile = dir + "palette.ini";
	if (!QFile::exists(paletteFile)) {
		return false;
	}
	QSettings pal(paletteFile, QSettings::IniFormat);
	auto c = [&pal](const QString &key, const QString &def) { return QColor(pal.value(key, def).toString()); };
	const bool dark = pal.value("dark", true).toBool();
	const QColor bg = c("bg", "#000000"), surf = c("surf", "#111115"), surf2 = c("surf2", "#1c1c22"), text = c("text", "#ececf1"),
		dim = c("dim", "#9a9aa8"), dim2 = c("dim2", "#5c5c68"), outline = c("outline", "#2e2e38"), outline2 = c("outline2", "#4a4a56");
	QColor accent(m_settings->value("accent", "#8b7cf6").toString());
	if (!accent.isValid()) {
		accent = QColor("#8b7cf6");
	}
	const QColor tonal = mix(bg, accent, dark ? 0.26 : 0.16);
	const QColor onTonal = dark ? mix(accent, Qt::white, 0.45) : mix(accent, Qt::black, 0.4);
	const double lum = 0.299 * accent.redF() + 0.587 * accent.greenF() + 0.114 * accent.blueF();
	auto linear = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
	const double light = 0.2126 * linear(accent.redF()) + 0.7152 * linear(accent.greenF()) + 0.0722 * linear(accent.blueF()); // how bright it looks: pure green is very bright
	const QColor onAccent = lum > 0.62 || light > 0.45 ? QColor("#0a0f0a") : QColor("#ffffff");

	QMap<QString, QColor> tokens {
		{ "bg", bg }, { "surf", surf }, { "surf2", surf2 }, { "surf_alt", c("surf_alt", surf.name()) }, { "field", c("field", bg.name()) },
		{ "rail", c("rail", surf.name()) }, { "text", text }, { "dim", dim }, { "dim2", dim2 }, { "outline", outline }, { "outline2", outline2 },
		{ "scroll", c("scroll", outline2.name()) }, { "accent", accent }, { "accent_hover", dark ? mix(accent, Qt::white, 0.12) : mix(accent, Qt::black, 0.1) },
		{ "onaccent", onAccent }, { "tonal", tonal }, { "tonal_hover", mix(tonal, accent, 0.14) }, { "tonal_press", mix(tonal, accent, 0.28) },
		{ "ontonal", onTonal },
	};

	// the images go to a temp folder named after the colours, so they are drawn only once per palette + accent
	QString key;
	for (auto it = tokens.constBegin(); it != tokens.constEnd(); ++it) {
		key += it.key() + it.value().name();
	}
	const QString hash = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Md5).toHex().left(12);
	const QString gen = QDir::tempPath().replace('\\', '/') + "/grabber69-theme/" + hash;
	if (!QFile::exists(gen + "/done.txt")) {
		QDir().mkpath(gen);
		const QColor thumbOff = outline2, thumbOffHover = mix(outline2, text, 0.35);
		savePng(gen, "switch_off", 40, 24, [&](QPainter &p) { drawSwitch(p, false, surf2, outline2, thumbOff, 6, QColor()); });
		savePng(gen, "switch_off_hover", 40, 24, [&](QPainter &p) { drawSwitch(p, false, mix(surf2, text, 0.06), thumbOffHover, thumbOffHover, 7, QColor()); });
		savePng(gen, "switch_on", 40, 24, [&](QPainter &p) { drawSwitch(p, true, accent, accent, onAccent, 8.5, accent); });
		savePng(gen, "switch_on_hover", 40, 24, [&](QPainter &p) { drawSwitch(p, true, tokens["accent_hover"], accent, onAccent, 9.5, accent); });
		savePng(gen, "switch_mid", 40, 24, [&](QPainter &p) { drawSwitch(p, true, mix(surf2, accent, 0.5), accent, onAccent, 7, QColor()); });
		savePng(gen, "switch_off_dis", 40, 24, [&](QPainter &p) { drawSwitch(p, false, surf, mix(surf, outline, 0.6), mix(surf, outline2, 0.5), 6, QColor()); });
		savePng(gen, "switch_on_dis", 40, 24, [&](QPainter &p) { drawSwitch(p, true, mix(surf, text, 0.14), outline, mix(bg, text, 0.35), 8.5, QColor()); });
		auto radio = [&](const QString &name, const QColor &ring, bool on) {
			savePng(gen, name, 20, 20, [&](QPainter &p) {
				p.setPen(QPen(ring, 2));
				p.setBrush(Qt::NoBrush);
				p.drawEllipse(QPointF(10, 10), 8, 8);
				if (on) {
					p.setPen(Qt::NoPen);
					p.setBrush(ring);
					p.drawEllipse(QPointF(10, 10), 4.5, 4.5);
				}
			});
		};
		radio("radio_off", outline2, false);
		radio("radio_off_hover", mix(outline2, text, 0.35), false);
		radio("radio_on", accent, true);
		radio("radio_dis", mix(surf, outline2, 0.5), false);
		auto box = [&](const QString &name, int kind) { // 0 off, 1 on, 2 partly
			savePng(gen, name, 18, 18, [&](QPainter &p) {
				QPainterPath path;
				path.addRoundedRect(QRectF(2, 2, 14, 14), 4, 4);
				if (kind == 0) {
					p.setPen(QPen(outline2, 2));
					p.setBrush(Qt::NoBrush);
					p.drawPath(path);
					return;
				}
				p.setPen(Qt::NoPen);
				p.setBrush(accent);
				p.drawPath(path);
				p.setPen(QPen(onAccent, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
				if (kind == 1) {
					QPainterPath ck;
					ck.moveTo(5.2, 9.2);
					ck.lineTo(7.8, 11.8);
					ck.lineTo(12.8, 6.4);
					p.setBrush(Qt::NoBrush);
					p.drawPath(ck);
				} else {
					p.drawLine(QPointF(5.5, 9), QPointF(12.5, 9));
				}
			});
		};
		box("box_off", 0);
		box("box_on", 1);
		box("box_mid", 2);
		savePng(gen, "arrow_down", 12, 12, [&](QPainter &p) { drawChevron(p, dim, 0); });
		savePng(gen, "arrow_up", 12, 12, [&](QPainter &p) { drawChevron(p, dim, 1); });
		savePng(gen, "arrow_down_on", 12, 12, [&](QPainter &p) { drawChevron(p, accent, 0); });
		savePng(gen, "arrow_up_on", 12, 12, [&](QPainter &p) { drawChevron(p, accent, 1); });
		savePng(gen, "chev_right", 12, 12, [&](QPainter &p) { drawChevron(p, dim, 2); });
		savePng(gen, "chev_down", 12, 12, [&](QPainter &p) { drawChevron(p, dim, 0); });
		auto cross = [&](const QString &name, const QColor &col) {
			savePng(gen, name, 12, 12, [&](QPainter &p) {
				p.setPen(QPen(col, 1.6, Qt::SolidLine, Qt::RoundCap));
				p.drawLine(QPointF(3, 3), QPointF(9, 9));
				p.drawLine(QPointF(9, 3), QPointF(3, 9));
			});
		};
		cross("close", dim);
		cross("close_on", text);
		savePng(gen, "float", 12, 12, [&](QPainter &p) {
			p.setPen(QPen(dim, 1.4));
			p.setBrush(Qt::NoBrush);
			p.drawRoundedRect(QRectF(2, 3.5, 7, 6.5), 1.5, 1.5);
			p.drawLine(QPointF(4.5, 1.5), QPointF(10.5, 1.5));
			p.drawLine(QPointF(10.5, 1.5), QPointF(10.5, 7.5));
		});
		QFile done(gen + "/done.txt");
		if (done.open(QFile::WriteOnly)) {
			done.write("ok");
			done.close();
		}
	}

	for (auto it = tokens.constBegin(); it != tokens.constEnd(); ++it) {
		css.replace("@" + it.key() + "@", it.value().name());
	}

	// colours for what the style sheet can't reach (links, custom painted widgets)
	QPalette p = qApp->style()->standardPalette();
	p.setColor(QPalette::Window, bg);
	p.setColor(QPalette::WindowText, text);
	p.setColor(QPalette::Base, tokens["field"]);
	p.setColor(QPalette::AlternateBase, tokens["surf_alt"]);
	p.setColor(QPalette::Text, text);
	p.setColor(QPalette::Button, surf);
	p.setColor(QPalette::ButtonText, text);
	p.setColor(QPalette::Highlight, tonal);
	p.setColor(QPalette::HighlightedText, onTonal);
	p.setColor(QPalette::Link, accent);
	p.setColor(QPalette::LinkVisited, onTonal);
	p.setColor(QPalette::ToolTipBase, surf2);
	p.setColor(QPalette::ToolTipText, text);
	p.setColor(QPalette::PlaceholderText, dim);
	p.setColor(QPalette::Mid, outline);
	p.setColor(QPalette::Dark, outline2);
	p.setColor(QPalette::Light, surf2);
	p.setColor(QPalette::Disabled, QPalette::Text, dim2);
	p.setColor(QPalette::Disabled, QPalette::WindowText, dim2);
	p.setColor(QPalette::Disabled, QPalette::ButtonText, dim2);
	qApp->setPalette(p);
	m_paletteChanged = true;

	UiColors ui;
	ui.bg = bg;
	ui.surf = surf;
	ui.surf2 = surf2;
	ui.field = tokens["field"];
	ui.text = text;
	ui.dim = dim;
	ui.dim2 = dim2;
	ui.outline = outline;
	ui.outline2 = outline2;
	ui.accent = accent;
	ui.onAccent = onAccent;
	ui.tonal = tonal;
	ui.tonalHover = tokens["tonal_hover"];
	ui.onTonal = onTonal;
	ui.dark = dark;
	setUiColors(ui);
	css.replace("@gen@", gen);
	// image file names without extension in the template -> png
	css.replace(".svg)", ".png)");
	return true;
}


bool ThemeLoader::setTheme(const QString &name)
{
	QString defaultStyleSheet;

	#ifdef Q_OS_WIN
		if (m_settings->value("Interface/scaleFontSize", true).toBool()) {
			// Use a minimum font-size of 9pt for all elements on scaled screens
			double screenRatio = (qApp->primaryScreen()->logicalDotsPerInchX() * qApp->devicePixelRatio()) / 96.0;
			if (screenRatio > 1.0) {
				defaultStyleSheet = "* { font-size: 9pt; }";
			}
		}
	#endif

	const QString dir = QString(m_path).replace('\\', '/') + name + "/";
	const QString cssFile = dir + "style.css";

	QFile f(cssFile);
	if (!f.open(QFile::ReadOnly | QFile::Text)) {
		shapeMenus(false);
		qApp->setStyleSheet(defaultStyleSheet);
		guessUiColors();
		return false;
	}

	QString css = f.readAll();
	f.close();

	// 69: "69 Material" themes get their colours and images here; their urls are already absolute
	const bool material = buildMaterial(dir, css);
	shapeMenus(material);
	if (material) {
		defaultStyleSheet.clear(); // the theme sets its own font size
	} else {
		// Replace urls relative paths by absolute ones
		css.replace("url(", "url(" + dir);
		if (m_paletteChanged) { // back from a "69" theme
			qApp->setPalette(qApp->style()->standardPalette());
			m_paletteChanged = false;
		}
	}

	// Update watcher if necessary
	if (m_currentTheme != name) {
		m_currentTheme = name;

		if (!m_watcher.files().isEmpty()) {
			m_watcher.removePaths(m_watcher.files());
		}
		m_watcher.addPath(cssFile);
	}

	qApp->setStyleSheet(defaultStyleSheet + css);
	if (!material) {
		guessUiColors();
	}
	return true;
}

void ThemeLoader::themeFileChanged()
{
	setTheme(m_currentTheme);
}
