#include "fixed-size-grid-layout.h"
#include <QVariant>
#include <QVector>
#include <QWidget>


FixedSizeGridLayout::FixedSizeGridLayout(QWidget *parent, int hSpacing, int vSpacing)
	: QLayout(parent), m_hSpace(hSpacing), m_vSpace(vSpacing), m_fixedWidth(150)
{}

FixedSizeGridLayout::FixedSizeGridLayout(int hSpacing, int vSpacing)
	: m_hSpace(hSpacing), m_vSpace(vSpacing), m_fixedWidth(150)
{}

FixedSizeGridLayout::~FixedSizeGridLayout()
{
	QLayoutItem *item;
	while ((item = takeAt(0)) != nullptr) {
		delete item;
	}
}


void FixedSizeGridLayout::setFixedWidth(int width)
{
	m_fixedWidth = width;
	invalidate();
}


void FixedSizeGridLayout::setWall(int tileWidth)
{
	if (m_wall != tileWidth) {
		m_wall = tileWidth;
		invalidate();
	}
}
void FixedSizeGridLayout::setWallShape(double ratio)
{
	if (!qFuzzyCompare(ratio + 1, m_wallShape + 1)) {
		m_wallShape = ratio;
		invalidate();
		if (parentWidget() != nullptr) {
			parentWidget()->updateGeometry();
		}
	}
}


void FixedSizeGridLayout::addItem(QLayoutItem *item)
{
	m_items.append(item);
	invalidate();
}

void FixedSizeGridLayout::insertItem(int index, QLayoutItem *item)
{
	if (index < 0 || index > m_items.count()) {
		index = m_items.count();
	}

	m_items.insert(index, item);
	invalidate();
}

void FixedSizeGridLayout::insertWidget(int index, QWidget *widget)
{
	addChildWidget(widget);
	insertItem(index, new QWidgetItemV2(widget));
}

int FixedSizeGridLayout::count() const
{
	return m_items.size();
}

QLayoutItem *FixedSizeGridLayout::itemAt(int index) const
{
	return m_items.value(index);
}

QLayoutItem *FixedSizeGridLayout::takeAt(int index)
{
	if (index >= 0 && index < m_items.size()) {
		auto *item = m_items.takeAt(index);
		invalidate();
		return item;
	}

	return nullptr;
}


int FixedSizeGridLayout::horizontalSpacing() const
{
	return m_hSpace >= 0
		? m_hSpace
		: smartSpacing(QStyle::PM_LayoutHorizontalSpacing);
}

int FixedSizeGridLayout::verticalSpacing() const
{
	return m_vSpace >= 0
		? m_vSpace
		: smartSpacing(QStyle::PM_LayoutVerticalSpacing);
}

Qt::Orientations FixedSizeGridLayout::expandingDirections() const
{
	return Qt::Horizontal | Qt::Vertical;
}

bool FixedSizeGridLayout::hasHeightForWidth() const
{
	return true;
}

int FixedSizeGridLayout::heightForWidth(int width) const
{
	return doLayout(QRect(0, 0, width, 0), true);
}

QSize FixedSizeGridLayout::minimumSize() const
{
	QSize size;
	if (m_wall > 0) {
		return { 100, 20 };
	}
	for (QLayoutItem *item : m_items) {
		size = size.expandedTo(item->minimumSize());
	}

	const auto margins = contentsMargins();
	size += QSize(margins.left() + margins.right(), margins.top() + margins.bottom());
	return size;
}

QSize FixedSizeGridLayout::sizeHint() const
{
	return minimumSize();
}

void FixedSizeGridLayout::setGeometry(const QRect &rect)
{
	QLayout::setGeometry(rect);
	doLayout(rect, false);
}


// 69: every picture keeps its shape and goes to the shortest column.
// The shape comes from the "wallRatio" property (height / width), known before the thumbnail is loaded, so nothing jumps around.
int FixedSizeGridLayout::doWallLayout(QRect rect, bool testOnly) const
{
	const auto margins = contentsMargins();
	const QRect area = rect.marginsRemoved(margins);
	const int space = qMax(0, horizontalSpacing());
	const int columns = qMax(1, (area.width() + space + m_wall / 3) / (m_wall + space));
	const int width = qMax(20, (area.width() - space * (columns - 1)) / columns);

	QVector<int> heights(columns, 0);
	for (QLayoutItem *item : m_items) {
		const QWidget *widget = item->widget();
		if (widget != nullptr && widget->property("wallHidden").toBool()) {
			continue;
		}
		const double ratio = m_wallShape > 0 ? m_wallShape : (widget != nullptr ? widget->property("wallRatio").toDouble() : 1.0);
		const int height = qRound(width * (ratio > 0 ? ratio : 1.0));

		int column = 0;
		for (int i = 1; i < columns; ++i) {
			if (heights[i] < heights[column]) {
				column = i;
			}
		}
		if (!testOnly) {
			item->setGeometry(QRect(area.x() + column * (width + space), area.y() + heights[column], width, height));
		}
		heights[column] += height + space;
	}

	int total = 0;
	for (int height : heights) {
		total = qMax(total, height - space);
	}
	return qMax(0, total) + margins.top() + margins.bottom();
}

int FixedSizeGridLayout::doLayout(QRect rect, bool testOnly) const
{
	if (m_wall > 0) {
		return doWallLayout(rect, testOnly);
	}

	const int fixedWidth = m_fixedWidth / parentWidget()->devicePixelRatio();

	int left, top, right, bottom;
	getContentsMargins(&left, &top, &right, &bottom);
	QRect effectiveRect = rect.adjusted(+left, +top, -right, -bottom);
	int x = effectiveRect.x();
	int y = effectiveRect.y();
	int w = effectiveRect.width();

	int lineHeight = 0;
	for (QLayoutItem *item : m_items) {
		int spaceX = widgetSpacing(horizontalSpacing(), item->widget(), Qt::Horizontal);
		int spaceY = widgetSpacing(verticalSpacing(), item->widget(), Qt::Vertical);

		const int nbElements = qMax(1, (w + spaceX) / (fixedWidth + spaceX));
		const int totalSpace = w - (fixedWidth * nbElements);
		spaceX = qMax(spaceX, totalSpace / qMax(1, nbElements - 1));

		int nextX = x + item->sizeHint().width() + spaceX;
		if (nextX - spaceX - 1 > effectiveRect.right() && lineHeight > 0) {
			x = effectiveRect.x();
			y = y + lineHeight + spaceY;
			nextX = x + item->sizeHint().width() + spaceX;
			lineHeight = 0;
		}

		if (!testOnly) {
			item->setGeometry(QRect(QPoint(x, y), item->sizeHint()));
		}

		x = nextX;
		lineHeight = qMax(lineHeight, item->sizeHint().height());
	}
	return y + lineHeight - rect.y() + bottom;
}

int FixedSizeGridLayout::smartSpacing(QStyle::PixelMetric pm) const
{
	QObject *parent = this->parent();
	if (parent == nullptr) {
		return -1;
	}

	if (parent->isWidgetType()) {
		auto *pw = dynamic_cast<QWidget*>(parent);
		if (pw != nullptr) {
			return pw->style()->pixelMetric(pm, nullptr, pw);
		}
	}

	return dynamic_cast<QLayout*>(parent)->spacing();
}

int FixedSizeGridLayout::widgetSpacing(int spacing, QWidget *widget, Qt::Orientation orientation) const
{
	if (spacing >= 0) {
		return spacing;
	}

	const QSizePolicy::ControlType controlType = widget->sizePolicy().controlType();
	return widget->style()->layoutSpacing(controlType, controlType, orientation);
}
