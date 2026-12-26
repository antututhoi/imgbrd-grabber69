#include "ui/wall-cursor.h"
#include <QApplication>
#include <QCursor>
#include <QScrollArea>
#include <QScrollBar>
#include <utility>
#include "models/image.h"
#include "shortcuts/shortcuts.h"
#include "tabs/image-preview.h"
#include "ui/wall-tile.h"


WallCursor::WallCursor(QScrollArea *area, std::function<QList<ImagePreview*>()> previews, QObject *parent)
	: QObject(parent), m_area(area), m_previews(std::move(previews))
{}

QList<ImagePreview*> WallCursor::previews() const
{
	QList<ImagePreview*> visible;
	for (ImagePreview *preview : m_previews()) {
		if (preview != nullptr && preview->tile() != nullptr && !preview->isHidden() && preview->tile()->isVisible()) {
			visible.append(preview);
		}
	}
	return visible;
}

QRect WallCursor::place(const ImagePreview *preview) const
{ return { preview->tile()->mapTo(m_area->widget(), QPoint(0, 0)), preview->tile()->size() }; }

QRect WallCursor::screen() const
{ return { m_area->widget()->mapFrom(m_area->viewport(), QPoint(0, 0)), m_area->viewport()->size() }; }

ImagePreview *WallCursor::current() const
{ return m_current != nullptr && m_current->tile() != nullptr && !m_current->isHidden() ? m_current.data() : nullptr; }

bool WallCursor::contains(const QWidget *widget) const
{ return m_area != nullptr && widget != nullptr && (widget == m_area || m_area->isAncestorOf(widget)); }

static ImagePreview *under(const QList<ImagePreview*> &previews, const QWidget *widget)
{
	for (const QWidget *w = widget; w != nullptr; w = w->parentWidget()) {
		if (qobject_cast<const WallTile*>(w) != nullptr) {
			for (ImagePreview *preview : previews) {
				if (preview->tile() == w) {
					return preview;
				}
			}
			return nullptr;
		}
	}
	return nullptr;
}

ImagePreview *WallCursor::target(const ShortcutTrigger &trigger) const
{
	if (m_area == nullptr || m_area->widget() == nullptr) {
		return nullptr;
	}
	const QList<ImagePreview*> all = previews();
	if (trigger.kind != ShortcutTrigger::Key) {
		return under(all, trigger.widget);
	}
	if (m_frame && current() != nullptr) {
		return current();
	}
	ImagePreview *hovered = under(all, QApplication::widgetAt(QCursor::pos()));
	return hovered != nullptr ? hovered : current();
}

void WallCursor::setCurrent(ImagePreview *preview, bool frame)
{
	if (m_current != nullptr && m_current != preview && m_current->tile() != nullptr) {
		m_current->tile()->setCurrent(false);
	}
	if (m_current != preview) {
		disconnect(m_goneConnection);
		if (preview != nullptr) {
			m_goneConnection = connect(preview, &ImagePreview::gone, this, [this]() { m_current = nullptr; });
		}
	}
	m_current = preview;
	m_frame = frame && preview != nullptr;
	m_mouse = QCursor::pos();
	if (preview == nullptr || preview->tile() == nullptr) {
		return;
	}
	preview->tile()->setCurrent(m_frame);
	if (m_frame) {
		const QRect tile = place(preview);
		const QRect seen = screen();
		QScrollBar *bar = m_area->verticalScrollBar();
		if (tile.top() < seen.top() + 8 || tile.height() > seen.height()) {
			bar->setValue(bar->value() + tile.top() - seen.top() - 16);
		} else if (tile.bottom() > seen.bottom() - 8) {
			bar->setValue(bar->value() + tile.bottom() - seen.bottom() + 24);
		}
		emit preview->hovered(); // for the details
	}
}

void WallCursor::showImage(const Image *image, bool frame)
{
	for (ImagePreview *preview : previews()) {
		if (preview->image().data() == image) {
			setCurrent(preview, frame);
			return;
		}
	}
}

// The frame goes away as soon as the mouse is really moved
void WallCursor::mouseOver(ImagePreview *preview)
{
	if (QCursor::pos() == m_mouse) {
		return; // the wall was scrolled under the mouse
	}
	if (m_frame || m_current != preview) {
		setCurrent(preview, false);
	}
}

void WallCursor::focus()
{
	if (m_area != nullptr) {
		m_area->setFocus(Qt::ShortcutFocusReason);
	}
}

