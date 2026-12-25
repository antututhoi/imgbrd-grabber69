#include "viewer/image-view.h"
#include <QMouseEvent>
#include <QPainter>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QWheelEvent>
#include <QtMath>
#include "ui/ui-colors.h"


ImageView::ImageView(QWidget *parent)
	: QWidget(parent)
{
	setMouseTracking(true);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	m_refineTimer = new QTimer(this);
	m_refineTimer->setSingleShot(true);
	m_refineTimer->setInterval(90);
	connect(m_refineTimer, &QTimer::timeout, this, &ImageView::refine);
}

void ImageView::setPlaceholder(const QPixmap &pixmap, const QSize &fullSize)
{
	m_image = QImage();
	m_scaled = QPixmap();
	m_placeholder = pixmap;
	m_placeholderSize = fullSize.isEmpty() ? pixmap.size() * 3 : fullSize;
	m_notes.clear();
	m_hoverNote = -1;
	m_scaleUp = false;
	fit();
}

void ImageView::setImage(const QImage &image, bool scaleUp)
{
	m_image = image;
	m_scaled = QPixmap();
	m_scaleUp = scaleUp;
	m_placeholder = QPixmap();
	fit();
	refine();
}

void ImageView::setNotes(const QList<SiteNote> &notes, const QSize &fullSize)
{
	m_notes = notes;
	m_notesSize = fullSize;
	m_hoverNote = -1;
	update();
}
void ImageView::setNotesVisible(bool visible)
{
	m_notesVisible = visible;
	m_hoverNote = -1;
	update();
}
void ImageView::setWheelZoom(bool zoom)
{ m_wheelZoom = zoom; }
bool ImageView::isFit() const
{ return m_fit; }

// Size of the picture at 100%, in logical pixels
QSizeF ImageView::baseSize() const
{
	const QSize size = !m_image.isNull() ? m_image.size() : m_placeholderSize;
	return QSizeF(size) / devicePixelRatioF();
}

double ImageView::fitZoom() const
{
	const QSizeF base = baseSize();
	if (base.isEmpty() || size().isEmpty()) {
		return 1;
	}
	const double zoom = qMin(width() / base.width(), height() / base.height());
	return m_scaleUp ? zoom : qMin(1.0, zoom);
}

void ImageView::fit()
{
	m_fit = true;
	m_zoom = fitZoom();
	m_offset = QPointF();
	m_refineTimer->start();
	updateCursor();
	emit zoomChanged(qRound(m_zoom * 100));
	update();
}

void ImageView::actualSize()
{
	m_fit = false;
	const QPointF center(width() / 2.0, height() / 2.0);
	zoomBy(1.0 / m_zoom, center);
}

void ImageView::zoomBy(double factor, QPointF center)
{
	if (baseSize().isEmpty()) {
		return;
	}
	if (center.isNull()) {
		center = QPointF(width() / 2.0, height() / 2.0);
	}
	const double low = qMin(0.05, fitZoom());
	const double zoom = qBound(low, m_zoom * factor, 16.0);
	const QPointF middle(width() / 2.0, height() / 2.0);
	// The point under the mouse stays where it is
	const QPointF point = (center - middle - m_offset) / m_zoom;
	m_offset = center - middle - point * zoom;
	m_zoom = zoom;
	m_fit = false;
	clampOffset();
	m_refineTimer->start();
	updateCursor();
	emit zoomChanged(qRound(m_zoom * 100));
	update();
}

QRectF ImageView::imageRect() const
{
	const QSizeF size = baseSize() * m_zoom;
	return { (width() - size.width()) / 2 + m_offset.x(), (height() - size.height()) / 2 + m_offset.y(), size.width(), size.height() };
}

void ImageView::clampOffset()
{
	const QSizeF size = baseSize() * m_zoom;
	const double x = qMax(0.0, (size.width() - width()) / 2);
	const double y = qMax(0.0, (size.height() - height()) / 2);
	m_offset = QPointF(qBound(-x, m_offset.x(), x), qBound(-y, m_offset.y(), y));
}

void ImageView::updateCursor()
{
	const QSizeF size = baseSize() * m_zoom;
	const bool movable = size.width() > width() + 1 || size.height() > height() + 1;
	setCursor(movable ? (m_dragging ? Qt::ClosedHandCursor : Qt::OpenHandCursor) : Qt::ArrowCursor);
}

