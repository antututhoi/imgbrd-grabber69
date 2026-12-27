#include "docks/folder-panel.h"
#include <QApplication>
#include <QClipboard>
#include <QCollator>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <algorithm>
#include <functional>
#include "image-actions.h"
#include "shortcuts/shortcuts.h"
#include "ui/ui-colors.h"


static const char *PINNED = "Extras/pinnedFolders";

#ifdef Q_OS_WIN
	static const Qt::CaseSensitivity PATH_CASE = Qt::CaseInsensitive;
#else
	static const Qt::CaseSensitivity PATH_CASE = Qt::CaseSensitive;
#endif

static QString clean(const QString &path)
{ return path.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(path)); }


// The style draws the selection once for every level of the tree, which looks like columns. So the lines are drawn here.
class FolderTree : public QTreeWidget
{
	public:
		using QTreeWidget::QTreeWidget;
		std::function<bool(const QTreeWidgetItem*)> onPath; // this folder is the destination, or has it inside

		static QColor pathColor()
		{
			const UiColors &c = uiColors();
			const bool light = c.surf.lightness() > c.text.lightness(); // a mix with white would be hard to read
			return light ? mixColors(c.accent, c.text, 0.35) : mixColors(c.surf, c.accent, 0.68);
		}

	protected:
		void drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const override
		{
			const QTreeWidgetItem *item = itemFromIndex(index);
			if (item == nullptr || onPath == nullptr) {
				return;
			}
			const UiColors &c = uiColors();
			const QColor normal = mixColors(c.surf, c.text, 0.26), marked = pathColor();
			const qreal step = indentation();
			const qreal top = rect.top(), bottom = rect.bottom() + 1, middle = qRound((top + bottom) / 2.0) + 0.5;
			const qreal gap = 6.5; // room for the arrow
			painter->save();
			painter->fillRect(rect, c.surf); // only the name is highlighted
			auto line = [painter, &normal, &marked](qreal x1, qreal y1, qreal x2, qreal y2, bool path) {
				painter->setPen(QPen(path ? marked : normal, path ? 1.6 : 1.0));
				painter->drawLine(QPointF(x1, y1), QPointF(x2, y2));
			};

			// From the folder itself to the root: every level has one column
			const bool arrow = item->childCount() > 0 || item->childIndicatorPolicy() == QTreeWidgetItem::ShowIndicator;
			const qreal own = rect.right() + 1 - step / 2.0;
			qreal x = own - step;
			for (const QTreeWidgetItem *at = item; at->parent() != nullptr; at = at->parent(), x -= step) {
				const QTreeWidgetItem *parent = at->parent();
				const int row = parent->indexOfChild(const_cast<QTreeWidgetItem*>(at));
				const bool last = row == parent->childCount() - 1;
				int target = -1; // the child which leads to the destination
				if (onPath(parent)) {
					for (int i = 0; i < parent->childCount() && target < 0; ++i) {
						target = onPath(parent->child(i)) ? i : -1;
					}
				}
				const qreal px = qRound(x) + 0.5;
				if (at == item) {
					if (!last) {
						line(px, middle, px, bottom, target > row);
					}
					line(px, top, px, middle, target >= row);
					line(px, middle, arrow ? own - gap : own + step / 2.0 - 1, middle, target == row);
				} else if (!last) {
					line(px, top, px, bottom, target > row);
				}
			}
			const bool path = onPath(item);
			if (item->isExpanded() && item->childCount() > 0) {
				bool inside = false;
				for (int i = 0; i < item->childCount() && path && !inside; ++i) {
					inside = onPath(item->child(i));
				}
				line(qRound(own) + 0.5, middle + gap, qRound(own) + 0.5, bottom, inside);
			}
			if (arrow) {
				// Closed: quiet, to the right. Open: bright, down
				painter->setRenderHint(QPainter::Antialiasing);
				QPainterPath shape;
				if (item->isExpanded()) {
					shape.moveTo(own - 4.2, middle - 2.2);
					shape.lineTo(own, middle + 2.4);
					shape.lineTo(own + 4.2, middle - 2.2);
				} else {
					shape.moveTo(own - 2, middle - 4.2);
					shape.lineTo(own + 2.4, middle);
					shape.lineTo(own - 2, middle + 4.2);
				}
				painter->setPen(QPen(path ? marked : (item->isExpanded() ? c.text : c.dim), item->isExpanded() ? 2.1 : 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
				painter->drawPath(shape);
			}
			painter->restore();
		}
};


FolderPanel::FolderPanel(QSettings *settings, QWidget *parent)
	: QWidget(parent), m_settings(settings)
{
	setObjectName("folderPanel");
	setMinimumSize(150, 70);

	// Title, also used to move the panel
	m_header = new QWidget(parent);
	m_header->setObjectName("folderHeader");
	auto *top = new QHBoxLayout(m_header);
	top->setContentsMargins(8, 2, 4, 2);
	top->setSpacing(2);
	auto *title = new QLabel(tr("Folders"), m_header);
	title->setObjectName("folderTitle");
	top->addWidget(title, 1);
	auto addButton = [&](const QString &icon, const QString &text) {
		auto *button = new QPushButton(m_header);
		button->setObjectName("folderButton");
		button->setProperty("icon69", icon);
		button->setToolTip(text);
		button->setIconSize(QSize(16, 16));
		button->setFocusPolicy(Qt::TabFocus);
		top->addWidget(button);
		return button;
	};
	m_new = addButton("folderPlus", tr("New folder here"));
	m_pin = addButton("pin", tr("Keep this folder at the top"));
	m_refresh = addButton("retry", tr("Read the folders again"));
	auto *closeButton = addButton("close", tr("Hide the folders"));
	Shortcuts::bind(closeButton, "panelFolders");
	connect(closeButton, &QPushButton::clicked, this, &FolderPanel::closeAsked);
	connect(m_new, &QPushButton::clicked, this, [this]() { createFolder(m_tree->currentItem()); });
	connect(m_pin, &QPushButton::clicked, this, [this]() {
		const QTreeWidgetItem *item = m_tree->currentItem();
		const QString path = item != nullptr ? item->data(0, PathRole).toString() : QString();
		togglePin(!path.isEmpty() ? path : m_current);
	});
	connect(m_refresh, &QPushButton::clicked, this, &FolderPanel::refresh);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	m_tree = new FolderTree(this);
	m_tree->onPath = [this](const QTreeWidgetItem *item) {
		const QString path = item->data(0, PathRole).toString();
		if (m_current.isEmpty()) {
			return false;
		}
		if (path.isEmpty()) {
			return item == m_computer && itemOf(m_current) != nullptr;
		}
		return path.compare(m_current, PATH_CASE) == 0 || m_current.startsWith(path.endsWith('/') ? path : path + "/", PATH_CASE);
	};
	m_tree->setObjectName("folderTree");
	m_tree->setHeaderHidden(true);
	m_tree->header()->setStretchLastSection(false);
	m_tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents); // long names can be scrolled to
	m_tree->setIndentation(16);
	m_tree->setIconSize(QSize(16, 16));
	m_tree->setUniformRowHeights(true);
	m_tree->setExpandsOnDoubleClick(false);
	m_tree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_tree->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_tree->setFocusPolicy(Qt::TabFocus);
	m_tree->installEventFilter(this);
	layout->addWidget(m_tree);

	m_revealTimer = new QTimer(this);
	m_revealTimer->setSingleShot(true);
	m_revealTimer->setInterval(300);
	connect(m_revealTimer, &QTimer::timeout, this, &FolderPanel::reveal);

	m_pinned = addItem(nullptr, 0, QString(), tr("Pinned"), Section);
	m_recent = addItem(nullptr, 1, QString(), tr("Recent"), Section);
	m_computer = addItem(nullptr, 2, QString(), tr("This computer"), Section);
	m_computer->setExpanded(true);
	m_pinned->setExpanded(true);
	m_recent->setExpanded(m_settings->value("Extras/recentOpen", false).toBool());

	connect(m_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *item) {
		if (item == m_recent) {
			m_settings->setValue("Extras/recentOpen", true);
		}
		updateLook(item);
		load(item);
	});
	connect(m_tree, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem *item) {
		if (item == m_recent) {
			m_settings->setValue("Extras/recentOpen", false);
		}
		updateLook(item);
	});
	connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) {
		if (item->data(0, KindRole).toInt() == Section) {
			item->setExpanded(!item->isExpanded());
		} else {
			choose(item);
		}
	});
	connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &FolderPanel::menu);
	updateIcons();
}