void WallCursor::showStart()
{
	if (m_area != nullptr && m_area->widget() != nullptr) {
		setCurrent(start(), true);
	}
}

QWidget *WallCursor::area() const
{ return m_area; }

// Where to begin: under the mouse, the last one, or the first one on the screen
ImagePreview *WallCursor::start() const
{
	const QList<ImagePreview*> all = previews();
	const QRect seen = screen();
	ImagePreview *hovered = QCursor::pos() != m_mouse ? under(all, QApplication::widgetAt(QCursor::pos())) : nullptr;
	if (hovered != nullptr) {
		return hovered;
	}
	if (current() != nullptr && place(current()).intersects(seen)) {
		return current();
	}
	ImagePreview *best = nullptr;
	for (ImagePreview *preview : all) {
		const QRect tile = place(preview);
		if (tile.top() < seen.top() - 4 || !tile.intersects(seen)) {
			continue;
		}
		if (best == nullptr || tile.top() < place(best).top() - 4 || (qAbs(tile.top() - place(best).top()) <= 4 && tile.left() < place(best).left())) {
			best = preview;
		}
	}
	return best != nullptr ? best : all.value(0, nullptr);
}

void WallCursor::move(int right, int down)
{
	if (m_area == nullptr || m_area->widget() == nullptr) {
		return;
	}
	if (!m_frame || current() == nullptr) {
		setCurrent(start(), true); // the first press only shows where we are
		return;
	}

	const QRect from = place(current());
	const QList<ImagePreview*> all = previews();
	ImagePreview *best = nullptr;
	double bestScore = 0;
	for (ImagePreview *preview : all) {
		if (preview == current()) {
			continue;
		}
		const QRect to = place(preview);
		double score;
		if (down != 0) {
			const int shared = qMin(from.right(), to.right()) - qMax(from.left(), to.left());
			const int distance = down > 0 ? to.top() - from.bottom() : from.top() - to.bottom();
			if (shared < qMin(from.width(), to.width()) / 2 || distance < -4) {
				continue;
			}
			score = distance;
		} else {
			const int distance = right > 0 ? to.left() - from.right() : from.left() - to.right();
			if (distance < -4) {
				continue;
			}
			score = distance * 20 + qAbs(to.center().y() - from.center().y());
		}
		if (best == nullptr || score < bestScore) {
			best = preview;
			bestScore = score;
		}
	}

	// At the end of a line: the other side, a bit lower or higher
	if (best == nullptr && right != 0) {
		for (ImagePreview *preview : all) {
			const QRect to = place(preview);
			const int side = right > 0 ? to.left() : -to.right();
			const int distance = right > 0 ? to.center().y() - from.center().y() : from.center().y() - to.center().y();
			if (distance <= 4) {
				continue;
			}
			const double score = side * 20.0 + distance;
			if (best == nullptr || score < bestScore) {
				best = preview;
				bestScore = score;
			}
		}
	}

	if (best != nullptr) {
		setCurrent(best, true);
	} else if (down != 0) {
		// To the end, where the buttons or more pictures are
		QScrollBar *bar = m_area->verticalScrollBar();
		bar->setValue(down > 0 ? bar->maximum() : bar->minimum());
	}
}

void WallCursor::movePage(int direction)
{
	if (m_area == nullptr || m_area->widget() == nullptr) {
		return;
	}
	QScrollBar *bar = m_area->verticalScrollBar();
	const int before = bar->value();
	const QPoint middle = m_frame && current() != nullptr ? place(current()).center() : screen().center();
	bar->setValue(before + direction * qMax(60, m_area->viewport()->height() - 60));
	const QPoint wanted(middle.x(), middle.y() + bar->value() - before);

	ImagePreview *best = nullptr;
	int bestDistance = 0;
	for (ImagePreview *preview : previews()) {
		const QRect tile = place(preview);
		if (!tile.intersects(screen())) {
			continue;
		}
		const int distance = (tile.center() - wanted).manhattanLength();
		if (best == nullptr || distance < bestDistance) {
			best = preview;
			bestDistance = distance;
		}
	}
	if (best != nullptr) {
		setCurrent(best, true);
	}
}

void WallCursor::moveToEnd(bool last)
{
	const QList<ImagePreview*> all = m_area != nullptr && m_area->widget() != nullptr ? previews() : QList<ImagePreview*>();
	if (!all.isEmpty()) {
		setCurrent(last ? all.last() : all.first(), true);
	}
}
