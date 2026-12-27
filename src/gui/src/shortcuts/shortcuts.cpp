#include "shortcuts/shortcuts.h"
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QSettings>
#include <QTabBar>
#include <QTextEdit>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>
#include "shortcuts/focus-ring.h"
#include "shortcuts/key-hints.h"
#include "ui/ui-colors.h"


static const char *GROUP = "Shortcuts69/";
static const char *PROPERTY = "action69";


bool ShortcutTrigger::isPlainButton() const
{
	return kind == Mouse && (binding == QLatin1String("Mouse:Right") || binding == QLatin1String("Mouse:Middle") || binding == QLatin1String("Mouse:Double"));
}


Shortcuts *Shortcuts::instance()
{
	static auto *shortcuts = new Shortcuts(qApp);
	return shortcuts;
}

Shortcuts::Shortcuts(QObject *parent)
	: QObject(parent)
{}

void Shortcuts::init(QSettings *settings)
{
	m_settings = settings;
	if (!m_actions.isEmpty()) {
		return;
	}

	const QString program = "program", tabs = "tabs", panels = "panels", wall = "wall", page = "page", viewer = "viewer", dialog = "dialog", original = "original";

	add(program, "letters", "keyboard", tr("Letters on every button: type one to press it"), { "F1" });
	add(program, "search", "search", tr("Go to the search field"), { "Ctrl+L", "/" }, false, "Main/Shortcuts/keyFocusSearch", "Ctrl+L");
	add(program, "pictures", "all", tr("Go to the pictures"), { "Esc" });
	add(program, "nextPart", "right", tr("Next part of the window"), { "F6" }, true);
	add(program, "previousPart", "left", tr("Previous part of the window"), { "Shift+F6" }, true);
	add(program, "menuBar", "log", tr("Menu at the top"), { "F10" });
	add(program, "options", "gear", tr("Options"), { "Ctrl+P" });
	add(program, "shortcuts", "keyboard", tr("List of shortcuts"), { "Shift+F1" });
	add(program, "openFolder", "folder", tr("Open the destination folder"), { "Ctrl+O" }, false, "Main/Shortcuts/keyBrowseSave", "Ctrl+O");
	add(program, "chooseFolder", "folderPlus", tr("Choose the destination folder"), { "Ctrl+Shift+O" });
	add(program, "lock", "lock", tr("Lock the window"), { "Ctrl+Shift+L" });
	add(program, "quit", "exit", tr("Quit"), { "Ctrl+Q" }, false, "Main/Shortcuts/keyQuit", "Ctrl+Q");

	add(tabs, "newTab", "tabPlus", tr("New tab"), { "Ctrl+T" }, false, "Main/Shortcuts/keyNewTab", "Ctrl+T");
	add(tabs, "closeTab", "close", tr("Close the tab"), { "Ctrl+W" }, false, "Main/Shortcuts/keyCloseTab", "Ctrl+W");
	add(tabs, "reopenTab", "undo", tr("Open the last closed tab again"), { "Ctrl+Shift+T" });
	add(tabs, "nextTab", "down", tr("Next tab"), { "Ctrl+PgUp", "Ctrl+Tab" }, true, "Main/Shortcuts/keyNextTab", "Ctrl+PgUp");
	add(tabs, "previousTab", "up", tr("Previous tab"), { "Ctrl+PgDown", "Ctrl+Shift+Tab" }, true, "Main/Shortcuts/keyPrevTab", "Ctrl+PgDown");
	add(tabs, "lockTab", "lock", tr("Lock or unlock the tab"), {});
	add(tabs, "addTabs", "stack", tr("Add many tabs..."), {});
	add(tabs, "poolTab", "all", tr("New pool tab"), {});
	add(tabs, "manageTabs", "tune", tr("Manage the tabs..."), {});
	add(tabs, "closeDuplicates", "copy", tr("Close duplicates"), {});
	add(tabs, "randomTab", "retry", tr("Go to a random tab"), {});

	add(panels, "pageSearch", "search", tr("Search page"), { "Alt+1" });
	add(panels, "pageFavorites", "star", tr("Favorites page"), { "Alt+2" });
	add(panels, "pageLiked", "heart", tr("Liked page"), { "Alt+3" });
	add(panels, "pageDownloads", "download", tr("Downloads page"), { "Alt+4" });
	add(panels, "pageMonitors", "bell", tr("Monitors page"), { "Alt+5" });
	add(panels, "pageLog", "log", tr("Log page"), { "Alt+6" });
	add(panels, "panelTabs", "panels", tr("Show or hide the tab list"), { "F2" });
	add(panels, "panelDetails", "info", tr("Show or hide the details"), { "F3" });
	add(panels, "panelDestination", "download", tr("Show or hide the destination"), { "F4" });
	add(panels, "panelFolders", "folder", tr("Folders: show them and go there, or hide them"), { "F8" });
	add(panels, "panelDownloads", "download", tr("Show or hide the downloads panel"), { "F7" });
	add(panels, "panelLog", "log", tr("Show or hide the log panel"), { "F9" });

	add(wall, "wall.left", "left", tr("Picture on the left"), { "Left" }, true);
	add(wall, "wall.right", "right", tr("Picture on the right"), { "Right" }, true);
	add(wall, "wall.up", "up", tr("Picture above"), { "Up" }, true);
	add(wall, "wall.down", "down", tr("Picture below"), { "Down" }, true);
	add(wall, "wall.pageUp", "top", tr("One screen up"), { "PgUp" }, true);
	add(wall, "wall.pageDown", "bottom", tr("One screen down"), { "PgDown" }, true);
	add(wall, "wall.first", "first", tr("First picture"), { "Home" });
	add(wall, "wall.last", "last", tr("Last picture"), { "End" });
	add(wall, "wall.open", "image", tr("Open the picture"), { "Return" });
	add(wall, "wall.window", "window", tr("Open the picture in a new window"), { "W", "Mouse:Middle" });
	add(wall, "wall.select", "selected", tr("Select or unselect the picture"), { "Space", "X" });
	add(wall, "wall.selectRange", "select", tr("Select everything from the last selected picture to this one"), { "Shift+Space", "Shift+X" });
	add(wall, "wall.download", "download", tr("Download the picture"), { "S" });
	add(wall, "wall.saveTo", "folder", tr("Download the picture to another folder..."), { "D" });
	add(wall, "wall.saveAs", "saveAs", tr("Save as..."), { "Ctrl+Shift+S" });
	add(wall, "wall.like", "heart", tr("Like"), { "L" });
	add(wall, "wall.queue", "queue", tr("Add to the Downloads page"), { "Q" });
	add(wall, "wall.browser", "browser", tr("Open in browser"), { "B" });
	add(wall, "wall.link", "link", tr("Copy the link"), { "C" });
	add(wall, "wall.tags", "tag", tr("Copy the tags"), { "T" });
	add(wall, "wall.copyPicture", "copy", tr("Copy the picture (when it is downloaded)"), { "Ctrl+C" });
	add(wall, "wall.copyFile", "file", tr("Copy the file (when it is downloaded)"), { "Ctrl+Shift+C" });
	add(wall, "wall.menu", "log", tr("Menu of the picture"), { "Mouse:Right", "M", "Menu", "Shift+F10" });
	add(wall, "wall.bigger", "plus", tr("Bigger pictures"), { "Ctrl++", "Ctrl+=", "Ctrl+Wheel:Up" }, true);
	add(wall, "wall.smaller", "minus", tr("Smaller pictures"), { "Ctrl+-", "Ctrl+Wheel:Down" }, true);

	add(wall, "wall.shape", "masonry", tr("Next shape for the pictures: own, square, tall, wide"), { "R" });

	add(page, "page.first", "first", tr("First page"), { "Ctrl+Home" }, false, "Main/Shortcuts/keyFirstPage", "Ctrl+Home");
	add(page, "page.previous", "left", tr("Previous page"), { "Ctrl+Left", "Mouse:Back" }, false, "Main/Shortcuts/keyPreviousPage", "Ctrl+Left");
	add(page, "page.next", "right", tr("Next page"), { "Ctrl+Right", "Mouse:Forward" }, false, "Main/Shortcuts/keyNextPage", "Ctrl+Right");
	add(page, "page.last", "last", tr("Last page"), { "Ctrl+End" }, false, "Main/Shortcuts/keyLastPage", "Ctrl+End");
	add(page, "page.reload", "retry", tr("Search again"), { "F5" });
	add(page, "page.back", "left", tr("Previous search"), { "Alt+Left" });
	add(page, "page.forward", "right", tr("Next search"), { "Alt+Right" });
	add(page, "page.selectAll", "selected", tr("Select every picture of the page"), { "Ctrl+A" });
	add(page, "page.clearSelection", "close", tr("Clear the selection"), { "Ctrl+Shift+A" });
	add(page, "page.showSelection", "all", tr("Show the selected pictures"), { "V" });
	add(page, "page.downloadSelected", "download", tr("Download the selected pictures"), { "Ctrl+S" });
	add(page, "page.queueSelected", "queue", tr("Add the selected pictures to the Downloads page"), { "Shift+Q" });
	add(page, "page.download", "download", tr("Add this page to the Downloads page"), {});
	add(page, "page.downloadAll", "stack", tr("Add every page to the Downloads page"), {});
	add(page, "page.filter", "filter", tr("Advanced search"), { "F" });
	add(page, "page.hide", "eyeOff", tr("Hide some pictures..."), { "H" });
	add(page, "page.sources", "browser", tr("Choose the sites"), { "G" });
	add(page, "page.more", "tune", tr("More options of the search"), { "O" });
	add(page, "page.monitor", "bell", tr("Monitor this search"), {});
	add(page, "favorites.back", "left", tr("Favorites: back to the list"), { "Esc" }, false, "Main/Shortcuts/keyFavoritesBack", "Esc");

	add(viewer, "viewer.next", "right", tr("Next picture"), { "Right", "PgDown", "Wheel:Down" }, true);
	add(viewer, "viewer.previous", "left", tr("Previous picture"), { "Left", "PgUp", "Wheel:Up" }, true);
	add(viewer, "viewer.first", "first", tr("First picture"), { "Home" });
	add(viewer, "viewer.last", "last", tr("Last picture"), { "End" });
	add(viewer, "viewer.close", "close", tr("Close"), { "Esc", "Mouse:Middle", "Mouse:Back" });
	add(viewer, "viewer.select", "selected", tr("Select or unselect the picture"), { "X" });
	add(viewer, "viewer.download", "download", tr("Download the picture"), { "S" });
	add(viewer, "viewer.saveTo", "folder", tr("Download the picture to another folder..."), { "D" });
	add(viewer, "viewer.saveAs", "saveAs", tr("Save as..."), { "Ctrl+Shift+S" });
	add(viewer, "viewer.like", "heart", tr("Like"), { "L" });
	add(viewer, "viewer.queue", "queue", tr("Add to the Downloads page"), { "Q" });
	add(viewer, "viewer.browser", "browser", tr("Open in browser"), { "B" });
	add(viewer, "viewer.link", "link", tr("Copy the link"), { "C" });
	add(viewer, "viewer.tags", "tag", tr("Copy the tags"), { "T" });
	add(viewer, "viewer.copyPicture", "copy", tr("Copy the picture (when it is downloaded)"), { "Ctrl+C" });
	add(viewer, "viewer.copyFile", "file", tr("Copy the file (when it is downloaded)"), { "Ctrl+Shift+C" });
	add(viewer, "viewer.menu", "log", tr("Menu of the picture"), { "Mouse:Right", "M", "Menu", "Shift+F10" });
	add(viewer, "viewer.window", "window", tr("Open the picture in a new window"), { "W" });
	add(viewer, "viewer.full", "full", tr("Full screen"), { "F", "F11" });
	add(viewer, "viewer.slideshow", "slides", tr("Slideshow"), { "Space" });
	add(viewer, "viewer.play", "play", tr("Play or pause the video"), { "P" });
	add(viewer, "viewer.notes", "note", tr("Translation notes"), { "N" });
	add(viewer, "viewer.details", "panels", tr("Details and tags"), { "I" });
	add(viewer, "viewer.zoomIn", "plus", tr("Zoom in"), { "+", "=", "Ctrl+Wheel:Up" }, true);
	add(viewer, "viewer.zoomOut", "minus", tr("Zoom out"), { "-", "Ctrl+Wheel:Down" }, true);
	add(viewer, "viewer.zoomToggle", "search", tr("Zoom to the real size and back"), { "Z", "Mouse:Double" });
	add(viewer, "viewer.fit", "image", tr("Whole picture"), { "0" });
	add(viewer, "viewer.actual", "full", tr("Real size"), { "1" });
	add(viewer, "viewer.moveLeft", "left", tr("Move the enlarged picture to the left"), { "Shift+Left" }, true);
	add(viewer, "viewer.moveRight", "right", tr("Move the enlarged picture to the right"), { "Shift+Right" }, true);
	add(viewer, "viewer.moveUp", "up", tr("Move the enlarged picture up"), { "Up" }, true);
	add(viewer, "viewer.moveDown", "down", tr("Move the enlarged picture down"), { "Down" }, true);

	add(dialog, "dialog.accept", "check", tr("OK"), { "Ctrl+Y" }, false, "keyAcceptDialog", "Ctrl+Y");
	add(dialog, "dialog.decline", "close", tr("Cancel"), { "Ctrl+N" }, false, "keyDeclineDialog", "Ctrl+N");

	add(original, "original.quit", "close", tr("Close"), { "Esc" }, false, "Viewer/Shortcuts/keyQuit", "Esc");
	add(original, "original.previous", "left", tr("Previous picture"), { "Left" }, true, "Viewer/Shortcuts/keyPrev", "Left");
	add(original, "original.next", "right", tr("Next picture"), { "Right" }, true, "Viewer/Shortcuts/keyNext", "Right");
	add(original, "original.details", "info", tr("Details"), { "D" }, false, "Viewer/Shortcuts/keyDetails", "D");
	add(original, "original.saveAs", "saveAs", tr("Save as..."), { "Ctrl+Shift+S" }, false, "Viewer/Shortcuts/keySaveAs", "Ctrl+Shift+S");
	add(original, "original.save", "download", tr("Save"), { "Ctrl+S" }, false, "Viewer/Shortcuts/keySave", "Ctrl+S");
	add(original, "original.saveQuit", "download", tr("Save and close"), { "Ctrl+W" }, false, "Viewer/Shortcuts/keySaveNQuit", "Ctrl+W");
	add(original, "original.open", "folder", tr("Open the folder"), { "Ctrl+O" }, false, "Viewer/Shortcuts/keyOpen", "Ctrl+O");
	add(original, "original.saveFav", "star", tr("Save in the favorites folder"), { "Ctrl+Alt+S" }, false, "Viewer/Shortcuts/keySaveFav", "Ctrl+Alt+S");
	add(original, "original.saveQuitFav", "star", tr("Save in the favorites folder and close"), { "Ctrl+Alt+W" }, false, "Viewer/Shortcuts/keySaveNQuitFav", "Ctrl+Alt+W");
	add(original, "original.openFav", "star", tr("Open the favorites folder"), { "Ctrl+Alt+O" }, false, "Viewer/Shortcuts/keyOpenFav", "Ctrl+Alt+O");
	add(original, "original.slideshow", "slides", tr("Slideshow (in full screen)"), { "Space" }, false, "Viewer/Shortcuts/keyToggleSlideshow", "Space");
	add(original, "original.full", "full", tr("Full screen"), { "F11" }, false, "Viewer/Shortcuts/keyToggleFullscreen", "F11");
	add(original, "original.copy", "copy", tr("Copy the picture"), { "Ctrl+C", "Ctrl+Shift+C" }, false, "Viewer/Shortcuts/keyDataToClipboard", "Ctrl+C");
	add(original, "original.browser", "browser", tr("Open in browser"), {}, false, "Viewer/Shortcuts/keyOpenInBrowser", QString());

	updateDefaults();
	takeOldSettings();
	FocusRing::instance();
	qApp->installEventFilter(this);
}

