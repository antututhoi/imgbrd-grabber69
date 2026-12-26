#ifndef FOCUS_RING_H
#define FOCUS_RING_H

#include <QObject>
#include <QPointer>
#include <QWidget>


class QTimer;

// 69: frame around the button which has the focus, only while the keyboard is used
class FocusRing : public QObject
{
	Q_OBJECT

	public:
		static FocusRing *instance();
		void refresh();

	private:
		explicit FocusRing(QObject *parent);
		void place();

		class Frame : public QWidget
		{
			public:
				explicit Frame(QWidget *window);

			protected:
				void paintEvent(QPaintEvent *event) override;
		};

		QPointer<Frame> m_frame;
		QTimer *m_timer;
};

#endif // FOCUS_RING_H
