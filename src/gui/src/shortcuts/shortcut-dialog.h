#ifndef SHORTCUT_DIALOG_H
#define SHORTCUT_DIALOG_H

#include <QDialog>
#include <QString>
#include <QStringList>
#include <functional>


class QFrame;
class QLabel;
class QPushButton;

// 69: asks for a key, a mouse button or a turn of the wheel
class ShortcutDialog : public QDialog
{
	Q_OBJECT

	public:
		typedef std::function<QStringList(const QString &id)> Bindings;

		// "old" is the shortcut to replace, or nothing for one more
		ShortcutDialog(const QString &id, const QString &old, Bindings bindings, QWidget *parent);
		~ShortcutDialog() override;
		QString binding() const; // empty: it was removed
		QStringList conflicts() const; // other actions which have to give it up

		// The other actions of the same place with this shortcut
		static QStringList conflicts(const QString &id, const QString &binding, const Bindings &bindings);
		static void change(const QString &id, QWidget *parent); // asks and saves directly

	protected:
		bool eventFilter(QObject *object, QEvent *event) override;

	private:
		void take(const QString &binding);

		QString m_id, m_binding;
		Bindings m_bindings;
		QFrame *m_area;
		QLabel *m_keys, *m_info;
		QPushButton *m_ok;
		bool m_taken = false;
};

#endif // SHORTCUT_DIALOG_H