// The wheel and the middle click of the viewer have their own options ("Image window")
void Shortcuts::updateDefaults()
{
	const bool wheelZoom = !m_settings->value("imageNavigateScroll", true).toBool();
	const bool middleClose = m_settings->value("imageCloseMiddleClick", true).toBool();
	const QString zoom = wheelZoom ? "" : "Ctrl+", step = wheelZoom ? "Ctrl+" : "";
	auto set = [this](const QString &id, const QString &last) {
		QStringList &defaults = m_actions[m_index.value(id)].defaults;
		defaults.last() = last;
	};
	set("viewer.next", step + "Wheel:Down");
	set("viewer.previous", step + "Wheel:Up");
	set("viewer.zoomIn", zoom + "Wheel:Up");
	set("viewer.zoomOut", zoom + "Wheel:Down");
	m_actions[m_index.value("viewer.close")].defaults = middleClose ? QStringList { "Esc", "Mouse:Back", "Mouse:Middle" } : QStringList { "Esc", "Mouse:Back" };
	emit changed();
}

void Shortcuts::add(const QString &group, const QString &id, const QString &icon, const QString &text, const QStringList &defaults, bool repeat, const QString &oldKey, const QString &oldDefault)
{
	static const QHash<QString, QString> areas { { "program", "global" }, { "tabs", "global" }, { "panels", "global" }, { "page", "wall" } };
	Action action;
	action.id = id;
	action.group = group;
	action.area = id == QLatin1String("favorites.back") ? QStringLiteral("favorites") : areas.value(group, group);
	action.icon = icon;
	action.text = text;
	action.defaults = defaults;
	action.repeat = repeat;
	action.oldKey = oldKey;
	action.oldDefault = oldDefault;
	m_index.insert(id, m_actions.count());
	m_actions.append(action);
}

