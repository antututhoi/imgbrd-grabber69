#include "tabs/download-activity.h"
#include <QActionGroup>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QTreeView>
#include <QVBoxLayout>
#include "helpers.h"
#include "tabs/download-store.h"
#include "ui/ui-colors.h"


class DownloadDelegate : public QStyledItemDelegate
{
	public:
		using QStyledItemDelegate::QStyledItemDelegate;
		DownloadActivity::Mode mode = DownloadActivity::Cards;

		static QRect buttonRect(const QRect &row)
		{ return { row.right() - 44, row.top() + 19, 31, 31 }; }

		QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
		{
			switch (mode)
			{
				case DownloadActivity::Cards: return { 160, index.data(DownloadStore::AfterRole).toString().isEmpty() ? 70 : 88 };
				case DownloadActivity::Details: return { QStyledItemDelegate::sizeHint(option, index).width() + 12, 26 };
				case DownloadActivity::List: return { 160, 26 };
				case DownloadActivity::Tiles: return { 270, 68 };
				case DownloadActivity::MediumIcons: return { 116, 128 };
				case DownloadActivity::LargeIcons: return { 188, 208 };
			}
			return {};
		}

		void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
		{
			painter->save();
			painter->setRenderHint(QPainter::Antialiasing);
			painter->setRenderHint(QPainter::SmoothPixmapTransform);
			switch (mode)
			{
				case DownloadActivity::Cards: paintCard(painter, option, index); break;
				case DownloadActivity::Details: paintCell(painter, option, index); break;
				case DownloadActivity::List: paintRow(painter, option, index); break;
				case DownloadActivity::Tiles: paintTile(painter, option, index); break;
				default: paintIcon(painter, option, index); break;
			}
			painter->restore();
		}

	private:
		static QColor stateColor(int state)
		{
			switch (state)
			{
				case DownloadStore::Done: return QColor("#3fbf73");
				case DownloadStore::Failed: return QColor("#ff6b6b");
				case DownloadStore::Running: return uiColors().accent;
				default: return uiColors().dim;
			}
		}
		static QString stateIcon(int state)
		{
			switch (state)
			{
				case DownloadStore::Done:
				case DownloadStore::Exists: return "check";
				case DownloadStore::Failed: return "warning";
				case DownloadStore::Running: return "download";
				default: return "clock";
			}
		}

		static void background(QPainter *painter, const QStyleOptionViewItem &option, const QRectF &rect, qreal radius, bool card)
		{
			const UiColors &c = uiColors();
			const bool selected = option.state.testFlag(QStyle::State_Selected), hover = option.state.testFlag(QStyle::State_MouseOver);
			if (card || selected || hover) {
				painter->setPen(selected ? QPen(c.accent, 1.4) : QPen(Qt::NoPen));
				painter->setBrush(selected ? mixColors(c.surf, c.accent, 0.16) : (hover ? c.surf2 : c.surf));
				painter->drawRoundedRect(selected ? rect.adjusted(0.7, 0.7, -0.7, -0.7) : rect, radius, radius);
			}
		}

		// "whole": the complete picture, else a part which fills the square
		static QRectF picture(QPainter *painter, const QModelIndex &index, const QRectF &rect, qreal radius, bool whole)
		{
			const UiColors &c = uiColors();
			const QPixmap thumb = index.data(DownloadStore::ThumbRole).value<QPixmap>();
			QRectF place = rect;
			if (whole && !thumb.isNull()) {
				const QSizeF size = QSizeF(thumb.size()).scaled(rect.size(), Qt::KeepAspectRatio);
				place = QRectF(rect.center().x() - size.width() / 2, rect.bottom() - size.height(), size.width(), size.height());
			}
			QPainterPath clip;
			clip.addRoundedRect(place, radius, radius);
			painter->fillPath(clip, c.outline);
			if (thumb.isNull()) {
				const qreal space = rect.width() * 0.3;
				drawIcon69(*painter, "image", place.adjusted(space, space, -space, -space), c.dim2);
				return place;
			}
			painter->save();
			painter->setClipPath(clip);
			const QSizeF size = QSizeF(thumb.size()).scaled(place.size(), Qt::KeepAspectRatioByExpanding);
			painter->drawPixmap(QRectF(place.center().x() - size.width() / 2, place.top() - (size.height() - place.height()) / 4, size.width(), size.height()), thumb, QRectF(thumb.rect()));
			painter->restore();
			return place;
		}