QWidget *FolderPanel::header() const
{ return m_header; }

// Nothing is read until the panel is really shown
void FolderPanel::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	if (!m_ready) {
		m_ready = true;
		fillShortcuts();
		fillDrives();
	}
}

void FolderPanel::focusTree()
{
	m_tree->setFocus(Qt::ShortcutFocusReason);
	if (m_tree->currentItem() == nullptr) {
		QTreeWidgetItem *item = itemOf(m_current);
		m_tree->setCurrentItem(item != nullptr ? item : m_tree->topLevelItem(0));
	}
}

bool FolderPanel::same(const QString &a, const QString &b)
{ return clean(a).compare(clean(b), PATH_CASE) == 0; }


QTreeWidgetItem *FolderPanel::addItem(QTreeWidgetItem *parent, int index, const QString &path, const QString &text, Kind kind)
{
	auto *item = new QTreeWidgetItem({ text });
	item->setData(0, PathRole, path);
	item->setData(0, KindRole, kind);
	if (!path.isEmpty()) {
		item->setToolTip(0, QDir::toNativeSeparators(path));
	}
	// Pinned and recent folders can be opened too
	item->setChildIndicatorPolicy(kind == Section ? QTreeWidgetItem::DontShowIndicatorWhenChildless : QTreeWidgetItem::ShowIndicator);
	if (parent == nullptr) {
		m_tree->insertTopLevelItem(index, item);
	} else {
		parent->insertChild(index, item);
	}
	const UiColors &c = uiColors();
	if (kind == Section) {
		QFont font = m_tree->font();
		font.setBold(true);
		item->setFont(0, font);
		item->setForeground(0, c.dim);
	} else {
		item->setIcon(0, icon69(kind == Drive ? "drive" : "folder", c.dim));
	}
	return item;
}

