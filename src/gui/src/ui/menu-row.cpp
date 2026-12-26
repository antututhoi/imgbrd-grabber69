#include "ui/menu-row.h"
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QPushButton>
#include <QStyle>
#include "ui/ui-colors.h"


MenuRow::MenuRow(QMenu *menu)
	: QWidgetAction(menu), m_menu(menu)
{
	auto *row = new QWidget(menu);
	row->setObjectName("quickRow");
	m_layout = new QHBoxLayout(row);
	m_layout->setContentsMargins(6, 4, 6, 8);
	m_layout->setSpacing(6);
	row->setFocusPolicy(Qt::TabFocus); // the menu goes there with the arrows
	row->installEventFilter(this);
	setDefaultWidget(row);
	menu->addAction(this);
}

QPushButton *MenuRow::add(const QString &icon, const QString &tooltip, const std::function<void()> &action, const QColor &color)
{
	auto *button = new QPushButton(defaultWidget());
	button->setObjectName("quickButton");
	button->setIcon(icon69(icon, color));
	button->setIconSize(QSize(18, 18));
	button->setMinimumSize(42, 34);
	button->setMaximumHeight(34);
	button->setToolTip(tooltip);
	button->setFocusPolicy(Qt::NoFocus);
	m_layout->addWidget(button, 1);
	m_buttons.append(button);
	connect(button, &QPushButton::clicked, this, [this, action]() {
		// The menu closes first: the action can open a window or change the page
		const auto copy = action;
		m_menu->close();
		copy();
	});
	return button;
}

void MenuRow::setCurrent(int index)
{
	m_current = index;
	for (int i = 0; i < m_buttons.count(); ++i) {
		QPushButton *button = m_buttons[i];
		if (button->property("current").toBool() != (i == index)) {
			button->setProperty("current", i == index);
			button->style()->unpolish(button);
			button->style()->polish(button);
		}
	}
}

// Left and right move between the buttons, up and down go on in the menu
bool MenuRow::eventFilter(QObject *object, QEvent *event)
{
	if (object == defaultWidget()) {
		if (event->type() == QEvent::FocusIn) {
			setCurrent(0);
		} else if (event->type() == QEvent::FocusOut) {
			setCurrent(-1);
		} else if (event->type() == QEvent::KeyPress && !m_buttons.isEmpty()) {
			const int key = static_cast<QKeyEvent*>(event)->key();
			if (key == Qt::Key_Left || key == Qt::Key_Right) {
				setCurrent((m_current + (key == Qt::Key_Right ? 1 : m_buttons.count() - 1)) % m_buttons.count());
				return true;
			}
			if ((key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) && m_current >= 0) {
				m_buttons[m_current]->click();
				return true;
			}
		}
	}
	return QWidgetAction::eventFilter(object, event);
}

QAction *MenuRow::placeForMore(const QMenu *menu)
{
	const QList<QAction*> actions = menu->actions();
	const int place = !actions.isEmpty() && qobject_cast<MenuRow*>(actions.first()) != nullptr ? 1 : 0;
	return actions.value(place, nullptr);
}
