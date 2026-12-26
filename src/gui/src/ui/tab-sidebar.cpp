#include "ui/tab-sidebar.h"
#include <QGuiApplication>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include "shortcuts/shortcuts.h"
#include "tabs/favorites-tab.h"
#include "tabs/search-tab.h"
#include "ui/ui-colors.h"

enum TabRole { TabPointer = Qt::UserRole, TabSub, TabPicture, TabPictureKey, TabLocked };


class TabDelegate : public QStyledItemDelegate
{
	public:
		using QStyledItemDelegate::QStyledItemDelegate;

		static QRect closeRect(const QRect &row)
		{ return { row.right() - 30, row.center().y() - 11, 23, 23 }; }

		QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
		{
			Q_UNUSED(option)
			Q_UNUSED(index)
			return { 100, 56 };
		}

		void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
		{
			const UiColors &c = uiColors();
			const bool selected = option.state.testFlag(QStyle::State_Selected);
			const bool hover = option.state.testFlag(QStyle::State_MouseOver);
			const bool locked = index.data(TabLocked).toBool();
			const QRectF row = QRectF(option.rect).adjusted(1, 2, -1, -2);

			painter->save();
			painter->setRenderHint(QPainter::Antialiasing);
			painter->setRenderHint(QPainter::SmoothPixmapTransform);
			if (selected || hover) {
				painter->setPen(Qt::NoPen);
				painter->setBrush(selected ? c.tonal : c.surf2);
				painter->drawRoundedRect(row, 13, 13);
			}

			// Picture, or the first letter
			const QString title = index.data(Qt::DisplayRole).toString();
			const QRectF pic(row.left() + 7, row.center().y() - 19, 38, 38);
			const QPixmap pixmap = index.data(TabPicture).value<QPixmap>();
			QPainterPath clip;
			clip.addRoundedRect(pic, 10, 10);
			if (!pixmap.isNull()) {
				painter->save();
				painter->setClipPath(clip);
				painter->drawPixmap(pic.toRect(), pixmap);
				painter->restore();
			} else {
				int hue = 0;
				for (const QChar &ch : title) {
					hue = (hue * 31 + ch.unicode()) % 360;
				}
				const QColor color = QColor::fromHsv(hue, 120, c.dark ? 210 : 150);
				painter->fillPath(clip, mixColors(c.bg, color, c.dark ? 0.28 : 0.22));
				QFont letter = option.font;
				letter.setPixelSize(16);
				letter.setBold(true);
				painter->setFont(letter);
				painter->setPen(c.dark ? mixColors(color, Qt::white, 0.25) : color.darker(140));
				QString first = title.trimmed().left(1).toUpper();
				painter->drawText(pic, Qt::AlignCenter, first.isEmpty() ? "?" : first);
			}

			// Title and details
			const bool showClose = (hover || selected) && !locked;
			const qreal left = pic.right() + 9;
			const qreal right = row.right() - (showClose || locked ? 32 : 9);
			QFont font = option.font;
			font.setPixelSize(13);
			font.setBold(selected);
			painter->setFont(font);
			painter->setPen(selected ? c.onTonal : c.text);
			painter->drawText(QRectF(left, row.top() + 7, right - left, 18), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(font).elidedText(title, Qt::ElideRight, int(right - left)));
			font.setPixelSize(11);
			font.setBold(false);
			painter->setFont(font);
			painter->setPen(selected ? mixColors(c.onTonal, c.tonal, 0.25) : c.dim);
			painter->drawText(QRectF(left, row.top() + 26, right - left, 16), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(font).elidedText(index.data(TabSub).toString(), Qt::ElideRight, int(right - left)));

			const QRectF close = closeRect(option.rect);
			if (locked) {
				drawIcon69(*painter, "lock", close.adjusted(4, 4, -4, -4), selected ? c.onTonal : c.dim);
			} else if (showClose) {
				const QPoint mouse = option.widget != nullptr ? static_cast<const QAbstractItemView*>(option.widget)->viewport()->mapFromGlobal(QCursor::pos()) : QPoint(-1, -1);
				if (closeRect(option.rect).contains(mouse)) {
					painter->setPen(Qt::NoPen);
					painter->setBrush(selected ? c.tonalHover : c.outline2);
					painter->drawEllipse(close);
				}
				drawIcon69(*painter, "close", close.adjusted(5, 5, -5, -5), selected ? c.onTonal : c.text);
			}
			painter->restore();
		}
};