void FolderPanel::fillShortcuts()
{
	auto fill = [this](QTreeWidgetItem *section, const QStringList &folders) {
		// Only when something changed, else open folders would be closed again
		QStringList now;
		for (int i = 0; i < section->childCount(); ++i) {
			now.append(section->child(i)->data(0, PathRole).toString());
		}
		if (now != folders) {
			qDeleteAll(section->takeChildren());
			for (const QString &folder : folders) {
				const QString name = QFileInfo(folder).fileName();
				addItem(section, section->childCount(), folder, name.isEmpty() ? QDir::toNativeSeparators(folder) : name, Shortcut);
			}
		}
		section->setHidden(folders.isEmpty());
	};
	QStringList pinned, recent;
	for (const QString &folder : m_settings->value(PINNED).toStringList()) {
		if (!folder.isEmpty()) {
			pinned.append(clean(folder));
		}
	}
	// Not ImageActions::recentFolders(): it asks the disk if the folder exists, which can be slow
	for (const QString &folder : m_settings->value("Extras/recentFolders").toStringList()) {
		if (!folder.isEmpty()) {
			recent.append(clean(folder));
		}
	}
	fill(m_pinned, pinned);
	fill(m_recent, recent);
	updateMarks();
}

void FolderPanel::fillDrives()
{
	// Folders which are used all the time, then the drives
	if (m_computer->childCount() == 0) {
		const QList<QPair<QStandardPaths::StandardLocation, QString>> places {
			{ QStandardPaths::PicturesLocation, tr("Pictures") }, { QStandardPaths::DownloadLocation, tr("Downloads") }, { QStandardPaths::DesktopLocation, tr("Desktop") },
		};
		for (const auto &place : places) {
			const QString path = clean(QStandardPaths::writableLocation(place.first));
			if (!path.isEmpty() && path != clean(QDir::homePath())) {
				addItem(m_computer, m_computer->childCount(), path, place.second, Shortcut);
			}
		}
	}

	QStringList drives;
	for (const QFileInfo &info : QDir::drives()) {
		drives.append(clean(info.absoluteFilePath()));
	}
	for (int i = m_computer->childCount() - 1; i >= 0; --i) {
		QTreeWidgetItem *item = m_computer->child(i);
		if (item->data(0, KindRole).toInt() == Drive && !drives.removeOne(item->data(0, PathRole).toString())) {
			delete item; // not there anymore
		}
	}
	for (const QString &path : qAsConst(drives)) {
		// In the order of the letters
		int index = m_computer->childCount();
		while (index > 0 && m_computer->child(index - 1)->data(0, KindRole).toInt() == Drive && m_computer->child(index - 1)->data(0, PathRole).toString() > path) {
			--index;
		}
		QString letter = QDir::toNativeSeparators(path);
		if (letter.length() == 3) {
			letter.chop(1); // "C:" and not "C:\"
		}
		addItem(m_computer, index, path, letter, Drive);

		// The name of the drive, which can take a long time for a network drive
		auto *watcher = new QFutureWatcher<QString>(this);
		connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, path, letter]() {
			watcher->deleteLater();
			for (int i = 0; i < m_computer->childCount(); ++i) {
				QTreeWidgetItem *item = m_computer->child(i);
				if (item->data(0, PathRole).toString() == path && !watcher->result().isEmpty()) {
					item->setText(0, QStringLiteral("%1  %2").arg(letter, watcher->result()));
				}
			}
		});
		watcher->setFuture(QtConcurrent::run([path]() { return QStorageInfo(path).name(); }));
	}
	reveal();
}

