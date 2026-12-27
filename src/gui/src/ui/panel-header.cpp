#include "ui/panel-header.h"
#include <QDockWidget>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include "shortcuts/shortcuts.h"
#include "ui/ui-colors.h"


PanelHeader::PanelHeader(const QString &title, const QString &shortcut, QDockWidget *dock)
	: QWidget(dock), m_dock(dock)
{
	setObjectName("folderHeader");
	setAttribute(Qt::WA_StyledBackground);
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(8, 2, 4, 2);
	layout->setSpacing(2);
	auto *label = new QLabel(title, this);
	label->setObjectName("folderTitle");
	layout->addWidget(label, 1);
	auto button = [this, layout]() {
		auto *button = new QPushButton(this);
		button->setObjectName("folderButton");
		button->setIconSize(QSize(16, 16));
		button->setFocusPolicy(Qt::TabFocus);
		layout->addWidget(button);
		return button;
	};
	m_window = button();
	m_close = button();
	m_close->setToolTip(tr("Hide this panel"));
	Shortcuts::bind(m_close, shortcut);
	connect(m_window, &QPushButton::clicked, dock, [dock]() { dock->setFloating(!dock->isFloating()); });
	connect(m_close, &QPushButton::clicked, dock, &QDockWidget::hide);
	connect(dock, &QDockWidget::topLevelChanged, this, &PanelHeader::updateIcons);
	updateIcons();
}

void PanelHeader::updateIcons()
{
	const bool window = m_dock->isFloating();
	m_window->setIcon(icon69(window ? "panels" : "window", uiColors().dim));
	m_window->setToolTip(window ? tr("Put it back into the window") : tr("Make it a window of its own"));
	m_close->setIcon(icon69("close", uiColors().dim));
}

void PanelHeader::changeEvent(QEvent *event)
{
	if (event->type() == QEvent::StyleChange) {
		QTimer::singleShot(0, this, &PanelHeader::updateIcons);
	}
	QWidget::changeEvent(event);
}
