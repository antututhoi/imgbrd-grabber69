#include "ui/nav-rail.h"
#include <QPainter>
#include <QVBoxLayout>
#include "ui/ui-colors.h"


RailButton::RailButton(const QString &icon, const QString &text, QWidget *parent)
	: QAbstractButton(parent), m_icon(icon)
{
	setText(text);
	setToolTip(text);
	setCursor(Qt::PointingHandCursor);
	setFocusPolicy(Qt::NoFocus);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void RailButton::setBadge(const QString &badge)
{
	if (m_badge != badge) {
		m_badge = badge;
		update();
	}
}

void RailButton::clearHover()
{
	m_hover = false;
	update();
}

QSize RailButton::sizeHint() const
{ return { 76, 56 }; }

void RailButton::enterEvent(QEnterEvent *event)
{
	Q_UNUSED(event)
	m_hover = true;
	update();
}
void RailButton::leaveEvent(QEvent *event)
{
	Q_UNUSED(event)
	m_hover = false;
	update();
}

void RailButton::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	const UiColors &c = uiColors();
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);

	const bool on = isChecked();
	const QRectF pill((width() - 52) / 2.0, 5, 52, 28);
	if (on || m_hover) {
		painter.setPen(Qt::NoPen);
		painter.setBrush(on ? c.tonal : c.surf2);
		painter.drawRoundedRect(pill, 14, 14);
	}
	const QColor color = on ? c.onTonal : (m_hover ? c.text : c.dim);
	drawIcon69(painter, m_icon, QRectF(pill.center() - QPointF(10, 10), QSizeF(20, 20)), color, on ? 2.2 : 1.9);

	QFont font = this->font();
	font.setPixelSize(11);
	font.setBold(on);
	painter.setFont(font);
	painter.setPen(color);
	const QString label = QFontMetrics(font).elidedText(text(), Qt::ElideRight, width() - 2);
	painter.drawText(QRectF(0, 35, width(), 16), Qt::AlignCenter, label);

	if (!m_badge.isEmpty()) {
		font.setPixelSize(10);
		font.setBold(true);
		painter.setFont(font);
		const qreal w = qMax<qreal>(16, QFontMetrics(font).horizontalAdvance(m_badge) + 8);
		const QRectF badge(qMin<qreal>(width() - w - 1, pill.center().x() + 6), 3, w, 16);
		painter.setPen(Qt::NoPen);
		painter.setBrush(c.accent);
		painter.drawRoundedRect(badge, 8, 8);
		painter.setPen(c.onAccent);
		painter.drawText(badge, Qt::AlignCenter, m_badge);
	}
}


NavRail::NavRail(QWidget *parent)
	: QWidget(parent)
{
	setObjectName("navRail");
	m_layout = new QVBoxLayout(this);
	m_layout->setContentsMargins(2, 6, 2, 8);
	m_layout->setSpacing(4);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
}

RailButton *NavRail::addButton(const QString &icon, const QString &text, bool page)
{
	auto *button = new RailButton(icon, text, this);
	m_layout->addWidget(button);
	if (page) {
		button->setCheckable(true);
		m_pages.append(button);
	}
	return button;
}

void NavRail::addStretch()
{ m_layout->addStretch(1); }

void NavRail::setCurrent(RailButton *current)
{
	for (RailButton *button : qAsConst(m_pages)) {
		button->setChecked(button == current);
	}
}

void NavRail::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	QPainter(this).fillRect(rect(), uiColors().bg);
}
