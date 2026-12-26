#include "ui/wall-tile.h"
#include "ui/hover-player.h"
#include <QEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QHelpEvent>
#include <QtMath>
#include "image-actions.h"
#include "shortcuts/shortcuts.h"
#include "ui/ui-colors.h"

static const qreal TILE_RADIUS = 12;
static const qreal BUTTON = 32;
static const qreal BUTTON_STEP = 38;
bool WallTile::s_tooltips = true;
bool WallTile::s_check = true;
bool WallTile::s_whole = false;
int WallTile::s_marks = WallTile::FrameAndSign;
QColor WallTile::s_savedColor("#35b8ff");
QColor WallTile::s_likedColor("#ff5b7f");
QStringList WallTile::s_buttons { "download", "like", "window", "browser" };


WallTile::~WallTile()
{ HoverPlayer::forget(this); }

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
void WallTile::setWasSaved(bool was)
{ m_wasSaved = was; update(); }
void WallTile::setWhole(bool whole)
{ s_whole = whole; }
void WallTile::setMarks(int style, const QColor &saved, const QColor &liked)
{
	s_marks = style;
	s_savedColor = saved;
	s_likedColor = liked;
}
QColor WallTile::savedColor()
{ return s_savedColor; }
QColor WallTile::likedColor()
{ return s_likedColor; }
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
void WallTile::setUnavailable(const QStringList &buttons)
{ m_unavailable = buttons; update(); }
void WallTile::setSelectable(bool selectable)
{ m_selectable = selectable; update(); }
void WallTile::setPlain(bool plain)
{
	m_plain = plain;
	setFocusPolicy(plain ? Qt::TabFocus : Qt::NoFocus);
	update();
}
void WallTile::setCurrent(bool current)
{
	if (current != m_current) {
		m_current = current;
		update();
	}
}
void WallTile::setTooltipsEnabled(bool enabled)
{ s_tooltips = enabled; }
void WallTile::setButtons(const QStringList &buttons, bool check)
{
	s_buttons = buttons;
	s_check = check;
}

void WallTile::setProgress(qint64 current, qint64 max)
{
	m_progress = current;
	m_progressMax = max;
	update();
}


// As many buttons as there is room for, the first ones of the list are the most important
QStringList WallTile::visibleButtons() const
{
	if (m_plain) {
		return {};
	}
	QStringList buttons;
	const int room = qFloor((width() - 6) / BUTTON_STEP);
	for (const QString &button : qAsConst(s_buttons)) {
		if (buttons.count() < room && !m_unavailable.contains(button)) {
			buttons.append(button);
		}
	}
	return buttons;
}

QRectF WallTile::zoneRect(int zone) const
{
	if (zone == Picture) {
		return rect();
	}
	if (zone == Check) {
		return m_selectable && (s_check || m_plain || m_selecting || m_checked) ? QRectF(width() - 34, 8, 26, 26) : QRectF();
	}
	if (zone >= 0) {
		return { width() - 40 - zone * BUTTON_STEP, height() - 40.0, BUTTON, BUTTON };
	}
	return {};
}

