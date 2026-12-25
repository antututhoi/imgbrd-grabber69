#include "ui/wall-tile.h"
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include "ui/ui-colors.h"

static const qreal TILE_RADIUS = 12;
bool WallTile::s_tooltips = true;


WallTile::WallTile(QWidget *parent)
	: QWidget(parent)
{
	setMouseTracking(true);
	setCursor(Qt::PointingHandCursor);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
}

void WallTile::setPixmap(const QPixmap &pixmap)
{
	m_pixmap = pixmap;
	m_error = false;
	m_cacheSize = QSize();
	update();
}
const QPixmap &WallTile::pixmap() const
{ return m_pixmap; }

void WallTile::setError(bool error)
{ m_error = error; update(); }
void WallTile::setBadge(const QString &badge)
{ m_badge = badge; update(); }
void WallTile::setCounter(const QString &counter)
{ m_counter = counter; update(); }
void WallTile::setCaption(const QString &caption)
{ m_caption = caption; update(); }
void WallTile::setTitle(const QString &title)
{ m_title = title; update(); }
void WallTile::setMark(const QColor &color)
{ m_mark = color; update(); }
void WallTile::setSaved(bool saved)
{ m_saved = saved; update(); }
bool WallTile::isSaved() const
{ return m_saved; }
void WallTile::setLiked(bool liked)
{ m_liked = liked; update(); }
void WallTile::setMarked(const QStringList &tags)
{ m_marked = !tags.isEmpty(); update(); }
void WallTile::setFrame(const QPixmap &frame)
{
	if (!frame.isNull() || !m_frame.isNull()) {
		m_frame = frame;
		update();
	}
}
void WallTile::setChecked(bool checked)
{ m_checked = checked; update(); }
bool WallTile::isChecked() const
{ return m_checked; }
void WallTile::setSelecting(bool selecting)
{
	if (m_selecting != selecting) {
		m_selecting = selecting;
		update();
	}
}
void WallTile::setInvertToggle(bool invertToggle)
{ m_invertToggle = invertToggle; }
void WallTile::setHasBrowser(bool hasBrowser)
{ m_hasBrowser = hasBrowser; }
void WallTile::setTooltipsEnabled(bool enabled)
{ s_tooltips = enabled; }

void WallTile::setProgress(qint64 current, qint64 max)
{
	m_progress = current;
	m_progressMax = max;
	update();
}


QRectF WallTile::zoneRect(Zone zone) const
{
	const qreal w = width();
	const qreal h = height();
	switch (zone)
	{
		case Picture: return rect();
		case Check: return { w - 34, 8, 26, 26 };
		case Download: return { w - 40, h - 40, 32, 32 };
		case Like: return w >= 84 ? QRectF(w - 78, h - 40, 32, 32) : QRectF();
		case Browser: return m_hasBrowser && w >= 130 ? QRectF(w - 116, h - 40, 32, 32) : QRectF();
		default: return {};
	}
}

WallTile::Zone WallTile::zoneAt(const QPointF &pos) const
{
	for (Zone zone : { Check, Download, Like, Browser }) {
		if (!zoneRect(zone).isEmpty() && zoneRect(zone).adjusted(-3, -3, 3, 3).contains(pos)) {
			return zone;
		}
	}
	return rect().contains(pos.toPoint()) ? Picture : None;
}

