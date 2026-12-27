// 69: what the keyboard, the mouse buttons and the wheel do in the main window
#include <QDockWidget>
#include <QMenuBar>
#include <QSettings>
#include <QTabWidget>
#include <ui_main-window.h>
#include "docks/folder-panel.h"
#include "docks/settings-dock.h"
#include "main-window.h"
#include "models/image.h"
#include "settings/options-window.h"
#include "shortcuts/shortcut-dialog.h"
#include "shortcuts/shortcuts.h"
#include "tabs/downloads-tab.h"
#include "tabs/favorites-tab.h"
#include "tabs/image-preview.h"
#include "tabs/liked-tab.h"
#include "tabs/log-tab.h"
#include "tabs/monitors-tab.h"
#include "tabs/search-tab.h"
#include "ui/details-panel.h"
#include "ui/lock-screen.h"
#include "ui/nav-rail.h"
#include "ui/tab-sidebar.h"
#include "ui/wall-cursor.h"
#include "ui/wall-shape.h"
#include "ui/wall-tile.h"
#include "viewer/inline-viewer.h"


void MainWindow::setupShortcuts()
{
	Shortcuts *shortcuts = Shortcuts::instance();
	connect(shortcuts, &Shortcuts::changed, this, &MainWindow::showShortcuts);
	connect(shortcuts, &Shortcuts::changeRequested, this, [this](const QString &id) { ShortcutDialog::change(id, QApplication::activeWindow() != nullptr ? QApplication::activeWindow() : this); });
	connect(shortcuts, &Shortcuts::listRequested, this, [this]() { openOptions("shortcuts"); });
	showShortcuts();
}

// Only to show them in the menus at the top, the keys themselves are found by Shortcuts
void MainWindow::showShortcuts()
{
	const QList<QPair<QAction*, QString>> actions {
		{ ui->actionOptions, "options" }, { ui->actionFolder, "openFolder" }, { ui->actionQuit, "quit" }, { ui->actionAddtab, "newTab" },
		{ ui->actionClosetab, "closeTab" }, { ui->actionRestoreLastClosedTab, "reopenTab" }, { ui->actionAddTabs, "addTabs" }, { ui->actionAddpooltab, "poolTab" },
	};
	for (const auto &pair : actions) {
		pair.first->setShortcut(Shortcuts::instance()->keySequence(pair.second));
	}
	if (m_workspace) {
		m_tabsDock->toggleViewAction()->setShortcut(Shortcuts::instance()->keySequence("panelTabs"));
		m_detailsDock->toggleViewAction()->setShortcut(Shortcuts::instance()->keySequence("panelDetails"));
		ui->dockOptions->toggleViewAction()->setShortcut(Shortcuts::instance()->keySequence("panelDestination"));
		m_foldersDock->toggleViewAction()->setShortcut(Shortcuts::instance()->keySequence("panelFolders"));
		m_downloadsDock->toggleViewAction()->setShortcut(Shortcuts::instance()->keySequence("panelDownloads"));
		m_logDock->toggleViewAction()->setShortcut(Shortcuts::instance()->keySequence("panelLog"));
	}
}

WallCursor *MainWindow::currentWall() const
{
	auto *tab = qobject_cast<SearchTab*>(ui->tabWidget->currentWidget());
	if (tab != nullptr) {
		return tab->wallCursor();
	}
	auto *liked = qobject_cast<LikedTab*>(ui->tabWidget->currentWidget());
	return liked != nullptr ? liked->wallCursor() : nullptr;
}

bool MainWindow::isViewerOpen() const
{ return m_viewer != nullptr && m_viewer->isVisible() && !m_viewer->isFull(); }


QStringList MainWindow::shortcutAreas(const ShortcutTrigger &trigger)
{
	if (m_lock != nullptr && m_lock->isLocked()) {
		return {};
	}
	QWidget *page = ui->tabWidget->currentWidget();
	QStringList wall;
	if (qobject_cast<FavoritesTab*>(page) != nullptr) {
		wall = QStringList { "favorites", "wall", "global" };
	} else if (qobject_cast<SearchTab*>(page) != nullptr || qobject_cast<LikedTab*>(page) != nullptr) {
		wall = QStringList { "wall", "global" };
	} else {
		wall = QStringList { "global" };
	}

	if (trigger.kind == ShortcutTrigger::Key) {
		return isViewerOpen() ? QStringList { "viewer", "global" } : wall;
	}

	// Mouse: the place counts. The middle and right buttons and the wheel keep their job on buttons, tags and lists
	if (isViewerOpen() && trigger.widget != nullptr && (trigger.widget == m_viewer || m_viewer->isAncestorOf(trigger.widget))) {
		const QStringList areas = m_viewer->shortcutAreas(trigger);
		return areas.isEmpty() ? areas : QStringList { "viewer", "global" };
	}
	const bool modified = trigger.binding.contains('+');
	const bool onWall = currentWall() != nullptr && currentWall()->contains(trigger.widget);
	if (onWall) {
		return wall;
	}
	if (trigger.isPlainButton() || (trigger.kind == ShortcutTrigger::Wheel && !modified)) {
		return {};
	}
	const bool onPage = page != nullptr && trigger.widget != nullptr && (trigger.widget == page || page->isAncestorOf(trigger.widget));
	return onPage ? wall : QStringList { "global" };
}