		static void bar(QPainter *painter, const QModelIndex &index, const QRectF &rect)
		{
			const UiColors &c = uiColors();
			const qreal radius = rect.height() / 2;
			painter->setPen(Qt::NoPen);
			painter->setBrush(c.outline);
			painter->drawRoundedRect(rect, radius, radius);
			const double ratio = index.data(DownloadStore::RatioRole).toDouble();
			if (ratio > 0) {
				painter->setBrush(c.accent);
				painter->drawRoundedRect(QRectF(rect.topLeft(), QSizeF(qMax(rect.height(), rect.width() * ratio), rect.height())), radius, radius);
			}
		}

		static void line(QPainter *painter, const QStyleOptionViewItem &option, const QRectF &rect, const QString &text, const QColor &color, int pixels, bool bold, Qt::TextElideMode elide = Qt::ElideRight, Qt::Alignment align = Qt::AlignLeft)
		{
			QFont font = option.font;
			font.setPixelSize(pixels);
			font.setBold(bold);
			painter->setFont(font);
			painter->setPen(color);
			painter->drawText(rect, align | Qt::AlignVCenter | Qt::TextSingleLine, QFontMetrics(font).elidedText(text, elide, int(rect.width())));
		}

		static void paintCard(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index)
		{
			const UiColors &c = uiColors();
			const int state = index.data(DownloadStore::StateRole).toInt();
			const bool hover = option.state.testFlag(QStyle::State_MouseOver);
			const QRectF row = QRectF(option.rect).adjusted(1, 3, -5, -3);
			background(painter, option, row, 14, true);
			const QRectF pic(row.left() + 8, row.top() + 8, 48, 48);
			picture(painter, index, pic, 10, false);

			const qreal left = pic.right() + 12, width = row.right() - 50 - left;
			const QString after = index.data(DownloadStore::AfterRole).toString();
			line(painter, option, { left, row.top() + 9, width, 18 }, index.data(DownloadStore::TitleRole).toString(), c.text, 13, true);
			line(painter, option, { left, row.top() + 28, width, 17 }, index.data(DownloadStore::InfoRole).toString(), state == DownloadStore::Failed ? stateColor(state) : c.dim, 12, false);
			if (!after.isEmpty()) {
				line(painter, option, { left, row.top() + 46, width, 17 }, QStringLiteral("→  ") + after, stateColor(DownloadStore::Done), 12, false);
			}
			if (index.data(DownloadStore::BusyRole).toBool()) {
				bar(painter, index, { left, row.top() + 51, width, 5 });
			}

			const QRectF button = buttonRect(option.rect);
			const bool finished = state == DownloadStore::Done || state == DownloadStore::Exists;
			if ((hover && finished) || state == DownloadStore::Failed) {
				painter->setPen(Qt::NoPen);
				painter->setBrush(c.tonal);
				painter->drawEllipse(button);
				drawIcon69(*painter, finished ? "folder" : "retry", button.adjusted(7, 7, -7, -7), c.onTonal);
			} else {
				drawIcon69(*painter, stateIcon(state), button.adjusted(6, 6, -6, -6), stateColor(state));
			}
		}

		static void paintCell(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index)
		{
			const UiColors &c = uiColors();
			const bool selected = option.state.testFlag(QStyle::State_Selected);
			if (selected || option.state.testFlag(QStyle::State_MouseOver)) {
				painter->fillRect(option.rect, selected ? mixColors(c.bg, c.accent, 0.26) : c.surf2);
			}
			QRectF rect = QRectF(option.rect).adjusted(6, 0, -6, 0);
			const int state = index.data(DownloadStore::StateRole).toInt();
			QColor color = c.text;
			switch (index.column())
			{
				case DownloadStore::NameColumn:
					picture(painter, index, { rect.left(), rect.center().y() - 10, 20, 20 }, 4, false);
					rect.setLeft(rect.left() + 28);
					break;
				case DownloadStore::StatusColumn:
					if (index.data(DownloadStore::BusyRole).toBool()) {
						bar(painter, index, { rect.left(), rect.center().y() + 7, rect.width(), 3 });
						rect.adjust(0, -3, 0, -3);
					}
					color = stateColor(state);
					break;
				case DownloadStore::AfterColumn: color = stateColor(DownloadStore::Done); break;
				default: color = state == DownloadStore::Failed && index.column() == DownloadStore::DoneColumn ? stateColor(state) : c.dim; break;
			}
			line(painter, option, rect, index.data().toString(), color, 12, false, index.column() == DownloadStore::FolderColumn ? Qt::ElideMiddle : Qt::ElideRight);
		}

