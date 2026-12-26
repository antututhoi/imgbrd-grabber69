#ifndef MENU_ROW_H
#define MENU_ROW_H

#include <QColor>
#include <QWidgetAction>
#include <functional>


class QHBoxLayout;
class QMenu;
class QPushButton;

// 69: row of round buttons at the top of a menu, for what is used all the time
class MenuRow : public QWidgetAction
{
	Q_OBJECT

	public:
		explicit MenuRow(QMenu *menu);
		QPushButton *add(const QString &icon, const QString &tooltip, const std::function<void()> &action, const QColor &color = QColor());
		static QAction *placeForMore(const QMenu *menu); // to insert other actions just under the row

	private:
		QMenu *m_menu;
		QHBoxLayout *m_layout;
};

#endif // MENU_ROW_H
