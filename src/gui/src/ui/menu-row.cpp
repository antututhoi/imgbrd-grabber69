#include "ui/menu-row.h"
#include <QHBoxLayout>
#include <QMenu>
#include <QPushButton>
#include "ui/ui-colors.h"


MenuRow::MenuRow(QMenu *menu)
	: QWidgetAction(menu), m_menu(menu)
{
	auto *row = new QWidget(menu);
	row->setObjectName("quickRow");
	m_layout = new QHBoxLayout(row);
	m_layout->setContentsMargins(6, 4, 6, 8);
	m_layout->setSpacing(6);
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
	connect(button, &QPushButton::clicked, this, [this, action]() {
		// The menu closes first: the action can open a window or change the page
		const auto copy = action;
		m_menu->close();
		copy();
	});
	return button;
}

QAction *MenuRow::placeForMore(const QMenu *menu)
{
	const QList<QAction*> actions = menu->actions();
	const int place = !actions.isEmpty() && qobject_cast<MenuRow*>(actions.first()) != nullptr ? 1 : 0;
	return actions.value(place, nullptr);
}