		static void paintRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index)
		{
			const QRectF row = QRectF(option.rect).adjusted(1, 1, -5, -1);
			background(painter, option, row, 6, false);
			picture(painter, index, { row.left() + 4, row.center().y() - 10, 20, 20 }, 4, false);
			const int state = index.data(DownloadStore::StateRole).toInt();
			const qreal width = qMin(110.0, row.width() * 0.4);
			line(painter, option, { row.left() + 32, row.top(), row.width() - width - 40, row.height() }, index.data(DownloadStore::FileRole).toString(), uiColors().text, 12, false);
			line(painter, option, { row.right() - width - 4, row.top(), width, row.height() }, index.data(DownloadStore::StatusRole).toString(), stateColor(state), 12, false, Qt::ElideRight, Qt::AlignRight);
			if (index.data(DownloadStore::BusyRole).toBool()) {
				bar(painter, index, { row.left() + 32, row.bottom() - 2, row.width() - 38, 2 });
			}
		}

		static void paintTile(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index)
		{
			const UiColors &c = uiColors();
			const QRectF row = QRectF(option.rect).adjusted(2, 2, -2, -2);
			background(painter, option, row, 10, false);
			const QRectF pic(row.left() + 6, row.center().y() - 26, 52, 52);
			picture(painter, index, pic, 8, false);
			const qreal left = pic.right() + 9, width = row.right() - 6 - left;
			const int state = index.data(DownloadStore::StateRole).toInt();
			const QString after = index.data(DownloadStore::AfterRole).toString(), before = index.data(DownloadStore::BeforeRole).toString();
			line(painter, option, { left, row.top() + 5, width, 17 }, index.data(DownloadStore::FileRole).toString(), c.text, 12, false);
			line(painter, option, { left, row.top() + 23, width, 16 }, before, c.dim, 11, false);
			if (index.data(DownloadStore::BusyRole).toBool()) {
				bar(painter, index, { left, row.top() + 48, width, 4 });
			} else {
				line(painter, option, { left, row.top() + 40, width, 16 }, after.isEmpty() ? index.data(DownloadStore::StatusRole).toString() : QStringLiteral("→ ") + after, stateColor(after.isEmpty() ? state : DownloadStore::Done), 11, false);
			}
		}

		void paintIcon(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
		{
			const UiColors &c = uiColors();
			const QRectF cell = QRectF(option.rect).adjusted(2, 2, -2, -2);
			background(painter, option, cell, 10, false);
			const qreal side = mode == DownloadActivity::LargeIcons ? 162 : 92;
			const QRectF pic(cell.center().x() - side / 2, cell.top() + 6, side, side);
			const QRectF place = picture(painter, index, pic, 6, true);
			const int state = index.data(DownloadStore::StateRole).toInt();
			const QRectF badge(place.right() - 18, place.bottom() - 18, 22, 22);
			painter->setPen(Qt::NoPen);
			painter->setBrush(c.bg);
			painter->drawEllipse(badge);
			drawIcon69(*painter, stateIcon(state), badge.adjusted(4, 4, -4, -4), stateColor(state));
			if (index.data(DownloadStore::BusyRole).toBool()) {
				bar(painter, index, { pic.left() + 4, pic.bottom() - 8, side - 28, 5 });
			}
			line(painter, option, { cell.left() + 5, pic.bottom() + 4, cell.width() - 10, cell.bottom() - pic.bottom() - 5 }, index.data(DownloadStore::FileRole).toString(), c.text, 12, false, Qt::ElideMiddle, Qt::AlignHCenter);
		}
};