// Keys which were changed in the options of the original Grabber stay the same
void Shortcuts::takeOldSettings()
{
	const QString done = QString(GROUP) + "taken";
	if (m_settings->value(done, false).toBool()) {
		return;
	}
	m_settings->setValue(done, true);
	for (const Action &action : qAsConst(m_actions)) {
		if (action.oldKey.isEmpty() || !m_settings->contains(action.oldKey)) {
			continue;
		}
		const QString old = QKeySequence(m_settings->value(action.oldKey).toString()).toString(QKeySequence::PortableText);
		if (old == QKeySequence(action.oldDefault).toString(QKeySequence::PortableText) || action.defaults.contains(old)) {
			continue;
		}
		QStringList bindings = action.defaults;
		bindings.removeAll(action.oldDefault);
		if (!old.isEmpty()) {
			bindings.prepend(old);
		}
		setBindings(action.id, bindings);
	}
}


const QList<Shortcuts::Action> &Shortcuts::actions() const
{ return m_actions; }

const Shortcuts::Action *Shortcuts::action(const QString &id) const
{
	const int index = m_index.value(id, -1);
	return index >= 0 ? &m_actions[index] : nullptr;
}

QString Shortcuts::groupName(const QString &group)
{
	static const QHash<QString, const char*> names {
		{ "program", QT_TR_NOOP("Program") },
		{ "tabs", QT_TR_NOOP("Tabs") },
		{ "panels", QT_TR_NOOP("Pages and panels") },
		{ "wall", QT_TR_NOOP("Pictures on the wall") },
		{ "page", QT_TR_NOOP("Search and selection") },
		{ "viewer", QT_TR_NOOP("Viewer and new windows") },
		{ "dialog", QT_TR_NOOP("Small windows") },
		{ "original", QT_TR_NOOP("Original Grabber window") },
	};
	return tr(names.value(group, ""));
}