// Reads the folders inside this one, in the background
void FolderPanel::load(QTreeWidgetItem *item)
{
	const QString path = item->data(0, PathRole).toString();
	if (path.isEmpty()) {
		return;
	}
	typedef QPair<bool, QStringList> Result;
	auto *watcher = new QFutureWatcher<Result>(this);
	connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, path]() {
		watcher->deleteLater();
		// The item can be gone since then, and the same folder can be there twice (pinned)
		QList<QTreeWidgetItem*> items;
		for (QTreeWidgetItemIterator it(m_tree); *it != nullptr; ++it) {
			if ((*it)->data(0, PathRole).toString() == path && (*it)->isExpanded()) {
				items.append(*it);
			}
		}
		for (QTreeWidgetItem *found : qAsConst(items)) {
			loaded(found, watcher->result().second, watcher->result().first);
		}
	});
	watcher->setFuture(QtConcurrent::run([path]() {
		const QDir dir(path);
		QStringList names = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
		QCollator collator;
		collator.setNumericMode(true);
		collator.setCaseSensitivity(Qt::CaseInsensitive);
		std::sort(names.begin(), names.end(), [&collator](const QString &a, const QString &b) { return collator.compare(a, b) < 0; });
		return Result(dir.exists(), names);
	}));
}

// Only the differences, so open folders stay open
void FolderPanel::loaded(QTreeWidgetItem *item, const QStringList &names, bool exists)
{
	const QString path = item->data(0, PathRole).toString();
	item->setData(0, LoadedRole, true);
	item->setChildIndicatorPolicy(names.isEmpty() ? QTreeWidgetItem::DontShowIndicator : QTreeWidgetItem::ShowIndicator);
	item->setDisabled(!exists);
	QStringList known;
	for (int i = item->childCount() - 1; i >= 0; --i) {
		const QString name = item->child(i)->text(0);
		if (names.contains(name)) {
			known.append(name);
		} else {
			delete item->child(i);
		}
	}
	for (int i = 0; i < names.count(); ++i) {
		if (!known.contains(names[i])) {
			addItem(item, i, path + (path.endsWith('/') ? "" : "/") + names[i], names[i], Folder);
		}
	}
	updateMarks();
	reveal();
}

QTreeWidgetItem *FolderPanel::itemOf(const QString &path) const
{
	const QString wanted = clean(path);
	for (int i = 0; i < m_computer->childCount(); ++i) {
		QTreeWidgetItem *item = m_computer->child(i);
		if (item->data(0, KindRole).toInt() != Drive) {
			continue;
		}
		while (item != nullptr) {
			const QString own = item->data(0, PathRole).toString();
			if (own.compare(wanted, PATH_CASE) == 0) {
				return item;
			}
			const QString start = own.endsWith('/') ? own : own + "/";
			if (!wanted.startsWith(start, PATH_CASE)) {
				break;
			}
			QTreeWidgetItem *next = nullptr;
			for (int j = 0; j < item->childCount() && next == nullptr; ++j) {
				const QString child = item->child(j)->data(0, PathRole).toString();
				if (wanted.compare(child, PATH_CASE) == 0 || wanted.startsWith(child + "/", PATH_CASE)) {
					next = item->child(j);
				}
			}
			item = next;
		}
	}
	return nullptr;
}