bool MainWindow::canRunShortcut(const QString &id, const ShortcutTrigger &trigger)
{
	if (id.startsWith(QLatin1String("viewer."))) {
		return m_viewer->canRunShortcut(id, trigger);
	}
	QWidget *page = ui->tabWidget->currentWidget();
	auto *tab = qobject_cast<SearchTab*>(page);
	if (id.startsWith(QLatin1String("page."))) {
		return tab != nullptr && tab->canRunShortcut(id);
	}
	if (id == QLatin1String("favorites.back")) {
		auto *favorites = qobject_cast<FavoritesTab*>(page);
		return favorites != nullptr && favorites->isShowingResults();
	}
	if (id.startsWith(QLatin1String("wall."))) {
		static const QStringList moves { "wall.left", "wall.right", "wall.up", "wall.down", "wall.pageUp", "wall.pageDown", "wall.first", "wall.last" };
		if (currentWall() == nullptr) {
			return false;
		}
		if (id == QLatin1String("wall.bigger") || id == QLatin1String("wall.smaller") || id == QLatin1String("wall.shape") || moves.contains(id)) {
			return true;
		}
		ImagePreview *preview = currentWall()->target(trigger);
		if (preview == nullptr) {
			return false;
		}
		if (id == QLatin1String("wall.select") || id == QLatin1String("wall.selectRange")) {
			return tab != nullptr && !preview->image()->isGallery();
		}
		static const QStringList forGalleries { "wall.open", "wall.window", "wall.menu", "wall.browser", "wall.link", "wall.tags" };
		return !preview->image()->isGallery() || forGalleries.contains(id);
	}
	if (id == QLatin1String("pageLog")) {
		return m_logTab != nullptr;
	}
	if (id == QLatin1String("pageLiked") || id.startsWith(QLatin1String("panel")) || id == QLatin1String("lock")) {
		return m_workspace && (id != QLatin1String("lock") || LockScreen::hasPassword(m_settings));
	}
	if (id == QLatin1String("pictures")) {
		return currentWall() != nullptr;
	}
	return true;
}

void MainWindow::runWallShortcut(const QString &id, const ShortcutTrigger &trigger)
{
	WallCursor *wall = currentWall();
	auto *tab = qobject_cast<SearchTab*>(ui->tabWidget->currentWidget());
	auto *liked = qobject_cast<LikedTab*>(ui->tabWidget->currentWidget());
	if (wall == nullptr) {
		return;
	}
	if (id == QLatin1String("left")) {
		wall->move(-1, 0);
	} else if (id == QLatin1String("right")) {
		wall->move(1, 0);
	} else if (id == QLatin1String("up")) {
		wall->move(0, -1);
	} else if (id == QLatin1String("down")) {
		wall->move(0, 1);
	} else if (id == QLatin1String("pageUp")) {
		wall->movePage(-1);
	} else if (id == QLatin1String("pageDown")) {
		wall->movePage(1);
	} else if (id == QLatin1String("first")) {
		wall->moveToEnd(false);
	} else if (id == QLatin1String("last")) {
		wall->moveToEnd(true);
	} else if (id == QLatin1String("bigger") || id == QLatin1String("smaller")) {
		const int direction = id == QLatin1String("bigger") ? 1 : -1;
		if (tab != nullptr) {
			tab->zoomWall(direction);
		} else if (liked != nullptr) {
			liked->zoomWall(direction);
		}
	} else if (id == QLatin1String("shape")) {
		WallShape::next(m_settings);
		if (tab != nullptr) {
			tab->applyShape();
		} else if (liked != nullptr) {
			liked->applyShape();
		}
	} else {
		ImagePreview *preview = wall->target(trigger);
		if (preview == nullptr) {
			return;
		}
		const QSharedPointer<Image> img = preview->image();
		if (id == QLatin1String("open") || (id == QLatin1String("window") && img->isGallery())) {
			emit preview->clicked();
		} else if (id == QLatin1String("select")) {
			tab->toggleSelected(img);
		} else if (id == QLatin1String("selectRange")) {
			tab->selectRange(img);
		} else if (id == QLatin1String("menu")) {
			const bool mouse = trigger.kind != ShortcutTrigger::Key;
			preview->showMenu(mouse ? trigger.pos : preview->tile()->mapToGlobal(preview->tile()->rect().center()));
		} else {
			preview->runButton(id);
		}
	}
}

