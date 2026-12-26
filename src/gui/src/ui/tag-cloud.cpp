#include "ui/tag-cloud.h"
#include <QHash>
#include <QHelpEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include "extras69.h"
#include "models/profile.h"
#include "tags/tag-stylist.h"
#include "ui/ui-colors.h"
#include "utils/readable-color.h"

static const int CHIP_HEIGHT = 25;
static const int CHIP_SPACE = 5;
static const int MAX_CHIPS = 400;

// The style sheet can change the font of the widget at any time, so the size is always set here
static QFont chipFont(const QWidget *widget)
{
	QFont font = widget->font();
	font.setPixelSize(12);
	font.setBold(false);
	return font;
}


TagCloud::TagCloud(Profile *profile, QWidget *parent)
	: QWidget(parent), m_profile(profile)
{
	setMouseTracking(true);
	QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	policy.setHeightForWidth(true);
	setSizePolicy(policy);
}

void TagCloud::setTags(const QList<Tag> &tags, const QList<Tag> &knownTypes)
{
	// Many sites only give the tag types in the tag list of the page
	QHash<QString, TagType> types;
	for (const Tag &tag : knownTypes) {
		if (!tag.type().isUnknown()) {
			types.insert(tag.text(), tag.type());
		}
	}

	const QList<QPair<QString, QString>> order {
		{ "artists", tr("Artist") }, { "circles", tr("Circle") }, { "copyrights", tr("Series") }, { "characters", tr("Character") },
		{ "species", tr("Species") }, { "models", tr("Model") }, { "generals", tr("Tags") }, { "metas", tr("Info") }
	};
	TagStylist stylist(m_profile);
	QHash<QString, QColor> colors;
	for (const QString &key : TagStylist::styleKeys()) {
		colors.insert(key, stylist.color(key));
	}
	const QStringList special { "favorites", "keptForLater", "blacklisteds", "ignoreds" };

	QHash<QString, QList<Chip>> chips;
	int total = 0;
	for (Tag tag : tags) {
		if (tag.text().isEmpty() || ++total > MAX_CHIPS) {
			continue;
		}
		if (tag.type().isUnknown()) {
			tag.setType(types.contains(tag.text()) ? types[tag.text()] : Extras69::get(m_profile)->typeOf(tag));
		}

		// The group is always the real type, the colour can be a special one (favorites...)
		const QString name = tag.type().name();
		QString group = name + (name.endsWith('s') ? "" : "s");
		if (!TagStylist::styleKeys().contains(group) || special.contains(group)) {
			group = "generals";
		}
		const QString key = stylist.styleKey(tag);

		Chip chip;
		chip.tag = tag.text();
		chip.label = QString(tag.text()).replace('_', ' ');
		chip.count = tag.count() > 0 ? QLocale().toString(tag.count()) : QString();
		chip.marked = Extras69::get(m_profile)->markedTags().contains(tag.text());
		chip.color = colors.value(special.contains(key) ? key : group);
		chips[group].append(chip);
	}

	m_groups.clear();
	for (const auto &pair : order) {
		if (chips.contains(pair.first)) {
			Group group;
			group.title = pair.second;
			group.color = colors.value(pair.first);
			group.chips = chips[pair.first];
			m_groups.append(group);
		}
	}
	m_hover.clear();
	layoutChips(width(), m_groups);
	updateGeometry();
	update();
}

void TagCloud::setActive(const QStringList &active)
{
	m_active = active;
	update();
}

int TagCloud::layoutChips(int width, QList<Group> &groups) const
{
	width = qMax(60, width);
	const QFontMetrics fm(chipFont(this));
	int y = 0;
	for (Group &group : groups) {
		group.rect = QRect(0, y, width, 18);
		y += 22;
		int x = 0;
		for (Chip &chip : group.chips) {
			int w = fm.horizontalAdvance(chip.label) + 22 + (chip.marked ? 15 : 0);
			if (!chip.count.isEmpty()) {
				w += fm.horizontalAdvance(chip.count) + 7;
			}
			w = qMin(w, width);
			if (x > 0 && x + w > width) {
				x = 0;
				y += CHIP_HEIGHT + CHIP_SPACE;
			}
			chip.rect = QRect(x, y, w, CHIP_HEIGHT);
			x += w + CHIP_SPACE;
		}
		y += CHIP_HEIGHT + 12;
	}
	return y;
}

