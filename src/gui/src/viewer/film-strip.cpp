#include "viewer/film-strip.h"
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QVariantAnimation>
#include <QWheelEvent>
#include "models/image.h"
#include "ui/ui-colors.h"
#include "ui/wall-tile.h"

static const int ITEM = 62;
static const int SPACE = 6;


FilmStrip::FilmStrip(QWidget *parent)
	: QWidget(parent)
{
	setMouseTracking(true);
	setCursor(Qt::PointingHandCursor);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	m_animation = new QVariantAnimation(this);
	m_animation->setDuration(180);
	m_animation->setEasingCurve(QEasingCurve::OutCubic);
	connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
		m_scroll = value.toDouble();
		update();
	});
}

QSize FilmStrip::sizeHint() const
{ return { 200, ITEM + 14 }; }

void FilmStrip::setImages(const QList<QSharedPointer<Image>> &images)
{
	m_images = images;
	m_cache.clear();
	m_selected.clear();
	m_hover = -1;
	update();
}

void FilmStrip::setSelected(const QSet<int> &selected)
{
	if (m_selected != selected) {
		m_selected = selected;
		update();
	}
}

void FilmStrip::setMarks(const QSet<int> &downloaded, const QSet<int> &liked)
{
	m_downloaded = downloaded;
	m_liked = liked;
	update();
}

void FilmStrip::setCurrent(int index)
{
	const bool first = m_current < 0 || !isVisible();
	m_current = index;
	const double target = index * (ITEM + SPACE) + ITEM / 2.0 - width() / 2.0;
	const double maximum = qMax(0.0, m_images.count() * double(ITEM + SPACE) - SPACE - width());
	const double wanted = qBound(0.0, target, maximum);
	m_animation->stop();
	if (first) {
		m_scroll = wanted;
	} else {
		m_animation->setStartValue(m_scroll);
		m_animation->setEndValue(wanted);
		m_animation->start();
	}
	update();
}

QRect FilmStrip::itemRect(int index) const
{
	const int total = m_images.count() * (ITEM + SPACE) - SPACE;
	const int left = total < width() ? (width() - total) / 2 : -qRound(m_scroll);
	return { left + index * (ITEM + SPACE), 7, ITEM, ITEM };
}

int FilmStrip::itemAt(const QPoint &pos) const
{
	if (m_images.isEmpty()) {
		return -1;
	}
	const int index = (pos.x() - itemRect(0).left()) / (ITEM + SPACE);
	return index >= 0 && index < m_images.count() && itemRect(index).contains(pos) ? index : -1;
}

void FilmStrip::clampScroll()
{
	m_scroll = qBound(0.0, m_scroll, qMax(0.0, m_images.count() * double(ITEM + SPACE) - SPACE - width()));
}

void FilmStrip::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	const UiColors &c = uiColors();
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	const qreal ratio = devicePixelRatioF();
	for (int i = 0; i < m_images.count(); ++i) {
		const QRect r = itemRect(i);
		if (r.right() < 0 || r.left() > width()) {
			continue;
		}
		const Image *img = m_images[i].data();
		QPixmap pixmap = m_cache.value(img);
		if (pixmap.isNull()) {
			const QPixmap source = img->previewImage();
			if (!source.isNull()) {
				const int size = qRound(ITEM * ratio);
				const QPixmap scaled = source.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
				pixmap = scaled.copy((scaled.width() - size) / 2, (scaled.height() - size) / 4, size, size);
				pixmap.setDevicePixelRatio(ratio);
				m_cache.insert(img, pixmap);
			}
		}
		QPainterPath clip;
		clip.addRoundedRect(QRectF(r), 9, 9);
		painter.save();
		painter.setClipPath(clip);
		painter.fillRect(r, c.surf2);
		painter.setOpacity(i == m_current || i == m_hover ? 1 : 0.55);
		if (!pixmap.isNull()) {
			painter.drawPixmap(r.topLeft(), pixmap);
		}
		painter.restore();
		// Same colours as on the wall
		qreal x = r.left() + 4;
		for (int kind = 0; kind < 2; ++kind) {
			if ((kind == 0 ? m_downloaded : m_liked).contains(i)) {
				const QRectF sign(x, r.bottom() - 17, 14, 14);
				painter.setPen(QPen(QColor(0, 0, 0, 160), 1.5));
				painter.setBrush(kind == 0 ? WallTile::savedColor() : WallTile::likedColor());
				painter.drawEllipse(sign);
				drawIcon69(painter, kind == 0 ? "check" : "heartFull", sign.adjusted(3, 3, -3, -3), kind == 0 ? QColor("#06141c") : QColor(Qt::white));
				x += 16;
			}
		}
		if (m_selected.contains(i)) {
			const QRectF check(r.right() - 20, r.top() + 4, 17, 17);
			painter.setPen(Qt::NoPen);
			painter.setBrush(c.accent);
			painter.drawEllipse(check);
			drawIcon69(painter, "check", check.adjusted(3, 3, -3, -3), c.onAccent);
		}
		if (i == m_current) {
			painter.setPen(QPen(c.accent, 3));
			painter.setBrush(Qt::NoBrush);
			painter.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), 9, 9);
		}
	}
}

void FilmStrip::wheelEvent(QWheelEvent *event)
{
	m_animation->stop();
	m_scroll -= event->angleDelta().y() + event->angleDelta().x();
	clampScroll();
	update();
	event->accept();
}

void FilmStrip::mouseMoveEvent(QMouseEvent *event)
{
	const int hover = itemAt(event->pos());
	if (hover != m_hover) {
		m_hover = hover;
		update();
	}
}
void FilmStrip::leaveEvent(QEvent *event)
{
	Q_UNUSED(event)
	m_hover = -1;
	update();
}

void FilmStrip::mouseReleaseEvent(QMouseEvent *event)
{
	const int index = itemAt(event->pos());
	if (index >= 0 && event->button() == Qt::LeftButton) {
		emit clicked(index);
	}
}