QStringList Shortcuts::bindings(const QString &id) const
{
	const QString key = GROUP + id;
	if (m_settings != nullptr && m_settings->contains(key)) {
		QStringList stored = m_settings->value(key).toStringList();
		stored.removeAll(QString());
		return stored;
	}
	return defaultBindings(id);
}

QStringList Shortcuts::defaultBindings(const QString &id) const
{
	const Action *known = action(id);
	return known != nullptr ? known->defaults : QStringList();
}

void Shortcuts::setBindings(const QString &id, const QStringList &bindings)
{
	if (bindings == defaultBindings(id)) {
		m_settings->remove(GROUP + id);
	} else {
		m_settings->setValue(GROUP + id, bindings.isEmpty() ? QStringList { QString() } : bindings);
	}
	emit changed();
}

// The areas are in order: what is in the viewer comes before what is everywhere
QString Shortcuts::find(const QString &binding, const QStringList &areas) const
{
	if (binding.isEmpty()) {
		return {};
	}
	for (const QString &area : areas) {
		for (const Action &action : m_actions) {
			if (action.area == area && bindings(action.id).contains(binding)) {
				return action.id;
			}
		}
	}
	return {};
}


QString Shortcuts::label(const QString &binding)
{
	const int mouse = qMax(binding.lastIndexOf("Mouse:"), binding.lastIndexOf("Wheel:"));
	if (mouse < 0) {
		return QKeySequence(binding).toString(QKeySequence::NativeText).replace(QLatin1String("Return"), tr("Enter"));
	}
	static const QHash<QString, const char*> names {
		{ "Mouse:Left", QT_TR_NOOP("left click") },
		{ "Mouse:Right", QT_TR_NOOP("right click") },
		{ "Mouse:Middle", QT_TR_NOOP("middle click") },
		{ "Mouse:Back", QT_TR_NOOP("mouse Back") },
		{ "Mouse:Forward", QT_TR_NOOP("mouse Forward") },
		{ "Mouse:Double", QT_TR_NOOP("double click") },
		{ "Wheel:Up", QT_TR_NOOP("wheel up") },
		{ "Wheel:Down", QT_TR_NOOP("wheel down") },
		{ "Wheel:Left", QT_TR_NOOP("wheel to the left") },
		{ "Wheel:Right", QT_TR_NOOP("wheel to the right") },
	};
	const QString name = binding.mid(mouse);
	QString text = names.contains(name) ? tr(names.value(name)) : tr("mouse button %1").arg(name.section(':', 1));
	if (mouse == 0) {
		return text.left(1).toUpper() + text.mid(1);
	}
	return binding.left(mouse) + text;
}