int WallTile::zoneAt(const QPointF &pos) const
{
	const int buttons = visibleButtons().count();
	for (int zone = Check; zone < buttons; ++zone) {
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
	if ((target == m_cacheSize && m_cacheWhole == s_whole) || target.isEmpty()) {
		return;
	}
	m_cacheSize = target;
	m_cacheWhole = s_whole;

	QImage image(target, QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	QPainter painter(&image);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setPen(Qt::NoPen);
	painter.setBrush(Qt::black);
	painter.drawRoundedRect(QRectF(QPointF(0, 0), QSizeF(target)), TILE_RADIUS * ratio, TILE_RADIUS * ratio);
	painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
	const QPixmap scaled = m_pixmap.scaled(target, s_whole ? Qt::KeepAspectRatio : Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
	// transparent pictures get the panel colour behind them
	QPixmap flat(target);
	flat.fill(uiColors().surf2);
	{
		QPainter p(&flat);
		// tall pictures are cut at the bottom rather than in the middle, faces are usually at the top
		p.drawPixmap(-(scaled.width() - target.width()) / 2, -(scaled.height() - target.height()) / (s_whole ? 2 : 4), scaled);
	}
	painter.drawPixmap(0, 0, flat);
	painter.end();

	m_cache = QPixmap::fromImage(image);
	m_cache.setDevicePixelRatio(ratio);

	// Ask for a sharper picture when this one has to be enlarged. A part can be cut off, so the height counts too
	if (m_pixmap.isNull()) {
		return;
	}
	const double byWidth = double(target.width()) / m_pixmap.width();
	const double byHeight = double(target.height()) / m_pixmap.height();
	const double enlarged = s_whole ? qMin(byWidth, byHeight) : qMax(byWidth, byHeight);
	const int width = qCeil(m_pixmap.width() * enlarged);
	if (enlarged > 1.25 && m_askedWidth < width) {
		m_askedWidth = qCeil(width * 1.25);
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
	const bool over = m_hover || m_current;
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
			const QSizeF size = QSizeF(m_frame.size()).scaled(r.size(), s_whole ? Qt::KeepAspectRatio : Qt::KeepAspectRatioByExpanding);
			painter.fillRect(r, c.surf2);
			painter.drawPixmap(QRectF((r.width() - size.width()) / 2, (r.height() - size.height()) / (s_whole ? 2 : 4), size.width(), size.height()), m_frame, QRectF(m_frame.rect()));
			painter.restore();
		} else {
			painter.drawPixmap(0, 0, m_cache);
		}
	} else {
		painter.setPen(Qt::NoPen);
		painter.setBrush(c.surf);
		painter.drawRoundedRect(r, TILE_RADIUS, TILE_RADIUS);
		const qreal s = qMin<qreal>(34, r.width() / 3);
		drawIcon69(painter, m_error ? "close" : "image", QRectF(r.center() - QPointF(s / 2, s / 2), QSizeF(s, s)), c.dim2);
	}

	if (m_plain && !m_checked) {
		// Not selected anymore
		painter.setPen(Qt::NoPen);
		painter.setBrush(QColor(0, 0, 0, 165));
		painter.drawRoundedRect(r, TILE_RADIUS, TILE_RADIUS);
	}

	const bool have = m_saved || m_wasSaved;
	if (have && s_marks == FrameAndDark && !over && !m_checked && hasPicture) {
		painter.setPen(Qt::NoPen);
		painter.setBrush(QColor(0, 0, 0, 135));
		painter.drawRoundedRect(r, TILE_RADIUS, TILE_RADIUS);
	}

	QFont font = this->font();
	font.setPixelSize(11);
	font.setBold(true);
	painter.setFont(font);
	const QFontMetrics fm(font);

	// Dark fade behind the buttons and the text
	const bool showTitle = !m_title.isEmpty();
	if (over || showTitle) {
		QPainterPath clip;
		clip.addRoundedRect(r, TILE_RADIUS, TILE_RADIUS);
		QLinearGradient gradient(0, qMax<qreal>(0, r.height() - 90), 0, r.height());
		gradient.setColorAt(0, QColor(0, 0, 0, 0));
		gradient.setColorAt(1, QColor(0, 0, 0, 200));
		painter.fillPath(clip, gradient);
	}

	const QStringList buttons = over ? visibleButtons() : QStringList();
	const qreal used = !buttons.isEmpty() ? 10 + buttons.count() * BUTTON_STEP : 10;
	const QRectF textRect(10, r.height() - 38, r.width() - 10 - used, 28);
	if (showTitle) {
		painter.setPen(Qt::white);
		painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(m_title, Qt::ElideRight, qFloor(textRect.width())));
	} else if (over && !m_caption.isEmpty() && fm.horizontalAdvance(m_caption) <= textRect.width()) {
		painter.setPen(QColor(255, 255, 255, 225));
		painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, m_caption);
	}

	// Downloaded and liked, then the kind (VIDEO, GIF...) and the number of pictures of a gallery
	qreal x = 8;
	if (!m_plain && have) {
		const QRectF b(x, 7, 23, 23);
		drawPill(painter, b.adjusted(-1.5, -1.5, 1.5, 1.5), QColor(0, 0, 0, 150));
		drawPill(painter, b, s_savedColor);
		drawIcon69(painter, m_saved ? "check" : "download", b.adjusted(4.5, 4.5, -4.5, -4.5), s_savedColor.lightnessF() > 0.45 ? QColor("#06141c") : QColor(Qt::white));
		x += 29;
	}
	if (!m_plain && m_liked) {
		const QRectF b(x, 7, 23, 23);
		drawPill(painter, b.adjusted(-1.5, -1.5, 1.5, 1.5), QColor(0, 0, 0, 150));
		drawPill(painter, b, s_likedColor);
		drawIcon69(painter, "heartFull", b.adjusted(4.5, 5, -4.5, -4), Qt::white);
		x += 29;
	}
	if (m_marked) {
		const QRectF b(x, 8, 20, 20);
		drawPill(painter, b, QColor("#ffc83d"));
		drawIcon69(painter, "starFull", b.adjusted(3.5, 3, -3.5, -4), QColor("#3a2a00"));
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
			drawIcon69(painter, video ? "play" : "stack", QRectF(b.left() + 5, b.top() + 4, 12, 12), Qt::white);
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
	} else if (!m_plain && s_marks != SignOnly && (have || m_liked)) {
		QLinearGradient both(0, 0, r.width(), r.height());
		both.setColorAt(0.35, have ? s_savedColor : s_likedColor);
		both.setColorAt(0.65, m_liked ? s_likedColor : s_savedColor);
		painter.setPen(QPen(QBrush(both), 3.5));
		painter.setBrush(Qt::NoBrush);
		painter.drawRoundedRect(r.adjusted(1.75, 1.75, -1.75, -1.75), TILE_RADIUS - 1, TILE_RADIUS - 1);
	} else if (m_mark.isValid()) {
		painter.setPen(QPen(m_mark, 2.5));
		painter.setBrush(Qt::NoBrush);
		painter.drawRoundedRect(r.adjusted(1.25, 1.25, -1.25, -1.25), TILE_RADIUS - 1, TILE_RADIUS - 1);
	}
	const QRectF check = zoneRect(Check);
	if ((over || m_checked || m_selecting || m_plain) && !check.isEmpty()) {
		if (m_checked) {
			drawPill(painter, check, c.accent);
			drawIcon69(painter, "check", check.adjusted(5, 5, -5, -5), c.onAccent);
		} else {
			painter.setPen(QPen(Qt::white, 1.6));
			painter.setBrush(QColor(0, 0, 0, m_zone == Check ? 190 : 110));
			painter.drawEllipse(check.adjusted(2, 2, -2, -2));
		}
	}

	// Buttons
	for (int i = 0; i < buttons.count(); ++i) {
		const QString &id = buttons[i];
		const QRectF button = zoneRect(i);
		const bool main = id == QLatin1String("download");
		QString icon = id;
		for (const auto &known : ImageActions::buttons()) {
			if (known.id == id) {
				icon = known.icon;
			}
		}
		QColor back = m_zone == i ? QColor(80, 80, 80, 200) : QColor(0, 0, 0, 160);
		QColor front = Qt::white;
		if (main) {
			icon = m_saved ? "check" : icon;
			back = m_saved ? s_savedColor.darker(150) : (m_zone == i ? mixColors(c.accent, Qt::white, 0.15) : c.accent);
			front = m_saved ? QColor(Qt::white) : c.onAccent;
		} else if (id == QLatin1String("like") && m_liked) {
			icon = "heartFull";
			front = QColor("#ff5b7f");
		}
		drawPill(painter, button, back);
		drawIcon69(painter, icon, button.adjusted(7, 7, -7, -7), front);
	}
	// Download progress
	if (m_progressMax > 0 && m_progress > 0 && m_progress < m_progressMax) {
		const QRectF line(10, r.height() - 9, r.width() - 20, 4);
		drawPill(painter, line, QColor(0, 0, 0, 160));
		drawPill(painter, QRectF(line.topLeft(), QSizeF(qMax<qreal>(4, line.width() * m_progress / m_progressMax), 4)), c.accent);
	}

	// Frame of the keyboard, visible on every picture and around a selected one too
	if (m_current) {
		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(QColor(0, 0, 0, 200), 6));
		painter.drawRoundedRect(r.adjusted(3, 3, -3, -3), TILE_RADIUS - 2, TILE_RADIUS - 2);
		painter.setPen(QPen(Qt::white, 3));
		painter.drawRoundedRect(r.adjusted(2, 2, -2, -2), TILE_RADIUS - 1, TILE_RADIUS - 1);
	}
}