// Scales the picture once per size: it fills the tile, so nothing but the picture is visible
void WallTile::updateCache()
{
	const qreal ratio = devicePixelRatioF();
	const QSize target = (QSizeF(size()) * ratio).toSize();
	if (target == m_cacheSize || target.isEmpty()) {
		return;
	}
	m_cacheSize = target;

	QImage image(target, QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	QPainter painter(&image);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setPen(Qt::NoPen);
	painter.setBrush(Qt::black);
	painter.drawRoundedRect(QRectF(QPointF(0, 0), QSizeF(target)), TILE_RADIUS * ratio, TILE_RADIUS * ratio);
	painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
	const QPixmap scaled = m_pixmap.scaled(target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
	// transparent pictures get the panel colour behind them
	QPixmap flat(target);
	flat.fill(uiColors().surf2);
	{
		QPainter p(&flat);
		// tall pictures are cut at the bottom rather than in the middle, faces are usually at the top
		p.drawPixmap(-(scaled.width() - target.width()) / 2, -(scaled.height() - target.height()) / 4, scaled);
	}
	painter.drawPixmap(0, 0, flat);
	painter.end();

	m_cache = QPixmap::fromImage(image);
	m_cache.setDevicePixelRatio(ratio);

	// Ask for a sharper picture when this one has to be enlarged
	if (m_pixmap.width() < target.width() * 0.8 && m_askedWidth < target.width()) {
		m_askedWidth = qCeil(target.width() * 1.25);
		const int width = target.width();
		QMetaObject::invokeMethod(this, [this, width]() { emit pixmapTooSmall(width); }, Qt::QueuedConnection);
	}
}

void WallTile::drawPill(QPainter &painter, const QRectF &rect, const QColor &color) const
{
	painter.setPen(Qt::NoPen);
	painter.setBrush(color);
	const qreal radius = qMin(rect.width(), rect.height()) / 2;
	painter.drawRoundedRect(rect, radius, radius);
}

void WallTile::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)

	const UiColors &c = uiColors();
	const QRectF r = rect();
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);

	const bool hasPicture = !m_pixmap.isNull();
	if (hasPicture) {
		updateCache();
		if (!m_frame.isNull()) {
			QPainterPath clip;
			clip.addRoundedRect(r, TILE_RADIUS, TILE_RADIUS);
			painter.save();
			painter.setClipPath(clip);
			const QSizeF size = QSizeF(m_frame.size()).scaled(r.size(), Qt::KeepAspectRatioByExpanding);
			painter.drawPixmap(QRectF((r.width() - size.width()) / 2, (r.height() - size.height()) / 4, size.width(), size.height()), m_frame, QRectF(m_frame.rect()));
			painter.restore();
		} else {
			painter.drawPixmap(0, 0, m_cache);
		}
	} else {
		painter.setPen(Qt::NoPen);
		painter.setBrush(c.surf);
		painter.drawRoundedRect(r, TILE_RADIUS, TILE_RADIUS);
		const qreal s = qMin<qreal>(34, r.width() / 3);
		drawIcon69(painter, m_error ? "close" : "image", QRectF(r.center() - QPointF(s / 2, s / 2), QSizeF(s, s)), c.dim2, 1.5);
	}

	QFont font = this->font();
	font.setPixelSize(11);
	font.setBold(true);
	painter.setFont(font);
	const QFontMetrics fm(font);

	// Dark fade behind the buttons and the text
	const bool showTitle = !m_title.isEmpty();
	if (m_hover || showTitle) {
		QPainterPath clip;
		clip.addRoundedRect(r, TILE_RADIUS, TILE_RADIUS);
		QLinearGradient gradient(0, qMax<qreal>(0, r.height() - 90), 0, r.height());
		gradient.setColorAt(0, QColor(0, 0, 0, 0));
		gradient.setColorAt(1, QColor(0, 0, 0, 200));
		painter.fillPath(clip, gradient);
	}

	const qreal buttons = m_hover ? (zoneRect(Browser).isEmpty() ? (zoneRect(Like).isEmpty() ? 48 : 86) : 124) : 10 + (m_saved ? 28 : 0) + (m_liked ? 28 : 0);
	const QRectF textRect(10, r.height() - 38, r.width() - 10 - buttons, 28);
	if (showTitle) {
		painter.setPen(Qt::white);
		painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(m_title, Qt::ElideRight, qFloor(textRect.width())));
	} else if (m_hover && !m_caption.isEmpty() && fm.horizontalAdvance(m_caption) <= textRect.width()) {
		painter.setPen(QColor(255, 255, 255, 225));
		painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, m_caption);
	}

	// Kind (VIDEO, GIF...) and number of pictures of a gallery
	qreal x = 8;
	if (m_marked) {
		const QRectF b(x, 8, 20, 20);
		drawPill(painter, b, QColor("#ffc83d"));
		drawIcon69(painter, "starFull", b.adjusted(3.5, 3, -3.5, -4), QColor("#3a2a00"), 1.5);
		x += 25;
	}
	for (const QString &badge : { m_badge, m_counter }) {
		if (badge.isEmpty()) {
			continue;
		}
		const bool video = badge == QLatin1String("VIDEO");
		const bool counter = badge == m_counter;
		const qreal w = fm.horizontalAdvance(badge) + 14 + (video || counter ? 13 : 0);
		const QRectF b(x, 8, w, 20);
		drawPill(painter, b, QColor(0, 0, 0, 175));
		if (video || counter) {
			drawIcon69(painter, video ? "play" : "stack", QRectF(b.left() + 5, b.top() + 4, 12, 12), Qt::white, 2.2);
		}
		painter.setPen(Qt::white);
		painter.drawText(b.adjusted(video || counter ? 13 : 0, 0, 0, 0), Qt::AlignCenter, badge);
		x += w + 5;
	}

	// Selection
	if (m_checked) {
		painter.setPen(QPen(c.accent, 3.5));
		painter.setBrush(QColor(c.accent.red(), c.accent.green(), c.accent.blue(), 45));
		painter.drawRoundedRect(r.adjusted(1.75, 1.75, -1.75, -1.75), TILE_RADIUS - 1, TILE_RADIUS - 1);
	} else if (m_mark.isValid()) {
		painter.setPen(QPen(m_mark, 2.5));
		painter.setBrush(Qt::NoBrush);
		painter.drawRoundedRect(r.adjusted(1.25, 1.25, -1.25, -1.25), TILE_RADIUS - 1, TILE_RADIUS - 1);
	}
	if (m_hover || m_checked || m_selecting) {
		const QRectF check = zoneRect(Check);
		if (m_checked) {
			drawPill(painter, check, c.accent);
			drawIcon69(painter, "check", check.adjusted(5, 5, -5, -5), c.onAccent, 3);
		} else {
			painter.setPen(QPen(Qt::white, 2));
			painter.setBrush(QColor(0, 0, 0, m_zone == Check ? 190 : 110));
			painter.drawEllipse(check.adjusted(2, 2, -2, -2));
		}
	}

	// Buttons
	if (m_hover) {
		const QRectF like = zoneRect(Like);
		if (!like.isEmpty()) {
			drawPill(painter, like, m_zone == Like ? QColor(255, 255, 255, 90) : QColor(0, 0, 0, 150));
			drawIcon69(painter, m_liked ? "heartFull" : "heart", like.adjusted(7, 7, -7, -7), m_liked ? QColor("#ff5b7f") : QColor(Qt::white));
		}
		const QRectF browser = zoneRect(Browser);
		if (!browser.isEmpty()) {
			drawPill(painter, browser, m_zone == Browser ? QColor(255, 255, 255, 90) : QColor(0, 0, 0, 150));
			drawIcon69(painter, "browser", browser.adjusted(7, 7, -7, -7), Qt::white);
		}
		const QRectF download = zoneRect(Download);
		drawPill(painter, download, m_saved ? QColor("#2f9e5b") : (m_zone == Download ? mixColors(c.accent, Qt::white, 0.15) : c.accent));
		drawIcon69(painter, m_saved ? "check" : "download", download.adjusted(7, 7, -7, -7), m_saved ? QColor(Qt::white) : c.onAccent, 2.2);
	} else {
		qreal right = r.width() - 30;
		if (m_saved) {
			const QRectF saved(right, r.height() - 30, 22, 22);
			drawPill(painter, saved, QColor("#2f9e5b"));
			drawIcon69(painter, "check", saved.adjusted(5, 5, -5, -5), Qt::white, 3);
			right -= 26;
		}
		if (m_liked) {
			const QRectF liked(right, r.height() - 30, 22, 22);
			drawPill(painter, liked, QColor(0, 0, 0, 160));
			drawIcon69(painter, "heartFull", liked.adjusted(4.5, 4.5, -4.5, -4.5), QColor("#ff5b7f"));
		}
	}

	// Download progress
	if (m_progressMax > 0 && m_progress > 0 && m_progress < m_progressMax) {
		const QRectF line(10, r.height() - 9, r.width() - 20, 4);
		drawPill(painter, line, QColor(0, 0, 0, 160));
		drawPill(painter, QRectF(line.topLeft(), QSizeF(qMax<qreal>(4, line.width() * m_progress / m_progressMax), 4)), c.accent);
	}
}