QString Shortcuts::labels(const QString &id) const
{
	QStringList texts;
	for (const QString &binding : bindings(id)) {
		texts.append(label(binding));
	}
	return texts.join(QStringLiteral(", "));
}

QString Shortcuts::withKeys(const QString &text, const QString &id) const
{
	const QString keys = labels(id);
	return keys.isEmpty() ? text : QStringLiteral("%1 (%2)").arg(text, keys);
}

QString Shortcuts::menuText(const QString &text, const QString &id) const
{
	for (const QString &binding : bindings(id)) {
		if (!binding.contains(QLatin1String("Mouse:")) && !binding.contains(QLatin1String("Wheel:"))) {
			return text + '\t' + label(binding);
		}
	}
	return text;
}

QKeySequence Shortcuts::keySequence(const QString &id) const
{
	for (const QString &binding : bindings(id)) {
		if (!binding.contains(QLatin1String("Mouse:")) && !binding.contains(QLatin1String("Wheel:"))) {
			return { binding };
		}
	}
	return {};
}


static QString modifierText(Qt::KeyboardModifiers modifiers)
{
	QString text;
	// Same order as QKeySequence
	if (modifiers.testFlag(Qt::MetaModifier)) { text += QLatin1String("Meta+"); }
	if (modifiers.testFlag(Qt::ControlModifier)) { text += QLatin1String("Ctrl+"); }
	if (modifiers.testFlag(Qt::AltModifier)) { text += QLatin1String("Alt+"); }
	if (modifiers.testFlag(Qt::ShiftModifier)) { text += QLatin1String("Shift+"); }
	return text;
}

QString Shortcuts::fromKey(const QKeyEvent *event, bool withoutShift)
{
	int key = event->key();
	switch (key)
	{
		case 0:
		case Qt::Key_unknown:
		case Qt::Key_Control:
		case Qt::Key_Shift:
		case Qt::Key_Alt:
		case Qt::Key_AltGr:
		case Qt::Key_Meta:
		case Qt::Key_CapsLock:
		case Qt::Key_NumLock:
		case Qt::Key_ScrollLock:
			return {};
		case Qt::Key_Enter: key = Qt::Key_Return; break;
		case Qt::Key_Backtab: key = Qt::Key_Tab; break;
		default: break;
	}
	// With a keyboard in another alphabet, use the letter which is at this place on an English one
	const quint32 native = event->nativeVirtualKey();
	if (key > 0xff && key < 0x01000000 && native >= 'A' && native <= 'Z') {
		key = static_cast<int>(native);
	}
	Qt::KeyboardModifiers modifiers = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
	if (withoutShift) {
		// "/" or "+" need Shift on some keyboards
		const bool sign = key > 0x20 && key < 0xff && !QChar(key).isLetterOrNumber();
		if (!modifiers.testFlag(Qt::ShiftModifier) || !sign) {
			return {};
		}
		modifiers &= ~Qt::KeyboardModifiers(Qt::ShiftModifier);
	}
	return QKeySequence(QKeyCombination(modifiers, static_cast<Qt::Key>(key))).toString(QKeySequence::PortableText);
}