bool WallTile::event(QEvent *event)
{
	if (event->type() == QEvent::ToolTip) {
		// The name of the button under the mouse, else the details of the picture
		const auto *help = static_cast<QHelpEvent*>(event);
		const int zone = zoneAt(help->pos());
		const QStringList buttons = visibleButtons();
		if (zone >= 0 && zone < buttons.count()) {
			for (const auto &known : ImageActions::buttons()) {
				if (known.id == buttons[zone]) {
					QToolTip::showText(help->globalPos(), known.id == "download" && m_saved ? tr("Downloaded") : Shortcuts::instance()->withKeys(known.text, "wall." + known.id), this, zoneRect(zone).toRect());
				}
			}
			return true;
		}
		if (!s_tooltips || m_plain) {
			return true;
		}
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

// In the list of the selected pictures
void WallTile::keyPressEvent(QKeyEvent *event)
{
	if (!m_plain) {
		event->ignore();
		return;
	}
	switch (event->key())
	{
		case Qt::Key_Space:
		case Qt::Key_X:
			setChecked(!m_checked);
			emit toggled(m_checked, false);
			break;
		case Qt::Key_Return:
		case Qt::Key_Enter: emit clicked(); break;
		case Qt::Key_Right: focusNextPrevChild(true); break;
		case Qt::Key_Left: focusNextPrevChild(false); break;
		case Qt::Key_Up:
		case Qt::Key_Down: {
			const bool down = event->key() == Qt::Key_Down;
			WallTile *best = nullptr;
			for (WallTile *other : parentWidget()->findChildren<WallTile*>(QString(), Qt::FindDirectChildrenOnly)) {
				if (qAbs(other->x() - x()) < width() / 2 && (down ? other->y() > y() : other->y() < y()) && (best == nullptr || qAbs(other->y() - y()) < qAbs(best->y() - y()))) {
					best = other;
				}
			}
			if (best != nullptr) {
				best->setFocus(Qt::TabFocusReason);
			}
			break;
		}
		default: event->ignore(); return;
	}
	event->accept();
}

void WallTile::mouseMoveEvent(QMouseEvent *event)
{
	const int zone = zoneAt(event->position());
	if (zone != m_zone) {
		m_zone = zone;
		update();
	}
}

void WallTile::mousePressEvent(QMouseEvent *event)
{
	if (event->button() != Qt::LeftButton && event->button() != Qt::MiddleButton) {
		event->ignore();
		return;
	}
	m_pressed = zoneAt(event->position());
	event->accept();
}

void WallTile::mouseReleaseEvent(QMouseEvent *event)
{
	if (event->button() != Qt::LeftButton && event->button() != Qt::MiddleButton) {
		event->ignore();
		return;
	}

	const int zone = zoneAt(event->position());
	const int pressed = m_pressed;
	m_pressed = None;
	if (zone != pressed || zone == None) {
		return;
	}
	if (event->button() == Qt::MiddleButton) {
		emit middleClicked();
		return;
	}

	const bool ctrl = event->modifiers().testFlag(Qt::ControlModifier);
	const QStringList buttons = visibleButtons();
	const bool onButton = zone >= 0 && zone < buttons.count() && !ctrl; // with Ctrl the buttons are only a part of the picture
	if (m_selectable && (zone == Check || (!onButton && ctrl != m_invertToggle))) {
		setChecked(!m_checked);
		emit toggled(m_checked, event->modifiers().testFlag(Qt::ShiftModifier));
	} else if (onButton) {
		if (buttons[zone] != QLatin1String("download") || !m_saved) {
			emit buttonClicked(buttons[zone]);
		}
	} else {
		emit clicked();
	}
}