TabSidebar::TabSidebar(QTabWidget *tabs, QWidget *parent)
	: QWidget(parent), m_tabs(tabs)
{
	setObjectName("tabSidebar");
	setMinimumWidth(150);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 4, 4, 4);
	layout->setSpacing(6);

	auto *header = new QHBoxLayout();
	auto *title = new QLabel(tr("Tabs"), this);
	title->setObjectName("panelTitle");
	m_count = new QLabel(this);
	m_count->setObjectName("panelCount");
	auto *add = new QPushButton(icon69("plus"), QString(), this);
	add->setObjectName("sidebarAdd");
	add->setToolTip(tr("New tab"));
	add->setFocusPolicy(Qt::TabFocus);
	Shortcuts::bind(add, "newTab");
	connect(add, &QPushButton::clicked, this, &TabSidebar::newTab);
	header->addWidget(title);
	header->addWidget(m_count);
	header->addStretch(1);
	auto *more = new QPushButton(icon69("sort"), QString(), this);
	more->setObjectName("sidebarMore");
	more->setToolTip(tr("Sort and manage tabs"));
	more->setFocusPolicy(Qt::TabFocus);
	connect(more, &QPushButton::clicked, this, [this, more]() {
		QMenu menu(this);
		menu.addAction(menuIcon69("all"), tr("Tab manager..."), this, &TabSidebar::manage);
		menu.addSeparator();
		const QStringList sorts { tr("Sort A to Z"), tr("Sort by site"), tr("Most pictures first"), tr("Shuffle"), tr("Reverse") };
		for (int i = 0; i < sorts.count(); ++i) {
			menu.addAction(sorts[i], this, [this, i]() { emit sortTabs(i); });
		}
		menu.addSeparator();
		menu.addAction(menuIcon69("play"), tr("Random tab"), this, &TabSidebar::randomTab);
		menu.addAction(menuIcon69("close"), tr("Close duplicates"), this, &TabSidebar::closeDuplicates);
		menu.exec(more->mapToGlobal(QPoint(0, more->height() + 4)));
	});
	header->addWidget(more);
	header->addWidget(add);
	layout->addLayout(header);

	m_filter = new QLineEdit(this);
	m_filter->setObjectName("sidebarFilter");
	m_filter->setPlaceholderText(tr("Find a tab"));
	m_filter->setClearButtonEnabled(true);
	connect(m_filter, &QLineEdit::textChanged, this, &TabSidebar::applyFilter);
	layout->addWidget(m_filter);

	m_list = new QListWidget(this);
	m_list->setObjectName("tabList");
	m_list->setItemDelegate(new TabDelegate(m_list));
	m_list->setMouseTracking(true);
	m_list->viewport()->setMouseTracking(true);
	m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_list->setSelectionMode(QAbstractItemView::SingleSelection);
	m_list->setDragDropMode(QAbstractItemView::InternalMove);
	m_list->setDefaultDropAction(Qt::MoveAction);
	m_list->setUniformItemSizes(true);
	m_list->setFocusPolicy(Qt::TabFocus);
	m_list->viewport()->installEventFilter(this);
	layout->addWidget(m_list, 1);

	connect(m_list, &QListWidget::itemPressed, this, [this](QListWidgetItem *item) {
		SearchTab *tab = tabOf(item);
		// Not for the middle and right buttons; without a button it comes from the keyboard
		if (tab != nullptr && !(QGuiApplication::mouseButtons() & (Qt::RightButton | Qt::MiddleButton))) {
			m_tabs->setCurrentWidget(tab);
		}
	});
	connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
		SearchTab *tab = tabOf(item);
		if (tab != nullptr) {
			m_tabs->setCurrentWidget(tab);
		}
	});
	connect(m_list->model(), &QAbstractItemModel::rowsMoved, this, [this]() { QTimer::singleShot(0, this, &TabSidebar::applyOrder); });
	connect(m_list->model(), &QAbstractItemModel::rowsRemoved, this, [this]() {
		// an internal drag is an insertion followed by a removal on some systems
		if (!m_updating) {
			QTimer::singleShot(0, this, &TabSidebar::applyOrder);
		}
	});

	// Many tabs can change at the same time, so everything is refreshed once
	m_timer = new QTimer(this);
	m_timer->setSingleShot(true);
	m_timer->setInterval(30);
	connect(m_timer, &QTimer::timeout, this, &TabSidebar::refreshNow);
	connect(m_tabs, &QTabWidget::currentChanged, this, &TabSidebar::refresh);
	refresh();
}