QString Shortcuts::fromMouse(const QMouseEvent *event)
{
	const bool twice = event->type() == QEvent::MouseButtonDblClick;
	const QString modifiers = modifierText(event->modifiers());
	QString name;
	switch (event->button())
	{
		case Qt::LeftButton:
			if (modifiers.isEmpty() && !twice) {
				return {}; // always a normal click
			}
			name = twice && modifiers.isEmpty() ? "Double" : "Left";
			break;
		case Qt::RightButton: name = "Right"; break;
		case Qt::MiddleButton: name = "Middle"; break;
		case Qt::BackButton: name = "Back"; break;
		case Qt::ForwardButton: name = "Forward"; break;
		default: {
			int number = 3;
			for (int button = Qt::ExtraButton1; button != 0 && button < event->button(); button <<= 1) {
				++number;
			}
			name = QString::number(number + 1);
		}
	}
	return modifiers + "Mouse:" + name;
}

QString Shortcuts::fromWheel(const QWheelEvent *event)
{
	QPoint angle = event->angleDelta();
	// Alt turns the wheel to the side on some computers
	if (event->modifiers().testFlag(Qt::AltModifier) && angle.y() == 0) {
		angle = QPoint(0, angle.x());
	}
	if (angle.isNull()) {
		return {};
	}
	const bool vertical = qAbs(angle.y()) >= qAbs(angle.x());
	const QString name = vertical ? (angle.y() > 0 ? "Up" : "Down") : (angle.x() > 0 ? "Left" : "Right");
	return modifierText(event->modifiers()) + "Wheel:" + name;
}


void Shortcuts::attach(QWidget *window, const QString &id, const std::function<void()> &run)
{
	if (!m_attached.contains(window)) {
		connect(window, &QObject::destroyed, this, [this, window]() { m_attached.remove(window); });
	}
	m_attached[window].insert(id, run);
}

void Shortcuts::bind(QWidget *button, const QString &id)
{ button->setProperty(PROPERTY, id); }

void Shortcuts::setCapturing(bool capturing)
{ m_capturing = capturing; }

bool Shortcuts::lastInputWasKeyboard() const
{ return m_keyboard; }


static bool isTextField(const QWidget *widget)
{
	const auto *text = qobject_cast<const QTextEdit*>(widget);
	const auto *plain = qobject_cast<const QPlainTextEdit*>(widget);
	const auto *combo = qobject_cast<const QComboBox*>(widget);
	return (text != nullptr && !text->isReadOnly()) || (plain != nullptr && !plain->isReadOnly())
		|| qobject_cast<const QLineEdit*>(widget) != nullptr || qobject_cast<const QAbstractSpinBox*>(widget) != nullptr
		|| qobject_cast<const QKeySequenceEdit*>(widget) != nullptr || (combo != nullptr && combo->isEditable())
		|| (widget != nullptr && (widget->inherits("QsciScintillaBase") || widget->inherits("QWebEngineView")));
}

// Typing in a field or moving in a list stays normal
bool Shortcuts::belongsTo(QWidget *widget, const QKeyEvent *event) const
{
	if (widget == nullptr) {
		return false;
	}
	const int key = event->key();
	const bool function = key >= Qt::Key_F1 && key <= Qt::Key_F35;
	const Qt::KeyboardModifiers modifiers = event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);

	if (isTextField(widget)) {
		if (function) {
			return false;
		}
		// AltGr writes signs, and is the same as Ctrl + Alt
		if (modifiers.testFlag(Qt::ControlModifier) && modifiers.testFlag(Qt::AltModifier)) {
			return !event->text().isEmpty() && event->text().at(0).isPrint();
		}
		if (modifiers == Qt::NoModifier) {
			return true;
		}
		if (modifiers == Qt::ControlModifier) {
			static const QList<int> editing { Qt::Key_A, Qt::Key_C, Qt::Key_V, Qt::Key_X, Qt::Key_Y, Qt::Key_Z, Qt::Key_Left, Qt::Key_Right, Qt::Key_Up, Qt::Key_Down, Qt::Key_Home, Qt::Key_End, Qt::Key_Backspace, Qt::Key_Delete, Qt::Key_Insert, Qt::Key_Space, Qt::Key_Return, Qt::Key_Enter };
			return editing.contains(key);
		}
		return false;
	}
	if (function || key == Qt::Key_Escape || modifiers != Qt::NoModifier) {
		return false;
	}
	if (qobject_cast<QAbstractButton*>(widget) != nullptr) {
		static const QList<int> keys { Qt::Key_Space, Qt::Key_Return, Qt::Key_Enter, Qt::Key_Select, Qt::Key_Left, Qt::Key_Right, Qt::Key_Up, Qt::Key_Down };
		return keys.contains(key);
	}
	return qobject_cast<QAbstractItemView*>(widget) != nullptr || qobject_cast<QAbstractSlider*>(widget) != nullptr
		|| qobject_cast<QComboBox*>(widget) != nullptr || qobject_cast<QTabBar*>(widget) != nullptr;
}


