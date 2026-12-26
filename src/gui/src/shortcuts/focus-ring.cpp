#include "shortcuts/focus-ring.h"
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QPainter>
#include <QSlider>
#include <QTabBar>
#include <QTimer>
#include "shortcuts/shortcuts.h"
#include "ui/ui-colors.h"
#include "ui/wall-tile.h"


FocusRing *FocusRing::instance()
{
	static auto *ring = new FocusRing(qApp);
	return ring;
}

FocusRing::FocusRing(QObject *parent)
	: QObject(parent)
{
	// The button can move or scroll: check its place from time to time, only while the frame is there
	m_timer = new QTimer(this);
	m_timer->setInterval(90);
	connect(m_timer, &QTimer::timeout, this, &FocusRing::place);
	connect(qApp, &QApplication::focusChanged, this, [this]() { QTimer::singleShot(0, this, &FocusRing::refresh); });
}

FocusRing::Frame::Frame(QWidget *window)
	: QWidget(window)
{
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setAttribute(Qt::WA_NoSystemBackground);
	setFocusPolicy(Qt::NoFocus);
}

void FocusRing::Frame::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
	const qreal radius = qMin<qreal>(14, r.height() / 2);
	painter.setPen(QPen(uiColors().accent, 2));
	painter.drawRoundedRect(r, radius, radius);
}

void FocusRing::refresh()
{ place(); }

void FocusRing::place()
{
	QWidget *focus = QApplication::focusWidget();
	const bool shown = Shortcuts::instance()->lastInputWasKeyboard() && focus != nullptr && focus->isVisible()
		&& (qobject_cast<QAbstractButton*>(focus) != nullptr || qobject_cast<QSlider*>(focus) != nullptr || qobject_cast<QComboBox*>(focus) != nullptr
			|| qobject_cast<QTabBar*>(focus) != nullptr || qobject_cast<QAbstractItemView*>(focus) != nullptr || qobject_cast<WallTile*>(focus) != nullptr);
	if (!shown) {
		m_timer->stop();
		if (m_frame != nullptr) {
			m_frame->hide();
		}
		return;
	}

	QWidget *window = focus->window();
	if (m_frame == nullptr || m_frame->parentWidget() != window) {
		delete m_frame;
		m_frame = new Frame(window);
	}
	const QRect visible = focus->visibleRegion().boundingRect();
	if (visible.isEmpty()) {
		m_frame->hide();
	} else {
		const QRect place = QRect(focus->mapTo(window, visible.topLeft()), visible.size()).adjusted(-3, -3, 3, 3).intersected(window->rect());
		if (m_frame->geometry() != place) {
			m_frame->setGeometry(place);
		}
		if (!m_frame->isVisible()) {
			m_frame->show();
		}
		m_frame->raise();
	}
	if (!m_timer->isActive()) {
		m_timer->start();
	}
}
