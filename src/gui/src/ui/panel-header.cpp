#include "ui/panel-header.h"
#include <QDockWidget>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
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
	connect(m_window, &QPushButton::clicked, dock, [dock]() {
		if (dock->isFloating()) {
			dock->setProperty("window69", dock->geometry());
			dock->setFloating(false);
			return;
		}
		dock->setFloating(true);
		const QRect last = dock->property("window69").toRect();
		if (last.isValid()) {
			dock->setGeometry(last);
		} else {
			// A low panel would become a very flat window
			const QRect main = dock->parentWidget()->window()->geometry();
			const QSize size(qBound(420, dock->width(), 760), 460);
			dock->setGeometry(QRect(QPoint(main.center().x() - size.width() / 2, main.center().y() - size.height() / 2), size));
		}
	});
	connect(m_close, &QPushButton::clicked, dock, &QDockWidget::hide);
	connect(dock, &QDockWidget::topLevelChanged, this, &PanelHeader::updateIcons);
	updateIcons();
}

void PanelHeader::updateIcons()
{
	const bool window = m_dock->isFloating();
	if (property("window").toBool() != window) {
		setProperty("window", window); // a title bar which can be seen
		style()->unpolish(this);
		style()->polish(this);
	}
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