// Finds the action and starts it. "test" only tells if there is one.
bool Shortcuts::start(QWidget *window, const ShortcutTrigger &trigger, bool test, bool queued, bool repeated)
{
	auto *host = dynamic_cast<ShortcutHost*>(window);
	QString id;
	std::function<void()> run;
	if (host != nullptr) {
		id = find(trigger.binding, host->shortcutAreas(trigger));
		if (!id.isEmpty() && !host->canRunShortcut(id, trigger)) {
			return false;
		}
		// The window can be closed before the end of the mouse click
		const QPointer<QWidget> guard = window;
		run = [guard, host, id, trigger]() {
			if (guard != nullptr) {
				host->runShortcut(id, trigger);
			}
		};
	} else if (m_attached.contains(window)) {
		const auto &attached = m_attached[window];
		for (auto it = attached.constBegin(); it != attached.constEnd() && id.isEmpty(); ++it) {
			if (bindings(it.key()).contains(trigger.binding)) {
				id = it.key();
				run = it.value();
			}
		}
	}
	if (id.isEmpty()) {
		return false;
	}
	if (test || (repeated && !action(id)->repeat)) {
		return true;
	}
	if (queued) {
		QTimer::singleShot(0, window, run);
	} else {
		run();
	}
	return true;
}

bool Shortcuts::keyEvent(QWidget *widget, QKeyEvent *event, bool test)
{
	QWidget *window = widget->window();
	QWidget *popup = QApplication::activePopupWidget();
	if (popup != nullptr && (popup != window || qobject_cast<QMenu*>(popup) != nullptr)) {
		return false;
	}

	QStringList names { fromKey(event), fromKey(event, true) };
	names.removeAll(QString());
	if (names.isEmpty()) {
		return false;
	}

	QWidget *focus = QApplication::focusWidget();
	if (focus == nullptr || focus->window() != window) {
		focus = widget;
	}
	if (belongsTo(focus, event)) {
		// Esc leaves a text field when the field itself has nothing to do with it
		const bool leave = event->key() == Qt::Key_Escape && !test && widget != focus && widget->isAncestorOf(focus);
		if (!leave) {
			// A focused button is pressed with Enter too, not only with Space
			auto *button = qobject_cast<QAbstractButton*>(focus);
			if (!test && button != nullptr && widget == button && !event->isAutoRepeat() && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
				button->click();
				return true;
			}
			return false;
		}
	}

	for (const QString &name : qAsConst(names)) {
		// In every window
		if (bindings("letters").contains(name)) {
			if (!test && !event->isAutoRepeat()) {
				KeyHints::toggle(window);
			}
			return true;
		}
		ShortcutTrigger trigger;
		trigger.binding = name;
		trigger.widget = focus;
		trigger.pos = QCursor::pos();
		if (start(window, trigger, test, false, event->isAutoRepeat())) {
			return true;
		}
	}
	return false;
}

bool Shortcuts::pressEvent(QWidget *widget, QMouseEvent *event)
{
	m_swallow.setFlag(event->button(), false);
	m_noMenu = false;
	QWidget *window = widget->window();
	if (window->windowType() == Qt::Popup || (QApplication::activePopupWidget() != nullptr && QApplication::activePopupWidget() != window)) {
		return false;
	}

	ShortcutTrigger trigger;
	trigger.kind = ShortcutTrigger::Mouse;
	trigger.binding = fromMouse(event);
	trigger.widget = widget;
	trigger.pos = event->globalPosition().toPoint();
	if (trigger.binding.isEmpty()) {
		return false;
	}

	auto *host = dynamic_cast<ShortcutHost*>(window);
	const QStringList areas = host != nullptr ? host->shortcutAreas(trigger) : QStringList();
	const bool right = event->button() == Qt::RightButton;
	if (right && (areas.contains("wall") || areas.contains("viewer"))) {
		const QString id = find(trigger.binding, areas);
		if (id.endsWith(QLatin1String(".menu"))) {
			return false; // the system opens it at the right moment
		}
		m_noMenu = true;
	}
	if (!start(window, trigger, false, true)) {
		return false;
	}
	m_noMenu = m_noMenu || right;
	m_swallow.setFlag(event->button());
	return true;
}