void TabSidebar::addTab(SearchTab *tab)
{
	connect(tab, &SearchTab::titleChanged, this, &TabSidebar::refresh);
	connect(tab, &SearchTab::changed, this, &TabSidebar::refresh);
	connect(tab, &SearchTab::closed, this, &TabSidebar::refresh);
	connect(tab, &SearchTab::tagsChanged, this, &TabSidebar::refresh);
	connect(tab, &SearchTab::previewsChanged, this, &TabSidebar::refresh);
	connect(tab, &QObject::destroyed, this, [this](QObject *object) {
		// the pointer kept in the list must never be used again
		m_known.removeAll(static_cast<SearchTab*>(object));
		m_updating = true;
		for (int i = m_list->count() - 1; i >= 0; --i) {
			if (m_list->item(i)->data(TabPointer).value<quintptr>() == reinterpret_cast<quintptr>(static_cast<SearchTab*>(object))) {
				delete m_list->takeItem(i);
			}
		}
		m_updating = false;
		refresh();
	});
	refresh();
}

SearchTab *TabSidebar::tabOf(const QListWidgetItem *item) const
{
	return item == nullptr ? nullptr : reinterpret_cast<SearchTab*>(item->data(TabPointer).value<quintptr>());
}

void TabSidebar::refresh()
{
	if (!m_timer->isActive()) {
		m_timer->start();
	}
}

void TabSidebar::refreshNow()
{
	// never touch the list while a tab is being dragged
	if (QGuiApplication::mouseButtons().testFlag(Qt::LeftButton) && m_list->viewport()->rect().contains(m_list->viewport()->mapFromGlobal(QCursor::pos()))) {
		m_timer->start(120);
		return;
	}

	QList<SearchTab*> tabs;
	for (int i = 0; i < m_tabs->count(); ++i) {
		auto *tab = qobject_cast<SearchTab*>(m_tabs->widget(i));
		if (tab != nullptr && qobject_cast<FavoritesTab*>(tab) == nullptr) {
			tabs.append(tab);
		}
	}

	m_updating = true;
	if (tabs != m_known || m_list->count() != tabs.count()) {
		const int scroll = m_list->verticalScrollBar()->value();
		QHash<SearchTab*, QListWidgetItem*> old;
		while (m_list->count() > 0) {
			QListWidgetItem *item = m_list->takeItem(0);
			old.insert(tabOf(item), item);
		}
		for (SearchTab *tab : qAsConst(tabs)) {
			QListWidgetItem *item = old.take(tab);
			if (item == nullptr) {
				item = new QListWidgetItem();
				item->setData(TabPointer, QVariant::fromValue(reinterpret_cast<quintptr>(tab)));
			}
			m_list->addItem(item);
		}
		qDeleteAll(old);
		m_known = tabs;
		m_list->verticalScrollBar()->setValue(scroll);
	}

	QListWidgetItem *current = nullptr;
	for (int i = 0; i < tabs.count(); ++i) {
		QListWidgetItem *item = m_list->item(i);
		updateItem(item, tabs[i]);
		if (tabs[i] == m_tabs->currentWidget()) {
			current = item;
		}
	}
	if (current == nullptr) {
		m_list->clearSelection();
		m_list->setCurrentItem(nullptr);
	} else if (m_list->currentItem() != current || !current->isSelected()) {
		m_list->setCurrentItem(current);
		m_list->scrollToItem(current);
	}
	m_count->setText(QString::number(tabs.count()));
	m_updating = false;

	applyFilter();
}