void MainWindow::runShortcut(const QString &id, const ShortcutTrigger &trigger)
{
	if (id.startsWith(QLatin1String("viewer."))) {
		m_viewer->runShortcut(id, trigger);
		return;
	}
	if (id.startsWith(QLatin1String("wall."))) {
		runWallShortcut(id.section('.', 1), trigger);
		return;
	}
	auto *tab = qobject_cast<SearchTab*>(ui->tabWidget->currentWidget());
	if (id.startsWith(QLatin1String("page."))) {
		if (tab != nullptr) {
			tab->runShortcut(id);
		}
		return;
	}

	auto toggleDock = [this](QDockWidget *dock) {
		// The action, not show(): the program knows then that the user wants it
		dock->toggleViewAction()->trigger();
	};
	auto showPage = [this](QWidget *page) {
		if (page != nullptr) {
			ui->tabWidget->setCurrentWidget(page);
			updateWorkspacePage();
		}
	};

	if (id == QLatin1String("favorites.back")) {
		m_favoritesTab->favoritesBack();
	} else if (id == QLatin1String("search")) {
		if (isViewerOpen()) {
			m_viewer->closeViewer();
		}
		if (qobject_cast<LikedTab*>(ui->tabWidget->currentWidget()) != nullptr) {
			m_likedTab->focusFilter();
		} else if (tab != nullptr) {
			tab->focusSearch();
		} else {
			goToSearch();
			focusSearch();
		}
	} else if (id == QLatin1String("pictures")) {
		focusPictures();
	} else if (id == QLatin1String("nextPart")) {
		focusPart(1);
	} else if (id == QLatin1String("previousPart")) {
		focusPart(-1);
	} else if (id == QLatin1String("menuBar")) {
		if (!ui->menubar->actions().isEmpty()) {
			ui->menubar->setActiveAction(ui->menubar->actions().first());
		}
	} else if (id == QLatin1String("options")) {
		options();
	} else if (id == QLatin1String("shortcuts")) {
		openOptions("shortcuts");
	} else if (id == QLatin1String("openFolder")) {
		saveFolder();
	} else if (id == QLatin1String("chooseFolder")) {
		m_settingsDock->chooseFolder();
	} else if (id == QLatin1String("lock")) {
		m_lock->lock();
	} else if (id == QLatin1String("quit")) {
		close();
	} else if (id == QLatin1String("newTab")) {
		addTab();
	} else if (id == QLatin1String("closeTab")) {
		closeCurrentTab();
	} else if (id == QLatin1String("reopenTab")) {
		restoreLastClosedTab();
	} else if (id == QLatin1String("nextTab")) {
		tabNext();
	} else if (id == QLatin1String("previousTab")) {
		tabPrev();
	} else if (id == QLatin1String("lockTab")) {
		if (tab != nullptr && m_tabs.contains(tab)) {
			tab->setLocked(!tab->isLocked());
			updateTabTitle(tab);
			if (m_tabSidebar != nullptr) {
				m_tabSidebar->refresh();
			}
			updateTabs();
		}
	} else if (id == QLatin1String("addTabs")) {
		addTabs();
	} else if (id == QLatin1String("poolTab")) {
		addPoolTab();
	} else if (id == QLatin1String("manageTabs") && m_tabSidebar != nullptr) {
		emit m_tabSidebar->manage();
	} else if (id == QLatin1String("closeDuplicates") && m_tabSidebar != nullptr) {
		emit m_tabSidebar->closeDuplicates();
	} else if (id == QLatin1String("randomTab") && m_tabSidebar != nullptr) {
		emit m_tabSidebar->randomTab();
	} else if (id == QLatin1String("pageSearch")) {
		goToSearch();
	} else if (id == QLatin1String("pageFavorites")) {
		showPage(m_favoritesTab);
	} else if (id == QLatin1String("pageLiked")) {
		showPage(m_likedTab);
	} else if (id == QLatin1String("pageDownloads")) {
		showPage(m_downloadsTab);
	} else if (id == QLatin1String("pageMonitors")) {
		showPage(m_monitorsTab);
	} else if (id == QLatin1String("pageLog")) {
		showPage(m_logTab);
	} else if (id == QLatin1String("panelTabs")) {
		toggleDock(m_tabsDock);
	} else if (id == QLatin1String("panelDetails")) {
		toggleDock(m_detailsDock);
	} else if (id == QLatin1String("panelDestination")) {
		toggleDock(ui->dockOptions);
	} else if (id == QLatin1String("panelDownloads")) {
		toggleDock(m_downloadsDock);
	} else if (id == QLatin1String("panelLog")) {
		toggleDock(m_logDock);
	} else if (id == QLatin1String("panelFolders")) {
		// Shown but without the focus: go there first, a second press hides it
		const bool there = m_foldersDock->isVisible() && m_foldersDock->isAncestorOf(QApplication::focusWidget());
		if (!m_foldersDock->isVisible() || there) {
			toggleDock(m_foldersDock);
		}
		if (there) {
			focusPictures();
		} else {
			m_foldersDock->raise();
			m_folders->focusTree();
		}
	}

	// The field or button which had the focus is on another page now: Enter and Space are for the pictures, not for the first button
	static const QStringList changesPage { "closeTab", "reopenTab", "nextTab", "previousTab", "randomTab", "pageSearch", "pageFavorites", "pageLiked" };
	if (changesPage.contains(id) && currentWall() != nullptr) {
		focusPictures();
	}
}


