#ifndef KEY_HINTS_H
#define KEY_HINTS_H

#include <QList>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QWidget>
#include <functional>


class QKeyEvent;

// 69: small letters on everything that can be clicked in a window, to use it without a mouse
class KeyHints : public QWidget
{
	Q_OBJECT

	public:
		static KeyHints *active();
		static void toggle(QWidget *window);
		static void closeActive();
		void key(QKeyEvent *event);

		// Clicks like the mouse does
		static void clickAt(QWidget *widget, const QPoint &pos, bool right);

	protected:
		void paintEvent(QPaintEvent *event) override;

	private:
		struct Target
		{
			QRect rect;
			QString code;
			std::function<void(bool right)> run;
		};

		explicit KeyHints(QWidget *window);
		void collect(QWidget *window);
		void giveCodes();

		QList<Target> m_targets;
		QString m_typed;
		static QPointer<KeyHints> s_active;
};

#endif // KEY_HINTS_H