bool WallTile::event(QEvent *event)
{
	if (event->type() == QEvent::ToolTip && !s_tooltips) {
		return true;
	}
	return QWidget::event(event);
}

void WallTile::enterEvent(QEnterEvent *event)
{
	m_hover = true;
	m_zone = zoneAt(event->position());
	update();
	emit hovered();
}

void WallTile::leaveEvent(QEvent *event)
{
	Q_UNUSED(event)
	m_hover = false;
	m_zone = None;
	update();
	emit left();
}

void WallTile::mouseMoveEvent(QMouseEvent *event)
{
	const Zone zone = zoneAt(event->position());
	if (zone != m_zone) {
		m_zone = zone;
		update();
	}
}

void WallTile::mousePressEvent(QMouseEvent *event)
{
	if (event->button() != Qt::LeftButton) {
		event->ignore();
		return;
	}
	m_pressed = zoneAt(event->position());
	event->accept();
}

void WallTile::mouseReleaseEvent(QMouseEvent *event)
{
	if (event->button() != Qt::LeftButton) {
		event->ignore();
		return;
	}

	const Zone zone = zoneAt(event->position());
	const Zone pressed = m_pressed;
	m_pressed = None;
	if (zone != pressed || zone == None) {
		return;
	}

	const bool ctrl = event->modifiers().testFlag(Qt::ControlModifier);
	if (zone == Check || (zone == Picture && ctrl != m_invertToggle)) {
		setChecked(!m_checked);
		emit toggled(m_checked, event->modifiers().testFlag(Qt::ShiftModifier));
	} else if (zone == Download && !ctrl) {
		if (!m_saved) {
			emit downloadRequested();
		}
	} else if (zone == Like && !ctrl) {
		emit likeRequested();
	} else if (zone == Browser && !ctrl) {
		emit browserRequested();
	} else {
		emit clicked();
	}
}