DownloadActivity::DownloadActivity(QSettings *settings, DownloadStore *store, const QString &place, bool compact, QWidget *parent)
	: QWidget(parent), m_settings(settings), m_store(store), m_place(place), m_compact(compact)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(compact ? 5 : 8);

	auto *top = new QHBoxLayout();
	top->setSpacing(4);
	m_summary = new QLabel(this);
	m_summary->setObjectName("panelInfo");
	m_summary->setMinimumWidth(40);
	auto button = [this, top](const QString &text) {
		auto *button = new QPushButton(this);
		if (m_compact) {
			button->setObjectName("folderButton");
			button->setIconSize(QSize(16, 16));
		} else {
			button->setText(text);
		}
		button->setToolTip(text);
		button->setFocusPolicy(Qt::TabFocus);
		top->addWidget(button);
		return button;
	};
	top->addWidget(m_summary, 1);
	m_retry = button(tr("Retry failed"));
	m_clear = button(tr("Clear finished"));
	m_view = button(tr("View"));
	connect(m_retry, &QPushButton::clicked, store, &DownloadStore::retryAll);
	connect(m_clear, &QPushButton::clicked, store, &DownloadStore::clearFinished);
	auto *menu = new QMenu(m_view);
	auto *group = new QActionGroup(menu);
	const QList<QPair<QString, QString>> modes { { "queue", tr("Cards") }, { "log", tr("Details") }, { "sort", tr("List") }, { "stack", tr("Tiles") }, { "all", tr("Medium icons") }, { "image", tr("Large icons") } };
	for (int i = 0; i < modes.count(); ++i) {
		QAction *action = menu->addAction(menuIcon69(modes[i].first), modes[i].second, this, [this, i]() { setMode(static_cast<Mode>(i)); });
		action->setCheckable(true);
		group->addAction(action);
	}
	connect(menu, &QMenu::aboutToShow, this, [this, group]() { group->actions().at(m_mode)->setChecked(true); });
	m_view->setMenu(menu);
	layout->addLayout(top);

	// Everything together
	m_total = new QProgressBar(this);
	m_total->setObjectName("downloadsTotal");
	m_total->setTextVisible(false);
	m_total->setRange(0, 1000);
	layout->addWidget(m_total);

	m_empty = new QLabel(tr("Nothing downloaded yet. Click the arrow on a picture, or select several pictures."), this);
	m_empty->setObjectName("panelInfo");
	m_empty->setAlignment(Qt::AlignCenter);
	m_empty->setWordWrap(true);
	layout->addWidget(m_empty, 1);

	m_proxy = new QSortFilterProxyModel(this);
	m_proxy->setSourceModel(store);
	m_proxy->setSortRole(DownloadStore::SortRole);

	m_list = new QListView(this);
	m_list->setObjectName("cardList");
	m_list->setModel(m_proxy);
	m_list->setItemDelegate(new DownloadDelegate(m_list));
	m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_list->setResizeMode(QListView::Adjust);

	m_details = new QTreeView(this);
	m_details->setObjectName("downloadDetails");
	m_details->setModel(m_proxy);
	m_details->setSelectionModel(m_list->selectionModel());
	auto *delegate = new DownloadDelegate(m_details);
	delegate->mode = Details;
	m_details->setItemDelegate(delegate);
	m_details->setRootIsDecorated(false);
	m_details->setUniformRowHeights(true);
	m_details->setAllColumnsShowFocus(true);
	m_details->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_details->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
	QHeaderView *header = m_details->header();
	header->setSortIndicatorClearable(true);
	header->setSectionsMovable(true);
	header->setStretchLastSection(false);
	header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	const QList<int> widths { 210, 96, 236, 290, 210, 110, 240, 74 };
	for (int i = 0; i < widths.count(); ++i) {
		m_details->setColumnWidth(i, widths[i]);
	}
	m_details->sortByColumn(-1, Qt::AscendingOrder); // the newest first
	m_details->setSortingEnabled(true);
	header->restoreState(m_settings->value("Interface/downloadsHeader_" + m_place).toByteArray());
	auto save = [this, header]() { m_settings->setValue("Interface/downloadsHeader_" + m_place, header->saveState()); };
	connect(header, &QHeaderView::sectionResized, this, save);
	connect(header, &QHeaderView::sectionMoved, this, save);
	connect(header, &QHeaderView::sortIndicatorChanged, this, save);
	header->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(header, &QHeaderView::customContextMenuRequested, this, [this, header, save](const QPoint &pos) {
		auto *menu = new QMenu(this);
		menu->setAttribute(Qt::WA_DeleteOnClose);
		for (int i = 1; i < DownloadStore::ColumnCount; ++i) {
			QAction *action = menu->addAction(m_store->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString(), this, [header, save, i]() {
				header->setSectionHidden(i, !header->isSectionHidden(i));
				save();
			});
			action->setCheckable(true);
			action->setChecked(!header->isSectionHidden(i));
		}
		menu->popup(header->mapToGlobal(pos));
	});

	for (QAbstractItemView *view : { static_cast<QAbstractItemView*>(m_list), static_cast<QAbstractItemView*>(m_details) }) {
		view->setSelectionMode(QAbstractItemView::ExtendedSelection);
		view->setSelectionBehavior(QAbstractItemView::SelectRows);
		view->setEditTriggers(QAbstractItemView::NoEditTriggers);
		view->setFocusPolicy(Qt::TabFocus);
		view->setMouseTracking(true);
		view->viewport()->setMouseTracking(true);
		view->viewport()->installEventFilter(this);
		view->installEventFilter(this);
		layout->addWidget(view, 1);
	}

	connect(store, &DownloadStore::summaryChanged, this, &DownloadActivity::updateSummary);
	connect(m_proxy, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &first, const QModelIndex &last) {
		// A card gets a third line when the file was changed
		if (m_mode == Cards && isVisible()) {
			for (int row = first.row(); row <= last.row(); ++row) {
				const QModelIndex index = m_proxy->index(row, 0);
				if (m_list->visualRect(index).height() != m_list->sizeHintForIndex(index).height()) {
					m_list->doItemsLayout();
					return;
				}
			}
		}
	});
	updateIcons();
	setMode(static_cast<Mode>(qBound(0, m_settings->value("Interface/downloadsView_" + m_place, compact ? Cards : Details).toInt(), int(LargeIcons))));
	updateSummary();
}

