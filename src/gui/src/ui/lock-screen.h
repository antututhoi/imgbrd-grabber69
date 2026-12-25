#ifndef LOCK_SCREEN_H
#define LOCK_SCREEN_H

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QWidget>


class QLabel;
class QLineEdit;
class QSettings;
class QTimer;

// Hides a window behind a blurred picture of itself
class BlurCover : public QWidget
{
	Q_OBJECT

	public:
		explicit BlurCover(QWidget *window);
		void cover();

	protected:
		void paintEvent(QPaintEvent *event) override;
		bool eventFilter(QObject *object, QEvent *event) override;

	private:
		QPixmap m_picture;
};

// 69: password when the program starts, and blur when another program is used
class LockScreen : public QObject
{
	Q_OBJECT

	public:
		LockScreen(QSettings *settings, QWidget *window);
		static bool hasPassword(const QSettings *settings);
		static void setPassword(QSettings *settings, const QString &password);
		static bool checkPassword(const QSettings *settings, const QString &password);
		bool isLocked() const;

	public slots:
		void lock();

	protected:
		bool eventFilter(QObject *object, QEvent *event) override;

	private:
		void stateChanged(Qt::ApplicationState state);
		void tryUnlock();

		QSettings *m_settings;
		QWidget *m_window;
		QPointer<QWidget> m_screen;
		QLineEdit *m_edit = nullptr;
		QLabel *m_message = nullptr;
		QHash<QWidget*, QPointer<BlurCover>> m_covers;
		QTimer *m_timer;
};

#endif // LOCK_SCREEN_H