void TabSidebar::updateItem(QListWidgetItem *item, SearchTab *tab)
{
	QString title = tab->windowTitle();
	title.replace("&&", "&").replace('_', ' ');
	if (title.isEmpty()) {
		title = tr("New tab");
	}
	const QString sites = tab->sitesLabel();
	const int total = tab->resultsTotal();
	QString count;
	if (total >= 100000) {
		count = QStringLiteral("%1k").arg(total / 1000);
	} else if (total >= 0) {
		count = QLocale().toString(total);
	}
	const QString sub = count.isEmpty() ? sites : count + QStringLiteral(" · ") + sites;
	auto set = [item](int role, const QVariant &value) {
		if (item->data(role) != value) {
			item->setData(role, value);
		}
	};
	set(Qt::DisplayRole, title);
	set(TabSub, sub);
	set(TabLocked, tab->isLocked());
	set(Qt::ToolTipRole, title + "\n" + (total >= 0 ? tr("%1 pictures").arg(QLocale().toString(total)) + "\n" : QString()) + sites);

	// keep the last picture while a new page loads
	const QPixmap picture = tab->tabPicture();
	if (!picture.isNull() && item->data(TabPictureKey).toLongLong() != picture.cacheKey()) {
		const int size = qRound(38 * devicePixelRatioF());
		const QPixmap scaled = picture.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
		item->setData(TabPicture, scaled.copy((scaled.width() - size) / 2, (scaled.height() - size) / 5, size, size));
		item->setData(TabPictureKey, picture.cacheKey());
	}
}

void TabSidebar::applyFilter()
{
	const QString search = m_filter->text().trimmed();
	for (int i = 0; i < m_list->count(); ++i) {
		QListWidgetItem *item = m_list->item(i);
		item->setHidden(!search.isEmpty() && !item->text().contains(search, Qt::CaseInsensitive));
	}
	m_list->setDragEnabled(search.isEmpty());
}

// After a drag, give the real tabs the same order
void TabSidebar::applyOrder()
{
	QList<SearchTab*> order;
	for (int i = 0; i < m_list->count(); ++i) {
		order.append(tabOf(m_list->item(i)));
	}
	if (order == m_known || order.count() != m_known.count()) {
		return;
	}

	QList<int> places;
	for (SearchTab *tab : qAsConst(m_known)) {
		places.append(m_tabs->indexOf(tab));
	}
	std::sort(places.begin(), places.end());
	for (int i = 0; i < order.count(); ++i) {
		const int from = m_tabs->indexOf(order[i]);
		if (from != places[i] && from >= 0) {
			m_tabs->tabBar()->moveTab(from, places[i]);
		}
	}
	m_known = order;
	emit moved();
	refresh();
}

void TabSidebar::changeEvent(QEvent *event)
{
	if (event->type() == QEvent::StyleChange) {
		auto *add = findChild<QPushButton*>("sidebarAdd");
		if (add != nullptr) {
			QTimer::singleShot(0, this, [this, add]() {
				add->setIcon(icon69("plus"));
				findChild<QPushButton*>("sidebarMore")->setIcon(icon69("sort"));
			});
		}
	}
	QWidget::changeEvent(event);
}

bool TabSidebar::eventFilter(QObject *object, QEvent *event)
{
	if (object != m_list->viewport()) {
		return QWidget::eventFilter(object, event);
	}

	if (event->type() == QEvent::MouseMove) {
		m_list->viewport()->update();
	} else if (event->type() == QEvent::MouseButtonPress) {
		auto *mouse = static_cast<QMouseEvent*>(event);
		QListWidgetItem *item = m_list->itemAt(mouse->pos());
		SearchTab *tab = tabOf(item);
		if (tab == nullptr) {
			return false;
		}
		const bool onClose = TabDelegate::closeRect(m_list->visualItemRect(item)).contains(mouse->pos());
		if (mouse->button() == Qt::MiddleButton || (mouse->button() == Qt::LeftButton && onClose)) {
			if (!tab->isLocked()) {
				tab->close();
			}
			return true;
		}
		if (mouse->button() == Qt::RightButton) {
			emit contextMenu(tab);
			return true;
		}
	} else if (event->type() == QEvent::MouseButtonDblClick) {
		auto *mouse = static_cast<QMouseEvent*>(event);
		if (m_list->itemAt(mouse->pos()) == nullptr && mouse->button() == Qt::LeftButton) {
			emit newTab();
			return true;
		}
	}
	return false;
}