void MainWindow::focusPictures()
{
	if (isViewerOpen()) {
		m_viewer->setFocus();
	} else if (currentWall() != nullptr) {
		const bool already = currentWall()->contains(QApplication::focusWidget());
		currentWall()->focus();
		if (!already && Shortcuts::instance()->lastInputWasKeyboard()) {
			currentWall()->showStart();
		}
	}
}

static QWidget *firstField(QWidget *part)
{
	if (part->focusPolicy() & Qt::TabFocus) {
		return part;
	}
	for (QWidget *w = part->nextInFocusChain(); w != nullptr && w != part; w = w->nextInFocusChain()) {
		if (part->isAncestorOf(w) && w->isVisible() && w->isEnabled() && (w->focusPolicy() & Qt::TabFocus)) {
			return w;
		}
	}
	return nullptr;
}

// Search, pictures, details, destination, folders, list of tabs, icons on the left
void MainWindow::focusPart(int step)
{
	QWidget *page = ui->tabWidget->currentWidget();
	QList<QWidget*> parts;
	const bool viewer = isViewerOpen();
	if (viewer) {
		parts.append(m_viewer);
	} else if (page != nullptr) {
		parts.append(page);
		if (currentWall() != nullptr) {
			parts.append(currentWall()->area());
		}
	}
	if (m_workspace) {
		parts.append({ m_details, ui->dockSettingsContents, m_folders, m_tabSidebar, m_rail });
	} else {
		parts.append({ ui->dock_internet, ui->dock_favorites, ui->dock_kfl, ui->dockOptions });
	}
	for (int i = parts.count() - 1; i >= 0; --i) {
		if (parts[i] == nullptr || !parts[i]->isVisible() || parts[i]->visibleRegion().isEmpty()) {
			parts.removeAt(i);
		}
	}
	if (parts.isEmpty()) {
		return;
	}

	int now = -1;
	const QWidget *focus = QApplication::focusWidget();
	for (int i = 0; i < parts.count(); ++i) {
		// The last one wins: the pictures are inside of the page
		if (focus != nullptr && (parts[i] == focus || parts[i]->isAncestorOf(focus))) {
			now = i;
		}
	}
	for (int i = 1; i <= parts.count(); ++i) {
		const int next = ((now + step * i) % parts.count() + parts.count()) % parts.count();
		QWidget *part = parts[next];
		if (currentWall() != nullptr && part == currentWall()->area()) {
			focusPictures();
			return;
		}
		if (part == page && qobject_cast<SearchTab*>(page) != nullptr) {
			static_cast<SearchTab*>(page)->focusSearch();
			return;
		}
		if (part == m_folders) {
			m_folders->focusTree();
			return;
		}
		QWidget *field = firstField(part);
		if (field != nullptr) {
			field->setFocus(Qt::TabFocusReason);
			return;
		}
	}
}

void MainWindow::openOptions(const QString &page)
{
	options();
	auto *window = findChild<OptionsWindow*>(QString(), Qt::FindDirectChildrenOnly);
	for (OptionsWindow *candidate : findChildren<OptionsWindow*>(QString(), Qt::FindDirectChildrenOnly)) {
		window = candidate; // the newest one
	}
	if (window != nullptr) {
		window->showPage(page);
	}
}