bool Shortcuts::wheelEvent(QWidget *widget, QWheelEvent *event)
{
	if (QApplication::activePopupWidget() != nullptr) {
		return false;
	}
	ShortcutTrigger trigger;
	trigger.kind = ShortcutTrigger::Wheel;
	trigger.binding = fromWheel(event);
	trigger.widget = widget;
	trigger.pos = event->globalPosition().toPoint();
	trigger.angle = qAbs(event->angleDelta().y()) >= qAbs(event->angleDelta().x()) ? event->angleDelta().y() : event->angleDelta().x();
	if (trigger.binding.isEmpty() || !start(widget->window(), trigger, true, false)) {
		return false;
	}

	// Zoom follows each small move, everything else waits for a full step
	auto *host = dynamic_cast<ShortcutHost*>(widget->window());
	const QString id = host != nullptr ? find(trigger.binding, host->shortcutAreas(trigger)) : QString();
	if (id == QLatin1String("viewer.zoomIn") || id == QLatin1String("viewer.zoomOut")) {
		return start(widget->window(), trigger, false, false);
	}
	if (m_wheelLast != trigger.binding) {
		m_wheelLast = trigger.binding;
		m_wheelSum = 0;
	}
	m_wheelSum += qAbs(trigger.angle);
	if (m_wheelSum >= 120) {
		m_wheelSum = 0;
		start(widget->window(), trigger, false, false);
	}
	return true;
}

bool Shortcuts::eventFilter(QObject *object, QEvent *event)
{
	if (!object->isWidgetType() || m_capturing) {
		return false;
	}
	auto *widget = static_cast<QWidget*>(object);

	switch (event->type())
	{
		case QEvent::Polish: {
			// Buttons only take the focus from the keyboard: a click never leaves a frame behind
			auto *button = qobject_cast<QAbstractButton*>(widget);
			if (button != nullptr && button->focusPolicy() != Qt::NoFocus) {
				button->setFocusPolicy(Qt::TabFocus);
			}
			break;
		}

		case QEvent::ShortcutOverride:
		case QEvent::KeyPress: {
			auto *key = static_cast<QKeyEvent*>(event);
			const bool test = event->type() == QEvent::ShortcutOverride;
			if (KeyHints::active() != nullptr) {
				if (!test && fromKey(key).isEmpty()) {
					return false; // only Shift, Ctrl...
				}
				if (!test) {
					KeyHints::active()->key(key);
				}
				event->accept();
				return true;
			}
			if (!test && !fromKey(key).isEmpty()) {
				m_keyboard = true;
				FocusRing::instance()->refresh();
			}
			if (keyEvent(widget, key, test)) {
				event->accept();
				return true;
			}
			break;
		}

		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonDblClick: {
			m_keyboard = false;
			FocusRing::instance()->refresh();
			KeyHints::closeActive();
			if (pressEvent(widget, static_cast<QMouseEvent*>(event))) {
				event->accept();
				return true;
			}
			break;
		}

		case QEvent::MouseButtonRelease: {
			const Qt::MouseButton button = static_cast<QMouseEvent*>(event)->button();
			if (m_swallow.testFlag(button)) {
				m_swallow.setFlag(button, false);
				event->accept();
				return true;
			}
			break;
		}

		case QEvent::Wheel:
			KeyHints::closeActive();
			if (wheelEvent(widget, static_cast<QWheelEvent*>(event))) {
				event->accept();
				return true;
			}
			break;

		case QEvent::ContextMenu: {
			auto *menuEvent = static_cast<QContextMenuEvent*>(event);
			if (menuEvent->reason() == QContextMenuEvent::Mouse && m_noMenu) {
				event->accept();
				return true;
			}
			if (menuEvent->reason() == QContextMenuEvent::Keyboard) {
				// The Menu key was already used as a shortcut
				auto *host = dynamic_cast<ShortcutHost*>(widget->window());
				ShortcutTrigger trigger;
				trigger.binding = "Menu";
				trigger.widget = widget;
				if (host != nullptr && !isTextField(widget) && !find(trigger.binding, host->shortcutAreas(trigger)).isEmpty()) {
					event->accept();
					return true;
				}
			}
			const QString id = widget->property(PROPERTY).toString();
			if (!id.isEmpty() && action(id) != nullptr) {
				auto *menu = new QMenu(widget);
				menu->setAttribute(Qt::WA_DeleteOnClose);
				menu->addAction(menuIcon69("keyboard"), tr("Change the shortcut..."), this, [this, id]() { emit changeRequested(id); });
				menu->addAction(menuIcon69("log"), tr("All shortcuts..."), this, &Shortcuts::listRequested);
				menu->popup(menuEvent->globalPos());
				event->accept();
				return true;
			}
			break;
		}

		case QEvent::ToolTip: {
			const Action *known = action(widget->property(PROPERTY).toString());
			if (known != nullptr) {
				const QString text = widget->toolTip().isEmpty() ? known->text : widget->toolTip();
				QToolTip::showText(static_cast<QHelpEvent*>(event)->globalPos(), withKeys(text, known->id), widget);
				return true;
			}
			break;
		}

		default:
			break;
	}
	return false;
}