QAbstractItemView *DownloadActivity::view() const
{ return m_mode == Details ? static_cast<QAbstractItemView*>(m_details) : m_list; }

void DownloadActivity::setMode(Mode mode)
{
	const bool focus = view()->hasFocus();
	m_mode = mode;
	m_settings->setValue("Interface/downloadsView_" + m_place, static_cast<int>(mode));
	const bool icons = mode == Tiles || mode == MediumIcons || mode == LargeIcons;
	static_cast<DownloadDelegate*>(m_list->itemDelegate())->mode = mode;
	m_list->setViewMode(icons ? QListView::IconMode : QListView::ListMode);
	m_list->setFlow(icons ? QListView::LeftToRight : QListView::TopToBottom);
	m_list->setWrapping(icons);
	m_list->setMovement(QListView::Static);
	m_list->setDragEnabled(false);
	m_list->setSelectionRectVisible(icons);
	m_list->doItemsLayout();
	updateSummary();
	if (focus) {
		view()->setFocus();
	}
}

void DownloadActivity::updateSummary()
{
	const bool empty = m_store->rowCount() == 0;
	m_empty->setVisible(empty);
	m_list->setVisible(!empty && m_mode != Details);
	m_details->setVisible(!empty && m_mode == Details);
	m_summary->setText(m_store->summary());
	m_summary->setToolTip(m_store->problems().isEmpty() ? m_store->summary() : m_store->problems());
	m_retry->setVisible(m_store->failedCount() > 0);
	m_clear->setVisible(m_store->hasFinished());
	const double ratio = m_store->totalRatio();
	m_total->setVisible(ratio >= 0);
	m_total->setValue(qRound(ratio * 1000));
}

void DownloadActivity::updateIcons()
{
	const QColor color = m_compact ? uiColors().dim : QColor();
	m_retry->setIcon(icon69("retry", color));
	m_clear->setIcon(icon69("trash", color));
	m_view->setIcon(icon69("all", color));
}

