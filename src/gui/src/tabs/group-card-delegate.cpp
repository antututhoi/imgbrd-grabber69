#include "tabs/group-card-delegate.h"
#include <QPainter>
#include <QPainterPath>
#include "functions.h"
#include "models/image.h"
#include "models/site.h"
#include "ui/ui-colors.h"


GroupCardDelegate::GroupCardDelegate(QList<DownloadQueryGroup> *groups, QObject *parent)
	: QStyledItemDelegate(parent), m_groups(groups)
{}
GroupCardDelegate::GroupCardDelegate(QList<DownloadQueryImage> *images, QObject *parent)
	: QStyledItemDelegate(parent), m_images(images)
{}

QSize GroupCardDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
	Q_UNUSED(option)
	Q_UNUSED(index)
	return { 200, m_groups != nullptr ? 78 : 58 };
}

QWidget *GroupCardDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
	Q_UNUSED(parent)
	Q_UNUSED(option)
	Q_UNUSED(index)
	return nullptr;
}

void GroupCardDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
	const UiColors &c = uiColors();
	const int row = index.row();
	const bool selected = option.state.testFlag(QStyle::State_Selected);
	const bool hover = option.state.testFlag(QStyle::State_MouseOver);
	const QRectF card = QRectF(option.rect).adjusted(1, 3, -5, -3);

	painter->save();
	painter->setRenderHint(QPainter::Antialiasing);
	painter->setPen(selected ? QPen(c.accent, 1.6) : QPen(Qt::NoPen));
	painter->setBrush(selected ? c.tonal : (hover ? c.surf2 : c.surf));
	painter->drawRoundedRect(card.adjusted(0.8, 0.8, -0.8, -0.8), 14, 14);

	QString title, info;
	QPixmap thumb;
	int value = 0, total = 0;
	if (m_groups != nullptr && row < m_groups->count()) {
		const DownloadQueryGroup &group = m_groups->at(row);
		title = group.query.toString().replace('_', ' ');
		if (title.trimmed().isEmpty()) {
			title = tr("(every picture)");
		}
		value = group.progressVal;
		total = group.total;
		info = QStringLiteral("%1  ·  %2  ·  %3").arg(group.site->name(), total < 0 ? tr("all pictures") : tr("%n picture(s)", "", total), group.path);
	} else if (m_images != nullptr && row < m_images->count()) {
		const DownloadQueryImage &query = m_images->at(row);
		title = QString(query.image->tagsString().mid(0, 14).join(' ')).replace('_', ' ');
		title.prepend(QStringLiteral("#%1  ").arg(query.image->id()));
		info = QStringLiteral("%1  ·  %2").arg(query.site->name(), query.path);
		thumb = static_cast<const Image*>(query.image.data())->previewImage();
	}

	const qreal size = m_groups != nullptr ? 40 : 40;
	const QRectF pic(card.left() + 10, m_groups != nullptr ? card.top() + 9 : card.center().y() - size / 2, size, size);
	QPainterPath clip;
	clip.addRoundedRect(pic, 10, 10);
	const bool done = total > 0 && value >= total;
	painter->fillPath(clip, done ? QColor(63, 191, 115, 60) : c.outline);
	if (!thumb.isNull()) {
		painter->save();
		painter->setClipPath(clip);
		painter->setRenderHint(QPainter::SmoothPixmapTransform);
		const QSizeF scaled = QSizeF(thumb.size()).scaled(pic.size(), Qt::KeepAspectRatioByExpanding);
		painter->drawPixmap(QRectF(pic.center().x() - scaled.width() / 2, pic.top(), scaled.width(), scaled.height()), thumb, QRectF(thumb.rect()));
		painter->restore();
	} else {
		drawIcon69(*painter, m_groups != nullptr ? (done ? "check" : "stack") : "image", pic.adjusted(11, 11, -11, -11), done ? QColor("#3fbf73") : c.dim);
	}

	const qreal left = pic.right() + 12;
	const qreal right = card.right() - 14;
	QFont font = option.font;
	font.setPixelSize(12);
	painter->setFont(font);
	qreal titleRight = right;
	if (m_groups != nullptr && value > 0) {
		const QString count = total > 0 ? QStringLiteral("%1 / %2").arg(value).arg(total) : QString::number(value);
		painter->setPen(selected ? c.onTonal : c.dim);
		painter->drawText(QRectF(left, card.top() + 9, right - left, 18), Qt::AlignRight | Qt::AlignVCenter, count);
		titleRight -= QFontMetrics(font).horizontalAdvance(count) + 12;
	}
	painter->setPen(selected ? mixColors(c.onTonal, c.tonal, 0.25) : c.dim);
	const qreal second = card.top() + (m_groups != nullptr ? 29 : 28);
	painter->drawText(QRectF(left, second, right - left, 17), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(font).elidedText(info, Qt::ElideMiddle, int(right - left)));
	font.setPixelSize(13);
	font.setBold(true);
	painter->setFont(font);
	painter->setPen(selected ? c.onTonal : c.text);
	painter->drawText(QRectF(left, card.top() + (m_groups != nullptr ? 9 : 8), titleRight - left, 18), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(font).elidedText(title, Qt::ElideRight, int(titleRight - left)));

	if (m_groups != nullptr) {
		const QRectF bar(left, card.bottom() - 15, right - left, 5);
		painter->setPen(Qt::NoPen);
		painter->setBrush(selected ? c.tonalHover : c.outline);
		painter->drawRoundedRect(bar, 2.5, 2.5);
		if (value > 0 && total > 0) {
			painter->setBrush(done ? QColor("#3fbf73") : c.accent);
			painter->drawRoundedRect(QRectF(bar.topLeft(), QSizeF(qBound(5.0, bar.width() * value / total, bar.width()), 5)), 2.5, 2.5);
		}
	}
	painter->restore();
}
