#ifndef PANEL_HEADER_H
#define PANEL_HEADER_H

#include <QWidget>


class QDockWidget;
class QPushButton;

// 69: title of a panel, with buttons to make it a window of its own and to hide it. The panel is moved with it.
class PanelHeader : public QWidget
{
	Q_OBJECT

	public:
		PanelHeader(const QString &title, const QString &shortcut, QDockWidget *dock);

	protected:
		void changeEvent(QEvent *event) override;

	private:
		void updateIcons();
		QDockWidget *m_dock;
		QPushButton *m_window, *m_close;
};

#endif // PANEL_HEADER_H
