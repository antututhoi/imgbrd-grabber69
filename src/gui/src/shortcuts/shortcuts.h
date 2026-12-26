#ifndef SHORTCUTS_H
#define SHORTCUTS_H

#include <QHash>
#include <QKeySequence>
#include <QObject>
#include <QPoint>
#include <QString>
#include <QStringList>
#include <functional>


class QKeyEvent;
class QMouseEvent;
class QSettings;
class QWheelEvent;
class QWidget;

// 69: what the user did to start an action
struct ShortcutTrigger
{
	enum Kind { Key, Mouse, Wheel };

	Kind kind = Key;
	QString binding; // "Ctrl+S", "Mouse:Middle", "Ctrl+Wheel:Up"
	QWidget *widget = nullptr; // with the focus, or under the mouse
	QPoint pos; // of the mouse, on the screen
	int angle = 0; // of the wheel

	bool isPlainButton() const; // right, middle or double click without Ctrl, Shift or Alt
};

// 69: a window with actions. The areas say where the user is ("viewer", "wall"...), the first one is the most important
class ShortcutHost
{
	public:
		virtual ~ShortcutHost() = default;
		virtual QStringList shortcutAreas(const ShortcutTrigger &trigger) = 0;
		virtual bool canRunShortcut(const QString &id, const ShortcutTrigger &trigger) = 0;
		virtual void runShortcut(const QString &id, const ShortcutTrigger &trigger) = 0;
};

// 69: every action of the program with its keys, mouse buttons and wheel.
// One filter for the whole program, so each of them can be changed and nothing is fixed in the windows.
class Shortcuts : public QObject
{
	Q_OBJECT

	public:
		struct Action
		{
			QString id, area, group, icon, text;
			QStringList defaults;
			bool repeat = false; // again and again when the key stays down
			QString oldKey, oldDefault; // setting of the original Grabber
		};

		static Shortcuts *instance();
		void init(QSettings *settings);

		void updateDefaults(); // after a change of the options

		const QList<Action> &actions() const;
		const Action *action(const QString &id) const;
		static QString groupName(const QString &group);

		QStringList bindings(const QString &id) const;
		QStringList defaultBindings(const QString &id) const;
		void setBindings(const QString &id, const QStringList &bindings);
		QString find(const QString &binding, const QStringList &areas) const;

		static QString label(const QString &binding); // for people: "Ctrl + middle click"
		QString labels(const QString &id) const; // all of them: "S, Ctrl + S"
		QString withKeys(const QString &text, const QString &id) const; // "Download (S)"
		QString menuText(const QString &text, const QString &id) const; // the key is on the right side in a menu
		QKeySequence keySequence(const QString &id) const; // to show it in the menus at the top

		static QString fromKey(const QKeyEvent *event, bool withoutShift = false);
		static QString fromMouse(const QMouseEvent *event);
		static QString fromWheel(const QWheelEvent *event);

		// For simple windows: a function for each action
		void attach(QWidget *window, const QString &id, const std::function<void()> &run);

		// The tooltip of the button shows the shortcut, and a right click can change it
		static void bind(QWidget *button, const QString &id);

		void setCapturing(bool capturing); // everything goes to the window which asks for a new shortcut
		bool lastInputWasKeyboard() const;

	signals:
		void changed();
		void changeRequested(const QString &id); // from the right click on a button
		void listRequested();

	protected:
		bool eventFilter(QObject *object, QEvent *event) override;

	private:
		explicit Shortcuts(QObject *parent);
		void add(const QString &group, const QString &id, const QString &icon, const QString &text, const QStringList &defaults, bool repeat = false, const QString &oldKey = QString(), const QString &oldDefault = QString());
		void takeOldSettings();
		bool belongsTo(QWidget *widget, const QKeyEvent *event) const;
		bool keyEvent(QWidget *widget, QKeyEvent *event, bool test);
		bool pressEvent(QWidget *widget, QMouseEvent *event);
		bool wheelEvent(QWidget *widget, QWheelEvent *event);
		bool start(QWidget *window, const ShortcutTrigger &trigger, bool test, bool queued, bool repeated = false);

		QSettings *m_settings = nullptr;
		QList<Action> m_actions;
		QHash<QString, int> m_index;
		QHash<QWidget*, QHash<QString, std::function<void()>>> m_attached;
		bool m_capturing = false;
		bool m_keyboard = false;
		Qt::MouseButtons m_swallow; // the release of a button which was used
		bool m_noMenu = false;
		int m_wheelSum = 0;
		QString m_wheelLast;
};

#endif // SHORTCUTS_H