bool TagCloud::hasHeightForWidth() const
{ return true; }
int TagCloud::heightForWidth(int width) const
{
	QList<Group> groups = m_groups;
	return layoutChips(width, groups);
}
QSize TagCloud::sizeHint() const
{ return { 220, heightForWidth(qMax(120, width())) }; }
QList<QRect> TagCloud::chipRects() const
{
	QList<QRect> rects;
	for (const Group &group : m_groups) {
		for (const Chip &chip : group.chips) {
			rects.append(chip.rect);
		}
	}
	return rects;
}
QSize TagCloud::minimumSizeHint() const
{ return { 100, 20 }; }

void TagCloud::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	layoutChips(width(), m_groups);
}

const TagCloud::Chip *TagCloud::chipAt(const QPoint &pos) const
{
	for (const Group &group : m_groups) {
		for (const Chip &chip : group.chips) {
			if (chip.rect.contains(pos)) {
				return &chip;
			}
		}
	}
	return nullptr;
}

void TagCloud::paintEvent(QPaintEvent *event)
{
	const UiColors &c = uiColors();
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	const QFontMetrics fm(chipFont(this));
	const bool general = m_groups.count() == 1;

	for (const Group &group : m_groups) {
		if (group.rect.intersects(event->rect())) {
			QFont f = font();
			f.setPixelSize(11);
			f.setBold(true);
			painter.setFont(f);
			painter.setPen(general ? c.dim : readableColor(group.color, c.bg));
			painter.drawText(group.rect, Qt::AlignLeft | Qt::AlignVCenter, group.title);
		}
		painter.setFont(chipFont(this));

		for (const Chip &chip : group.chips) {
			if (!chip.rect.intersects(event->rect())) {
				continue;
			}
			const bool hover = chip.tag == m_hover;
			const bool active = m_active.contains(chip.tag);
			const QColor back = active ? c.tonal : mixColors(c.bg, chip.color, hover ? 0.32 : 0.15);
			painter.setPen(active ? QPen(c.accent, 1.2) : QPen(Qt::NoPen));
			painter.setBrush(back);
			painter.drawRoundedRect(QRectF(chip.rect).adjusted(0.6, 0.6, -0.6, -0.6), CHIP_HEIGHT / 2.0, CHIP_HEIGHT / 2.0);

			QRect text = chip.rect.adjusted(10, 0, -10, 0);
			if (chip.marked) {
				drawIcon69(painter, "starFull", QRectF(chip.rect.left() + 8, chip.rect.top() + 6, 12, 12), QColor("#ffc83d"));
				text.adjust(14, 0, 0, 0);
			}
			if (!chip.count.isEmpty()) {
				painter.setPen(mixColors(back, c.text, 0.6));
				painter.drawText(text, Qt::AlignRight | Qt::AlignVCenter, chip.count);
				text.adjust(0, 0, -fm.horizontalAdvance(chip.count) - 7, 0);
			}
			painter.setPen(active ? c.onTonal : readableColor(chip.color, back));
			painter.drawText(text, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(chip.label, Qt::ElideRight, text.width()));
		}
	}
}

bool TagCloud::event(QEvent *event)
{
	if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
		layoutChips(width(), m_groups);
		updateGeometry();
	}
	if (event->type() == QEvent::ToolTip) {
		auto *help = static_cast<QHelpEvent*>(event);
		const Chip *chip = chipAt(help->pos());
		if (chip != nullptr) {
			QToolTip::showText(help->globalPos(), chip->label + "\n" + tr("Click: search · Middle click: new tab · Right click: more"), this, chip->rect);
		} else {
			QToolTip::hideText();
		}
		return true;
	}
	return QWidget::event(event);
}

void TagCloud::mouseMoveEvent(QMouseEvent *event)
{
	const Chip *chip = chipAt(event->pos());
	const QString hover = chip != nullptr ? chip->tag : QString();
	if (hover != m_hover) {
		m_hover = hover;
		setCursor(hover.isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
		update();
	}
}

void TagCloud::leaveEvent(QEvent *event)
{
	Q_UNUSED(event)
	m_hover.clear();
	update();
}

void TagCloud::mousePressEvent(QMouseEvent *event)
{
	const Chip *chip = chipAt(event->pos());
	m_pressed = chip != nullptr ? chip->tag : QString();
}

void TagCloud::mouseReleaseEvent(QMouseEvent *event)
{
	const Chip *chip = chipAt(event->pos());
	if (chip == nullptr || chip->tag != m_pressed) {
		return;
	}
	// copy: the slots can change the tags
	const QString tag = chip->tag;
	if (event->button() == Qt::RightButton) {
		emit tagMenu(tag);
	} else if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && event->modifiers().testFlag(Qt::ControlModifier))) {
		emit tagNewTab(tag);
	} else if (event->button() == Qt::LeftButton) {
		emit tagClicked(tag);
	}
}