// Zooming uses a quick drawing, replaced by a sharp one when the zoom stops
void ImageView::refine()
{
	if (m_image.isNull() || m_zoom >= 1 || qFuzzyCompare(m_scaledZoom, m_zoom) && !m_scaled.isNull()) {
		return;
	}
	const qreal ratio = devicePixelRatioF();
	const QSize target = (baseSize() * m_zoom * ratio).toSize();
	if (target.isEmpty()) {
		return;
	}
	m_scaled = QPixmap::fromImage(m_image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
	m_scaled.setDevicePixelRatio(ratio);
	m_scaledZoom = m_zoom;
	update();
}

int ImageView::noteAt(const QPointF &pos) const
{
	if (!m_notesVisible || m_notes.isEmpty() || m_notesSize.isEmpty()) {
		return -1;
	}
	const QRectF area = imageRect();
	const double sx = area.width() / m_notesSize.width();
	const double sy = area.height() / m_notesSize.height();
	for (int i = m_notes.count() - 1; i >= 0; --i) {
		const QRectF &r = m_notes[i].rect;
		if (QRectF(area.x() + r.x() * sx, area.y() + r.y() * sy, r.width() * sx, r.height() * sy).contains(pos)) {
			return i;
		}
	}
	return -1;
}

void ImageView::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	QPainter painter(this);
	const QRectF area = imageRect();
	painter.setRenderHint(QPainter::SmoothPixmapTransform, m_zoom < 4);

	if (m_image.isNull()) {
		if (!m_placeholder.isNull()) {
			painter.drawPixmap(area, m_placeholder, QRectF(m_placeholder.rect()));
		}
		return;
	}

	if (!m_scaled.isNull() && qFuzzyCompare(m_scaledZoom, m_zoom)) {
		painter.drawPixmap(area.topLeft(), m_scaled);
	} else {
		painter.drawImage(area, m_image);
	}

	if (!m_notesVisible || m_notes.isEmpty() || m_notesSize.isEmpty()) {
		return;
	}
	const UiColors &c = uiColors();
	const double sx = area.width() / m_notesSize.width();
	const double sy = area.height() / m_notesSize.height();
	painter.setRenderHint(QPainter::Antialiasing);
	for (int i = 0; i < m_notes.count(); ++i) {
		const QRectF &r = m_notes[i].rect;
		const QRectF box(area.x() + r.x() * sx, area.y() + r.y() * sy, r.width() * sx, r.height() * sy);
		painter.setPen(QPen(c.accent, i == m_hoverNote ? 2 : 1.2));
		QColor fill = c.accent;
		fill.setAlpha(i == m_hoverNote ? 30 : 55);
		painter.setBrush(fill);
		painter.drawRoundedRect(box, 4, 4);
	}
	if (m_hoverNote >= 0) {
		const QRectF &r = m_notes[m_hoverNote].rect;
		QTextDocument document;
		QFont font = this->font();
		font.setPixelSize(14);
		document.setDefaultFont(font);
		document.setPlainText(m_notes[m_hoverNote].body);
		document.setTextWidth(qMin<qreal>(340, document.idealWidth() + 2));
		const QSizeF size = document.size();
		QPointF corner(area.x() + r.x() * sx, area.y() + (r.y() + r.height()) * sy + 6);
		corner.setX(qBound<qreal>(6, corner.x(), qMax<qreal>(6, width() - size.width() - 22)));
		if (corner.y() + size.height() + 14 > height()) {
			corner.setY(qMax<qreal>(6, area.y() + r.y() * sy - size.height() - 16));
		}
		painter.setPen(QPen(c.outline2, 1));
		painter.setBrush(c.surf2);
		painter.drawRoundedRect(QRectF(corner, size + QSizeF(16, 8)), 10, 10);
		painter.translate(corner + QPointF(8, 4));
		QTextCursor cursor(&document);
		cursor.select(QTextCursor::Document);
		QTextCharFormat format;
		format.setForeground(c.text);
		cursor.mergeCharFormat(format);
		document.drawContents(&painter);
	}
}

void ImageView::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	if (m_fit) {
		fit();
	} else {
		clampOffset();
	}
}

void ImageView::wheelEvent(QWheelEvent *event)
{
	const int angle = event->angleDelta().y();
	if (m_wheelZoom != event->modifiers().testFlag(Qt::ControlModifier)) {
		if (angle != 0) {
			zoomBy(qPow(1.0018, angle), event->position());
		}
	} else {
		m_wheelSum += angle;
		if (qAbs(m_wheelSum) >= 120) {
			const int direction = m_wheelSum < 0 ? 1 : -1;
			m_wheelSum = 0;
			emit wheelStep(direction);
		}
	}
	event->accept();
}

void ImageView::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton) {
		m_last = event->position();
		m_dragging = true;
		updateCursor();
	} else if (event->button() == Qt::MiddleButton) {
		emit middleClicked();
	} else {
		event->ignore();
	}
}

void ImageView::mouseMoveEvent(QMouseEvent *event)
{
	if (m_dragging) {
		m_offset += event->position() - m_last;
		m_last = event->position();
		clampOffset();
		update();
		return;
	}
	const int note = noteAt(event->position());
	if (note != m_hoverNote) {
		m_hoverNote = note;
		update();
	}
	event->ignore(); // the viewer shows its buttons when the mouse moves
}

void ImageView::mouseReleaseEvent(QMouseEvent *event)
{
	Q_UNUSED(event)
	m_dragging = false;
	updateCursor();
}

void ImageView::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (event->button() != Qt::LeftButton) {
		return;
	}
	m_dragging = false;
	if (m_fit && fitZoom() < 0.999) {
		m_fit = false;
		zoomBy(1.0 / m_zoom, event->position());
	} else if (m_fit) {
		zoomBy(2.0, event->position());
	} else {
		fit();
	}
}

void ImageView::leaveEvent(QEvent *event)
{
	Q_UNUSED(event)
	if (m_hoverNote >= 0) {
		m_hoverNote = -1;
		update();
	}
}