// Opens the tree down to the wanted folder, one level after the other
void FolderPanel::reveal()
{
	if (m_wanted.isEmpty()) {
		return;
	}
	QString path = m_wanted;
	QTreeWidgetItem *item = itemOf(path);
	const bool found = item != nullptr;
	while (item == nullptr) {
		const int slash = path.lastIndexOf('/');
		if (slash < 0 || path.endsWith('/')) {
			break;
		}
		path = slash == 0 || path.at(slash - 1) == ':' ? path.left(slash + 1) : path.left(slash);
		item = itemOf(path);
	}
	if (item == nullptr) {
		m_wanted.clear();
		return;
	}
	if (!found && item->data(0, LoadedRole).toBool() && m_readAgain != path) {
		// Made after this folder was read
		m_readAgain = path;
		if (item->isExpanded()) {
			load(item);
		} else {
			item->setExpanded(true);
		}
		return;
	}
	if (!found && !item->data(0, LoadedRole).toBool()) {
		if (!item->isExpanded()) {
			item->setExpanded(true); // loads it, and comes back here
		}
		return;
	}
	// There, or as near as possible when the folder does not exist
	m_wanted.clear();
	for (QTreeWidgetItem *parent = item->parent(); parent != nullptr; parent = parent->parent()) {
		parent->setExpanded(true);
	}
	m_tree->setCurrentItem(item);
	m_tree->scrollToItem(item, QAbstractItemView::PositionAtCenter);
	m_tree->horizontalScrollBar()->setValue(qMax(0, m_tree->visualItemRect(item).left() + m_tree->horizontalScrollBar()->value() - 40));
}

void FolderPanel::setCurrent(const QString &folder)
{
	const QString path = clean(folder);
	const bool changed = !same(path, m_current);
	m_current = path;
	if (changed) {
		m_wanted = path;
		m_readAgain.clear();
		if (m_ready) {
			m_revealTimer->start(); // not for every letter which is typed
		}
	}
	if (m_ready) {
		fillShortcuts();
	}
}

void FolderPanel::folderUsed()
{
	if (m_ready && !m_current.isEmpty() && m_wanted.isEmpty() && itemOf(m_current) == nullptr) {
		m_wanted = m_current;
		m_readAgain.clear();
		reveal();
		updateMarks();
	}
}

void FolderPanel::choose(QTreeWidgetItem *item)
{
	const QString path = item->data(0, PathRole).toString();
	if (path.isEmpty() || item->isDisabled()) {
		return;
	}
	m_current = path;
	ImageActions::rememberFolder(m_settings, path);
	emit folderChosen(QDir::toNativeSeparators(path));
	// Not now: the list of the recent folders can hold the item which was just clicked
	QTimer::singleShot(0, this, &FolderPanel::fillShortcuts);
}

// The destination is easy to see, and so is the way to it
void FolderPanel::updateMarks()
{
	for (QTreeWidgetItemIterator it(m_tree); *it != nullptr; ++it) {
		updateLook(*it);
	}
	m_tree->viewport()->update();
}

void FolderPanel::updateLook(QTreeWidgetItem *item)
{
	const int kind = item->data(0, KindRole).toInt();
	if (kind == Section) {
		return;
	}
	const UiColors &c = uiColors();
	const bool destination = !m_current.isEmpty() && item->data(0, PathRole).toString().compare(m_current, PATH_CASE) == 0;
	const bool path = m_tree->onPath(item);
	const QString icon = destination ? "download" : (kind == Drive ? "drive" : (item->isExpanded() ? "folderOpen" : "folder"));
	const QString look = icon + (destination ? "2" : (path ? "1" : "0"));
	if (item->data(0, LookRole).toString() == look) {
		return;
	}
	item->setData(0, LookRole, look);
	QFont font = m_tree->font();
	font.setBold(destination);
	item->setFont(0, font);
	const QColor color = destination ? c.accent : FolderTree::pathColor();
	item->setForeground(0, path ? QBrush(color) : QBrush());
	item->setIcon(0, icon69(icon, path ? color : (item->isExpanded() ? c.text : c.dim)));
}

void FolderPanel::refresh()
{
	fillShortcuts();
	fillDrives();
	QStringList done;
	for (QTreeWidgetItemIterator it(m_tree); *it != nullptr; ++it) {
		const QString path = (*it)->data(0, PathRole).toString();
		if ((*it)->isExpanded() && !path.isEmpty() && !done.contains(path)) {
			done.append(path);
			load(*it);
		}
	}
}

void FolderPanel::togglePin(const QString &folder)
{
	if (folder.isEmpty()) {
		return;
	}
	QStringList pinned = m_settings->value(PINNED).toStringList();
	bool removed = false;
	for (int i = pinned.count() - 1; i >= 0; --i) {
		if (pinned[i].isEmpty() || same(pinned[i], folder)) {
			removed = removed || !pinned[i].isEmpty();
			pinned.removeAt(i);
		}
	}
	if (!removed) {
		pinned.append(clean(folder));
	}
	m_settings->setValue(PINNED, pinned.isEmpty() ? QStringList { QString() } : pinned);
	m_pinned->setExpanded(true);
	QTimer::singleShot(0, this, &FolderPanel::fillShortcuts);
}