void DownloadActivity::changeEvent(QEvent *event)
{
	if (event->type() == QEvent::StyleChange) {
		QTimer::singleShot(0, this, &DownloadActivity::updateIcons);
	}
	QWidget::changeEvent(event);
}

QList<int> DownloadActivity::selected() const
{
	QList<int> ids;
	for (const QModelIndex &index : m_list->selectionModel()->selectedIndexes()) {
		const int id = index.data(DownloadStore::IdRole).toInt();
		if (!ids.contains(id)) {
			ids.append(id);
		}
	}
	return ids;
}

void DownloadActivity::contextMenu(const QPoint &global)
{
	const QList<int> ids = selected();
	if (ids.isEmpty()) {
		return;
	}
	const auto image = m_store->image(ids.first());
	const QString path = m_store->path(ids.first());
	bool convert = false, failed = false;
	for (int id : ids) {
		convert = convert || m_store->canConvert(id);
		failed = failed || m_store->state(id) == DownloadStore::Failed;
	}
	auto *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	if (ids.count() == 1) {
		menu->addAction(menuIcon69("image"), tr("Open the picture"), this, [this, image]() { emit openImage(image); });
		if (!path.isEmpty()) {
			menu->addAction(menuIcon69("folder"), tr("Show in its folder"), this, [path]() { showInGraphicalShell(path); });
		}
	}
	if (convert) {
		menu->addAction(menuIcon69("play"), tr("Convert to MP4"), this, [this, ids]() {
			for (int id : ids) {
				m_store->convert(id);
			}
		});
	}
	if (failed) {
		menu->addAction(menuIcon69("retry"), tr("Retry"), this, [this, ids]() {
			for (int id : ids) {
				m_store->retry(id);
			}
		});
	}
	menu->addAction(menuIcon69("close"), tr("Take away from this list"), this, [this, ids]() {
		for (int id : ids) {
			m_store->remove(id);
		}
	});
	menu->popup(global);
}

bool DownloadActivity::eventFilter(QObject *object, QEvent *event)
{
	QAbstractItemView *view = this->view();
	if (object == view->viewport() && (event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::MouseButtonDblClick || event->type() == QEvent::MouseButtonPress)) {
		auto *mouse = static_cast<QMouseEvent*>(event);
		const QModelIndex index = view->indexAt(mouse->pos());
		if (!index.isValid()) {
			return false;
		}
		const int id = index.data(DownloadStore::IdRole).toInt();
		const bool onButton = m_mode == Cards && mouse->button() == Qt::LeftButton && DownloadDelegate::buttonRect(view->visualRect(index)).contains(mouse->pos());
		if (event->type() == QEvent::MouseButtonDblClick) {
			if (!onButton && mouse->button() == Qt::LeftButton && !m_store->image(id).isNull()) {
				emit openImage(m_store->image(id));
			}
			return true;
		}
		if (onButton) {
			if (event->type() == QEvent::MouseButtonRelease) {
				if (m_store->state(id) == DownloadStore::Failed) {
					m_store->retry(id);
				} else if (!m_store->path(id).isEmpty()) {
					showInGraphicalShell(m_store->path(id));
				}
			}
			return true;
		}
		if (mouse->button() == Qt::RightButton && event->type() == QEvent::MouseButtonRelease) {
			if (!selected().contains(id)) {
				view->setCurrentIndex(index);
			}
			contextMenu(mouse->globalPosition().toPoint());
			return true;
		}
	}
	if (object == view && event->type() == QEvent::KeyPress) {
		const int key = static_cast<QKeyEvent*>(event)->key();
		const QList<int> ids = selected();
		if ((key == Qt::Key_Return || key == Qt::Key_Enter) && !ids.isEmpty()) {
			emit openImage(m_store->image(ids.first()));
			return true;
		}
		if (key == Qt::Key_Delete) {
			for (int id : ids) {
				m_store->remove(id);
			}
			return true;
		}
		if (key == Qt::Key_Menu && view->currentIndex().isValid()) {
			contextMenu(view->viewport()->mapToGlobal(view->visualRect(view->currentIndex()).center()));
			return true;
		}
	}
	return QWidget::eventFilter(object, event);
}