void FolderPanel::createFolder(QTreeWidgetItem *item)
{
	const QString chosen = item != nullptr ? item->data(0, PathRole).toString() : QString();
	const QString parent = !chosen.isEmpty() ? chosen : m_current;
	if (parent.isEmpty()) {
		return;
	}
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("New folder"), tr("New folder in %1").arg(QDir::toNativeSeparators(parent)), QLineEdit::Normal, QString(), &ok).trimmed();
	if (!ok || name.isEmpty()) {
		return;
	}
	const QString path = clean(parent + "/" + name);
	if (!QDir().mkpath(path)) {
		QMessageBox::warning(this, tr("New folder"), tr("This folder could not be made. The name can't have these signs: < > : \" | ? *"));
		return;
	}
	QTreeWidgetItem *place = itemOf(parent);
	if (place != nullptr) {
		place->setData(0, LoadedRole, false);
		if (place->isExpanded()) {
			load(place);
		}
	}
	m_current = path;
	m_wanted = path;
	ImageActions::rememberFolder(m_settings, path);
	emit folderChosen(QDir::toNativeSeparators(path));
	QTimer::singleShot(0, this, [this]() {
		fillShortcuts();
		reveal();
	});
}

void FolderPanel::menu(const QPoint &pos)
{
	QTreeWidgetItem *item = m_tree->itemAt(pos);
	const QString path = item != nullptr ? item->data(0, PathRole).toString() : QString();
	if (path.isEmpty()) {
		return;
	}
	bool pinned = false;
	for (const QString &folder : m_settings->value(PINNED).toStringList()) {
		pinned = pinned || (!folder.isEmpty() && same(folder, path));
	}
	auto *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->addAction(menuIcon69("download"), tr("Save the pictures here"), this, [this, path]() {
		m_current = path;
		ImageActions::rememberFolder(m_settings, path);
		emit folderChosen(QDir::toNativeSeparators(path));
		QTimer::singleShot(0, this, &FolderPanel::fillShortcuts);
	});
	menu->addAction(menuIcon69("folderPlus"), tr("New folder inside..."), this, [this, path]() {
		QTreeWidgetItem *found = nullptr;
		for (QTreeWidgetItemIterator it(m_tree); *it != nullptr && found == nullptr; ++it) {
			found = (*it)->data(0, PathRole).toString() == path ? *it : nullptr;
		}
		createFolder(found);
	});
	menu->addAction(menuIcon69("pin"), pinned ? tr("Take away from the top") : tr("Keep at the top"), this, [this, path]() { togglePin(path); });
	menu->addSeparator();
	menu->addAction(menuIcon69("folder"), tr("Open in the file explorer"), this, [path]() { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); });
	menu->addAction(menuIcon69("copy"), tr("Copy the path"), this, [path]() { QApplication::clipboard()->setText(QDir::toNativeSeparators(path)); });
	menu->popup(m_tree->viewport()->mapToGlobal(pos));
}

bool FolderPanel::eventFilter(QObject *object, QEvent *event)
{
	if (object == m_tree && event->type() == QEvent::KeyPress) {
		const int key = static_cast<QKeyEvent*>(event)->key();
		QTreeWidgetItem *item = m_tree->currentItem();
		if (item != nullptr && (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space)) {
			if (item->data(0, KindRole).toInt() == Section) {
				item->setExpanded(!item->isExpanded());
			} else {
				choose(item);
			}
			return true;
		}
		if (item != nullptr && key == Qt::Key_Menu) {
			menu(m_tree->visualItemRect(item).center());
			return true;
		}
	}
	return QWidget::eventFilter(object, event);
}

void FolderPanel::updateIcons()
{
	for (QPushButton *button : m_header->findChildren<QPushButton*>()) {
		button->setIcon(icon69(button->property("icon69").toString(), uiColors().dim));
	}
	for (QTreeWidgetItemIterator it(m_tree); *it != nullptr; ++it) {
		if ((*it)->data(0, KindRole).toInt() == Section) {
			(*it)->setForeground(0, uiColors().dim);
		} else {
			(*it)->setData(0, LookRole, QString());
		}
	}
	updateMarks();
}

void FolderPanel::changeEvent(QEvent *event)
{
	if (event->type() == QEvent::StyleChange) {
		QTimer::singleShot(0, this, &FolderPanel::updateIcons);
	}
	QWidget::changeEvent(event);
}
