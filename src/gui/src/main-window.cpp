#include "main-window.h"
#include <QCloseEvent>
#include <QCompleter>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QMessageBox>
#include <QMimeData>
#include <QNetworkProxy>
#include <QRandomGenerator>
#include <QToolBar>
#include <QStringList>
#if (QT_VERSION >= QT_VERSION_CHECK(5, 4, 0))
	#include <QSysInfo>
#endif
#include <QTimer>
#include <QtConcurrent>
#include <algorithm>
#if defined(Q_OS_WIN)
	#include <cfloat>
	#include "Windows.h"
#endif
#include <QInputDialog>
#include <qmath.h>
#include <ui_main-window.h>
#include "about-window.h"
#include "analytics.h"
#include "danbooru-downloader-importer.h"
#include "docks/favorites-dock.h"
#include "docks/folder-panel.h"
#include "docks/keep-for-later-dock.h"
#include "docks/settings-dock.h"
#include "docks/tags-dock.h"
#include "docks/wiki-dock.h"
#include "downloader/download-query-group.h"
#include "downloader/download-query-image.h"
#include "downloader/download-queue.h"
#include "external/mp4-converter.h"
#include "external/picture-converter.h"
#include "filename/filename.h"
#include "functions.h"
#include "helpers.h"
#include "image-actions.h"
#include "logger.h"
#include "models/api/api.h"
#include "models/favorite.h"
#include "models/filtering/post-filter.h"
#include "models/profile.h"
#include "monitoring/monitoring-center.h"
#include "network/network-reply.h"
#include "settings/options-window.h"
#include "settings/start-window.h"
#include "tabs/download-activity.h"
#include "tabs/download-store.h"
#include "tabs/downloads-tab.h"
#include "tabs/favorites-tab.h"
#include "tabs/gallery-tab.h"
#include "tabs/liked-tab.h"
#include "tabs/log-tab.h"
#include "tabs/monitors-tab.h"
#include "tabs/pool-tab.h"
#include "tabs/search-tab.h"
#include "tabs/tabs-loader.h"
#include "tabs/tag-tab.h"
#include "tag-context-menu.h"
#include "tags/tag-stylist.h"
#include "theme-loader.h"
#include "ui/QAffiche.h"
#include "ui/details-panel.h"
#include "extras69.h"
#include "downloader/image-downloader.h"
#include "image-context-menu.h"
#include "ui/lock-screen.h"
#include "ui/nav-rail.h"
#include "ui/panel-header.h"
#include "ui/tab-manager.h"
#include "ui/tag-preview.h"
#include "viewer/inline-viewer.h"
#include "viewer/separate-viewer.h"
#include "viewer/viewer-window.h"
#include "ui/tab-selector.h"
#include "ui/tab-sidebar.h"
#include "ui/ui-colors.h"
#include "ui/wall-cursor.h"
#include "ui/wall-tile.h"
#include "utils/blacklist-fix/blacklist-fix-1.h"
#include "utils/empty-dirs-fix/empty-dirs-fix-1.h"
#include "utils/logging.h"
#include "utils/md5-database-converter/md5-database-converter.h"
#include "utils/md5-fix/md5-fix.h"
#include "utils/rename-existing/rename-existing-1.h"
#include "utils/tag-loader/tag-loader.h"


MainWindow::MainWindow(Profile *profile)
	: ui(new Ui::MainWindow), m_profile(profile), m_favorites(m_profile->getFavorites()), m_loaded(false), m_languageLoader(savePath("languages/", true, false)), m_currentTab(nullptr)
{}
void MainWindow::init(const QStringList &args, const QMap<QString, QString> &params)
{
	setAttribute(Qt::WA_DeleteOnClose);

	m_settings = m_profile->getSettings();
	auto sites = m_profile->getSites();

	m_themeLoader = new ThemeLoader(savePath("themes/", true, false), m_settings, this);
	m_themeLoader->setTheme(m_settings->value("theme", "69 AMOLED").toString()); // 69: Material theme by default
	qApp->setStyle(baseStyle(m_settings));
#ifdef Q_OS_MAC
	QApplication::instance()->setAttribute(Qt::AA_DontShowIconsInMenus, true);
#endif
	ui->setupUi(this);
	setMenuIcons();
	WallTile::setButtons(ImageActions::shownButtons(m_settings), m_settings->value("Interface/tileCheck", true).toBool());
	WallTile::setMarks(m_settings->value("Interface/markStyle", 0).toInt(), QColor(m_settings->value("Interface/markDownloaded", "#35b8ff").toString()), QColor(m_settings->value("Interface/markLiked", "#ff5b7f").toString()));

	if (m_settings->value("Log/show", true).toBool()) {
		m_logTab = new LogTab(this);
		ui->tabWidget->addTab(m_logTab, m_logTab->windowTitle());
		connect(m_logTab, &QWidget::windowTitleChanged, this, &MainWindow::tabTitleChanged);
	}

	logSystemInformation(m_profile);

	bool crashed = m_settings->value("crashed", false).toBool();
	m_settings->setValue("crashed", true);
	m_settings->sync();

	// On first launch after setup, we restore the setup's language
	QString setupSettingsFile = savePath("innosetup.ini");
	if (QFile::exists(setupSettingsFile)) {
		QSettings setupSettings(setupSettingsFile, QSettings::IniFormat);
		QString setupLanguage = setupSettings.value("language", "en").toString();

		QSettings associations(savePath("languages/languages.ini"), QSettings::IniFormat);
		associations.beginGroup("innosetup");
		QStringList keys = associations.childKeys();

		// Only if the setup language is available in Grabber
		if (keys.contains(setupLanguage)) {
			m_settings->setValue("language", associations.value(setupLanguage).toString());
		}

		// Remove the setup settings file to not do this every time
		QFile::remove(setupSettingsFile);
	}

	// Load translations
	m_languageLoader.install(qApp);
	m_languageLoader.setLanguage(m_settings->value("language", "English").toString(), m_settings->value("useSystemLocale", true).toBool());

	tabifyDockWidget(ui->dock_internet, ui->dock_wiki);
	tabifyDockWidget(ui->dock_wiki, ui->dock_kfl);
	tabifyDockWidget(ui->dock_kfl, ui->dock_favorites);
	ui->dock_internet->raise();

	ui->menuView->addAction(ui->dock_internet->toggleViewAction());
	ui->menuView->addAction(ui->dock_wiki->toggleViewAction());
	ui->menuView->addAction(ui->dock_kfl->toggleViewAction());
	ui->menuView->addAction(ui->dock_favorites->toggleViewAction());
	ui->menuView->addAction(ui->dockOptions->toggleViewAction());

	m_favorites = m_profile->getFavorites();

	if (m_settings->value("Proxy/use", false).toBool()) {
		bool useSystem = m_settings->value("Proxy/useSystem", false).toBool();
		QNetworkProxyFactory::setUseSystemConfiguration(useSystem);

		if (!useSystem) {
			const QNetworkProxy::ProxyType type = m_settings->value("Proxy/type", "http").toString() == "http"
				? QNetworkProxy::HttpProxy
				: QNetworkProxy::Socks5Proxy;
			const QNetworkProxy proxy(
				type,
				m_settings->value("Proxy/hostName").toString(),
				m_settings->value("Proxy/port").toInt(),
				m_settings->value("Proxy/user").toString(),
				m_settings->value("Proxy/password").toString()
			);
			QNetworkProxy::setApplicationProxy(proxy);
			log(QStringLiteral("Enabling application proxy on host \"%1\" and port %2.").arg(m_settings->value("Proxy/hostName").toString()).arg(m_settings->value("Proxy/port").toInt()), Logger::Info);
		} else {
			log(QStringLiteral("Enabling system-wide proxy."), Logger::Info);
		}
	}

	log(QStringLiteral("Loading sources"), Logger::Debug);
	if (sites.empty()) {
		QMessageBox::critical(this, tr("No source found"), tr("No source found. Do you have a configuration problem? Try to reinstall the program."));
		qApp->quit();
		this->deleteLater();
		return;
	}

	QString srsc;
	QStringList keys = sites.keys();
	for (const QString &key : keys) {
		srsc += (!srsc.isEmpty() ? ", " : "") + key + " (" + sites.value(key)->type() + ")";
	}
	log(QStringLiteral("%1 source%2 found: %3").arg(sites.size()).arg(sites.size() > 1 ? "s" : "", srsc), Logger::Info);

	// System tray icon
	if (m_settings->value("Monitoring/enableTray", false).toBool()) {
		auto *quitAction = new QAction(tr("&Quit"), this);
		connect(quitAction, &QAction::triggered, this, &MainWindow::trayClose);

		auto *trayIconMenu = new QMenu(this);
		trayIconMenu->addAction(quitAction);

		m_trayIcon = new QSystemTrayIcon(this);
		m_trayIcon->setContextMenu(trayIconMenu);
		m_trayIcon->setIcon(windowIcon());
		m_trayIcon->show();

		connect(m_trayIcon, &QSystemTrayIcon::activated, this, &MainWindow::trayIconActivated);
		connect(m_trayIcon, &QSystemTrayIcon::messageClicked, this, &MainWindow::trayMessageClicked);
	} else {
		m_trayIcon = nullptr;
	}

	Shortcuts::instance()->init(m_settings);

	connect(ui->actionQuit, &QAction::triggered, this, &QMainWindow::close);
	connect(ui->actionAboutQt, &QAction::triggered, qApp, &QApplication::aboutQt);

	// "Settings" dock
	m_settingsDock = new SettingsDock(m_profile, this);
	connect(this, &MainWindow::tabChanged, m_settingsDock, &SettingsDock::tabChanged);
	ui->dockSettingsLayout->addWidget(m_settingsDock);

	// "Favorites" dock
	auto *favoritesDock = new FavoritesDock(m_profile, this);
	connect(favoritesDock, &FavoritesDock::open, this, &MainWindow::loadTagNoTab);
	connect(favoritesDock, &FavoritesDock::openInNewTab, this, &MainWindow::loadTagTab);
	connect(this, &MainWindow::tabChanged, favoritesDock, &FavoritesDock::tabChanged);
	ui->dockFavoritesLayout->addWidget(favoritesDock);

	// "Keep for later" dock
	auto *kflDock = new KeepForLaterDock(m_profile, this);
	connect(kflDock, &KeepForLaterDock::open, this, &MainWindow::loadTagNoTab);
	connect(kflDock, &KeepForLaterDock::openInNewTab, this, &MainWindow::loadTagTab);
	connect(this, &MainWindow::tabChanged, kflDock, &KeepForLaterDock::tabChanged);
	ui->dockKflLayout->addWidget(kflDock);

	// "Wiki" dock
	auto *wikiDock = new WikiDock(this);
	connect(wikiDock, &WikiDock::open, this, &MainWindow::loadTagNoTab);
	connect(this, &MainWindow::tabChanged, wikiDock, &WikiDock::tabChanged);
	ui->dockWikiLayout->addWidget(wikiDock);

	// "Tags" dock
	auto *tagsDock = new TagsDock(m_profile, this);
	connect(tagsDock, &TagsDock::open, this, &MainWindow::loadTagNoTab);
	connect(tagsDock, &TagsDock::openInNewTab, this, &MainWindow::loadTagTab);
	connect(this, &MainWindow::tabChanged, tagsDock, &TagsDock::tabChanged);
	ui->dockTagsLayout->addWidget(tagsDock);

	// Action on first load
	if (m_settings->value("firstload", true).toBool()) {
		this->onFirstLoad();
		m_settings->setValue("firstload", false);
	}

	// Crash restoration
	m_restore = m_settings->value("start", "restore").toString() == "restore";
	if (crashed) {
		log(QStringLiteral("It seems that Imgbrd-Grabber hasn't shut down properly last time."), Logger::Warning);

		QString msg = tr("It seems that the application was not properly closed for its last use. Do you want to restore your last session?");
		QMessageBox dlg(QMessageBox::Question, QStringLiteral("Grabber"), msg, QMessageBox::Yes | QMessageBox::No);
		dlg.setWindowIcon(windowIcon());
		dlg.setDefaultButton(QMessageBox::Yes);

		int response = dlg.exec();
		m_restore = response == QMessageBox::Yes;
	}

	// Loading last window state, size and position from the settings file
	const bool hasGeometry = restoreGeometry(m_settings->value("geometry").toByteArray());
	m_workspace = isWorkspace(m_settings);
	auto *actionClassic = new QAction(tr("Original layout (after a restart)"), this);
	actionClassic->setCheckable(true);
	actionClassic->setChecked(!m_workspace);
	connect(actionClassic, &QAction::toggled, this, [this](bool checked) {
		m_settings->setValue("Interface/workspace69", !checked);
		m_settings->sync();
		QMessageBox::information(this, tr("Layout"), tr("Close and open Grabber again to see the other layout."));
	});
	const int maxConcurrency = qMax(1, qMin(m_settings->value("Save/simultaneous").toInt(), 10));
	m_downloadQueue = new DownloadQueue(maxConcurrency, this);
	if (m_workspace) {
		if (!hasGeometry) {
			const QSize screen = this->screen()->availableSize();
			resize(qMin(1360, screen.width() - 40), qMin(840, screen.height() - 60));
		}
		setupWorkspace();
	} else {
		restoreState(m_settings->value("state").toByteArray());
	}
	ui->menuView->addSeparator();
	ui->menuView->addAction(actionClassic);
	setupShortcuts();

	// Download queue

	// Tab bar context menu
	ui->tabWidget->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(ui->tabWidget->tabBar(), &QTabBar::customContextMenuRequested, this, &MainWindow::tabContextMenuRequested);

	// Monitors tab
	m_monitoringCenter = new MonitoringCenter(m_profile, m_downloadQueue, this);
	connect(m_monitoringCenter, &MonitoringCenter::notify, [this](const Monitor &monitor, const QString &msg) {
		Q_UNUSED(monitor)
		if (m_trayIcon != nullptr && m_trayIcon->isVisible()) {
			m_trayIcon->showMessage(tr("Grabber monitoring"), msg, QSystemTrayIcon::Information);
		}
	});
	m_monitorsTab = new MonitorsTab(m_profile, m_profile->monitorManager(), m_monitoringCenter, this);
	ui->tabWidget->insertTab(m_tabs.size(), m_monitorsTab, m_monitorsTab->windowTitle());
	connect(m_monitorsTab, &QWidget::windowTitleChanged, this, &MainWindow::tabTitleChanged);
	ui->tabWidget->setCurrentIndex(0);

	// Downloads tab
	m_downloadsTab = new DownloadsTab(m_profile, m_downloadQueue, this);
	ui->tabWidget->insertTab(m_tabs.size(), m_downloadsTab, m_downloadsTab->windowTitle());
	connect(m_downloadsTab, &QWidget::windowTitleChanged, this, &MainWindow::tabTitleChanged);
	connect(m_monitorsTab, &MonitorsTab::batchAddGroup, m_downloadsTab, &DownloadsTab::batchAddGroup);
	ui->tabWidget->setCurrentIndex(0);

	// 69: conversions to MP4, also those which were not finished the last time
	Mp4Converter::instance()->setBackground(m_profile);
	auto *convertAction = new QAction(tr("Convert a folder to MP4..."), this);
	ui->menuOutils->insertAction(ui->actionTagLoader, convertAction);
	connect(convertAction, &QAction::triggered, this, &MainWindow::convertFolder);
	auto *convertPictures = new QAction(tr("Convert a folder of pictures..."), this);
	ui->menuOutils->insertAction(ui->actionTagLoader, convertPictures);
	connect(convertPictures, &QAction::triggered, this, &MainWindow::convertPictureFolder);

	// "File" actions to load/save downloads list
	connect(ui->actionSaveDownloadsList, &QAction::triggered, m_downloadsTab, &DownloadsTab::saveFile);
	connect(ui->actionLoadDownloadsList, &QAction::triggered, m_downloadsTab, &DownloadsTab::loadFile);

	// Restore download lists
	if (m_restore) {
		m_downloadsTab->loadLinkList(m_profile->getPath() + "/restore.igl");
	}

	// Favorites tab
	m_favoritesTab = new FavoritesTab(m_profile, m_downloadQueue, this);
	connect(m_favoritesTab, &SearchTab::batchAddGroup, m_downloadsTab, &DownloadsTab::batchAddGroup);
	connect(m_favoritesTab, SIGNAL(batchAddUnique(DownloadQueryImage)), m_downloadsTab, SLOT(batchAddUnique(DownloadQueryImage)));
	connect(m_favoritesTab, &SearchTab::titleChanged, this, &MainWindow::updateTabTitle);
	connect(m_favoritesTab, &SearchTab::changed, this, &MainWindow::updateTabs);
	ui->tabWidget->insertTab(m_tabs.size(), m_favoritesTab, m_favoritesTab->windowTitle());
	ui->tabWidget->setCurrentIndex(0);
	favoritesDock->tabChanged(m_favoritesTab);

	// 69: "Liked" page
	if (m_workspace) {
		m_likedTab = new LikedTab(m_profile, m_downloadQueue, this);
		ui->tabWidget->insertTab(m_tabs.size(), m_likedTab, m_likedTab->windowTitle());
		ui->tabWidget->setCurrentIndex(0);
		connect(m_likedTab, &LikedTab::imageHovered, m_details, &DetailsPanel::hoverImage);
		connect(m_downloadsTab, &DownloadsTab::activeChanged, this, [this](int count) { m_railDownloads->setBadge(count > 0 ? QString::number(count) : QString()); });
		connect(m_downloadsTab, &DownloadsTab::openImage, this, [this](const QSharedPointer<Image> &img) { openViewer({ img }, img, nullptr); });
		m_lock->lock();
	}

	// Tab corner widget
	auto *cornerWidget = new QWidget(this);
	auto *layout = new QHBoxLayout(cornerWidget);
	layout->setContentsMargins(0, 0, 6, 0);
	layout->setSpacing(0);
	if (m_workspace) {
		cornerWidget->hide(); // replaced by the tab list
		connect(m_favoritesTab, &SearchTab::imageHovered, m_details, &DetailsPanel::hoverImage);
	} else {
		ui->tabWidget->setCornerWidget(cornerWidget);
	}

	// Last tab button
	auto *lastTab = new QPushButton(icon69("left", uiColors().dim), "", this);
		lastTab->setFlat(true);
		lastTab->resize(QSize(15, 12));
		layout->addWidget(lastTab);

	// Add tab button
	auto *add = new QPushButton(icon69("plus", uiColors().dim), "", this);
		add->setFlat(true);
		add->resize(QSize(12, 12));
		connect(add, SIGNAL(clicked()), this, SLOT(addTab()));
		layout->addWidget(add);

	// Tab selector
	m_tabSelector = new TabSelector(ui->tabWidget, lastTab, this);
		m_tabSelector->setShowTabCount(true); // TODO(Bionus): add a setting to disable tab count
		m_tabSelector->setFlat(true);
		m_tabSelector->markStaticTab(m_favoritesTab);
		m_tabSelector->markStaticTab(m_downloadsTab);
		if (m_likedTab != nullptr) {
			m_tabSelector->markStaticTab(m_likedTab);
		}
		m_tabSelector->markStaticTab(m_monitorsTab);
		if (m_logTab != nullptr)
		{ m_tabSelector->markStaticTab(m_logTab); }
		layout->addWidget(m_tabSelector);

	// Load given files
	parseArgs(args, params);

	// Get list of selected sources
	QStringList sav = m_settings->value("sites", "").toStringList();
	for (const QString &key : sav) {
		if (!sites.contains(key)) {
			continue;
		}

		Site *site = sites.value(key);
		connect(site, &Site::loggedIn, this, &MainWindow::initialLoginsFinished);
		m_selectedSites.append(site);
	}

	// Initial login on selected sources
	m_waitForLogin = 0;
	if (m_selectedSites.isEmpty()) {
		initialLoginsDone();
	} else {
		m_waitForLogin += m_selectedSites.count();
		for (Site *site : qAsConst(m_selectedSites)) {
			site->login();
		}
	}

	log(QStringLiteral("End of initialization"), Logger::Debug);
}

void MainWindow::parseArgs(const QStringList &args, const QMap<QString, QString> &params)
{
	// When we use Grabber to open a file
	QStringList tags;
	if (args.count() == 1 && QFile::exists(args[0])) {
		// Load an IGL file
		QFileInfo info(args[0]);
		if (info.suffix() == QLatin1String("igl")) {
			m_downloadsTab->loadLinkList(info.absoluteFilePath());
			m_forcedTab = "downloads";
			return;
		}

		// Search any image by its MD5
		loadMd5(info.absoluteFilePath(), true, false, false);
		return;
	}

	// Other positional arguments are treated as tags
	tags.append(args);
	tags.append(params.value("tags").split(' ', Qt::SkipEmptyParts));
	if (!tags.isEmpty() || m_settings->value("start", "restore").toString() == "firstpage") {
		loadTag(tags.join(' '), true, false, false);
	}
}

void MainWindow::initialLoginsFinished()
{
	auto *site = qobject_cast<Site*>(sender());
	disconnect(site, &Site::loggedIn, this, &MainWindow::initialLoginsFinished);

	m_waitForLogin--;
	if (m_waitForLogin != 0) {
		return;
	}

	initialLoginsDone();
}

void MainWindow::initialLoginsDone()
{
	if (m_restore) {
		if (QFile::exists(m_profile->getPath() + "/tabs.txt")) {
			QFile::rename(m_profile->getPath() + "/tabs.txt", m_profile->getPath() + "/tabs.json");
		}
		loadTabs(m_profile->getPath() + "/tabs.json");
	}
	if (m_tabs.isEmpty()) {
		addTab();
	}

	if ((QMetaType::Type) m_forcedTab.type() == QMetaType::QString) {
		QString name = m_forcedTab.toString();
		if (name == "favorites") {
			ui->tabWidget->setCurrentWidget(m_favoritesTab);
		} else if (name == "downloads") {
			ui->tabWidget->setCurrentWidget(m_downloadsTab);
		} else if (name == "monitors") {
			ui->tabWidget->setCurrentWidget(m_monitorsTab);
		} else if (name == "log") {
			ui->tabWidget->setCurrentWidget(m_logTab);
		}
	} else {
		ui->tabWidget->setCurrentIndex(qMax(0, m_forcedTab.toInt()));
	}
	m_forcedTab.clear();

	setCurrentTab(ui->tabWidget->currentWidget());
	m_loaded = true;

	m_monitoringCenter->start();
}

// 69: new layout -------------------------------------------------------------------------------------
// Icon bar | list of tabs + destination | pictures | details

void MainWindow::setupWorkspace()
{
	ui->tabWidget->tabBar()->hide();
	ui->tabWidget->setDocumentMode(true);

	// Icon bar
	m_rail = new NavRail(this);
	auto *railBar = new QToolBar(tr("Side bar"), this);
	railBar->setObjectName("railBar");
	railBar->setMovable(false);
	railBar->setFloatable(false);
	railBar->toggleViewAction()->setVisible(false);
	railBar->addWidget(m_rail);
	addToolBar(Qt::LeftToolBarArea, railBar);

	auto showPage = [this](QWidget *page) {
		if (page != nullptr) {
			ui->tabWidget->setCurrentWidget(page);
		}
		updateWorkspacePage();
	};
	m_railSearch = m_rail->addButton("search", tr("Search"), true);
	Shortcuts::bind(m_railSearch, "pageSearch");
	connect(m_railSearch, &RailButton::clicked, this, &MainWindow::goToSearch);
	m_railFavorites = m_rail->addButton("star", tr("Favorites"), true);
	Shortcuts::bind(m_railFavorites, "pageFavorites");
	connect(m_railFavorites, &RailButton::clicked, this, [this, showPage]() { showPage(m_favoritesTab); });
	m_railLiked = m_rail->addButton("heart", tr("Liked"), true);
	Shortcuts::bind(m_railLiked, "pageLiked");
	connect(m_railLiked, &RailButton::clicked, this, [this, showPage]() { showPage(m_likedTab); });
	m_railDownloads = m_rail->addButton("download", tr("Downloads"), true);
	Shortcuts::bind(m_railDownloads, "pageDownloads");
	connect(m_railDownloads, &RailButton::clicked, this, [this, showPage]() { showPage(m_downloadsTab); });
	m_railMonitors = m_rail->addButton("bell", tr("Monitors"), true);
	Shortcuts::bind(m_railMonitors, "pageMonitors");
	connect(m_railMonitors, &RailButton::clicked, this, [this, showPage]() { showPage(m_monitorsTab); });
	if (m_logTab != nullptr) {
		m_railLog = m_rail->addButton("log", tr("Log"), true);
		Shortcuts::bind(m_railLog, "pageLog");
		connect(m_railLog, &RailButton::clicked, this, [this, showPage]() { showPage(m_logTab); });
	}
	m_rail->addStretch();
	auto *railFolder = m_rail->addButton("folder", tr("Folder"), false);
	railFolder->setToolTip(tr("Open destination folder"));
	Shortcuts::bind(railFolder, "openFolder");
	connect(railFolder, &RailButton::clicked, this, &MainWindow::saveFolder);
	auto *railPanels = m_rail->addButton("panels", tr("Panels"), false);
	railPanels->setToolTip(tr("Show or hide panels"));
	connect(railPanels, &RailButton::clicked, this, [this, railPanels]() {
		QMenu menu(this);
		for (QDockWidget *dock : { m_tabsDock, m_detailsDock, ui->dockOptions, m_foldersDock, m_downloadsDock, m_logDock, ui->dock_favorites, ui->dock_kfl, ui->dock_wiki, ui->dock_internet }) {
			menu.addAction(dock->toggleViewAction());
		}
		menu.exec(railPanels->mapToGlobal(QPoint(railPanels->width(), railPanels->height() - menu.sizeHint().height())));
		railPanels->clearHover();
	});
	m_railLock = m_rail->addButton("lock", tr("Lock"), false);
	Shortcuts::bind(m_railLock, "lock");
	m_railLock->setToolTip(tr("Hide the window behind the password"));
	m_railLock->setVisible(LockScreen::hasPassword(m_settings));
	connect(m_railLock, &RailButton::clicked, this, [this]() { m_lock->lock(); });
	auto *railOptions = m_rail->addButton("gear", tr("Options"), false);
	Shortcuts::bind(railOptions, "options");
	connect(railOptions, &RailButton::clicked, this, &MainWindow::options);

	// Panels
	auto addPanel = [this](const QString &name, const QString &title, QWidget *widget, Qt::DockWidgetArea area) {
		auto *dock = new QDockWidget(title, this);
		dock->setObjectName(name);
		dock->setTitleBarWidget(new QWidget(dock));
		dock->setWidget(widget);
		addDockWidget(area, dock);
		return dock;
	};
	m_tabSidebar = new TabSidebar(ui->tabWidget, this);
	m_tabsDock = addPanel("dockTabs69", tr("Tab list"), m_tabSidebar, Qt::LeftDockWidgetArea);
	connect(m_tabSidebar, &TabSidebar::newTab, this, [this]() { addTab(); });
	connect(m_tabSidebar, &TabSidebar::contextMenu, this, &MainWindow::sidebarMenu);
	connect(m_tabSidebar, &TabSidebar::moved, this, &MainWindow::updateTabs);
	connect(m_tabSidebar, &TabSidebar::sortTabs, this, [this](int sort) { setTabOrder(TabManager::sorted(orderedTabs(), static_cast<TabManager::Sort>(sort))); });
	connect(m_tabSidebar, &TabSidebar::randomTab, this, [this]() {
		if (!m_tabs.isEmpty()) {
			ui->tabWidget->setCurrentWidget(m_tabs[QRandomGenerator::global()->bounded(m_tabs.count())]);
		}
	});
	connect(m_tabSidebar, &TabSidebar::closeDuplicates, this, [this]() {
		const auto doubles = TabManager::duplicates(orderedTabs(), qobject_cast<SearchTab*>(ui->tabWidget->currentWidget()));
		if (doubles.isEmpty()) {
			QMessageBox::information(this, tr("Close duplicates"), tr("Every tab is different."));
		} else if (QMessageBox::question(this, tr("Close duplicates"), tr("Close %n tab(s) with the same tags and site as another one?", "", doubles.count()), QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
			for (SearchTab *tab : doubles) {
				tab->close();
			}
		}
	});
	connect(m_tabSidebar, &TabSidebar::manage, this, [this]() {
		auto *manager = new TabManager(orderedTabs(), qobject_cast<SearchTab*>(ui->tabWidget->currentWidget()), this);
		connect(manager, &TabManager::goToTab, this, [this](SearchTab *tab) { ui->tabWidget->setCurrentWidget(tab); });
		connect(manager, &TabManager::orderChanged, this, &MainWindow::setTabOrder);
		connect(manager, &TabManager::closeTabs, this, [](const QList<SearchTab*> &tabs) {
			for (SearchTab *tab : tabs) {
				tab->close();
			}
		});
		manager->show();
	});

	m_details = new DetailsPanel(m_profile, this);
	m_detailsDock = addPanel("dockDetails69", tr("Details"), m_details, Qt::RightDockWidgetArea);
	connectDetails(m_details);
	connect(this, &MainWindow::tabChanged, m_details, &DetailsPanel::tabChanged);
	connect(m_details, &DetailsPanel::openImage, this, [this](const QSharedPointer<Image> &img) {
		auto *tab = qobject_cast<SearchTab*>(ui->tabWidget->currentWidget());
		if (tab != nullptr && tab->hasImage(img)) {
			tab->openImage(img);
		} else {
			openViewer({ img }, img, nullptr);
		}
	});
	ui->centralwidget->installEventFilter(this);
	m_lock = new LockScreen(m_settings, this);
	connect(m_detailsDock, &QDockWidget::visibilityChanged, this, [](bool visible) { WallTile::setTooltipsEnabled(!visible); });

	// The other panels open next to the details
	for (QDockWidget *dock : { ui->dock_internet, ui->dock_wiki, ui->dock_kfl, ui->dock_favorites }) {
		addDockWidget(Qt::RightDockWidgetArea, dock);
		tabifyDockWidget(m_detailsDock, dock);
		dock->hide();
	}
	m_detailsDock->raise();
	addDockWidget(Qt::LeftDockWidgetArea, ui->dockOptions);
	splitDockWidget(m_tabsDock, ui->dockOptions, Qt::Vertical);

	QAction *before = ui->menuView->actions().isEmpty() ? nullptr : ui->menuView->actions().first();
	ui->menuView->insertAction(before, m_tabsDock->toggleViewAction());
	ui->menuView->insertAction(before, m_detailsDock->toggleViewAction());

	// The folder tree is new: the first time it takes its place after everything else is where the user wants it
	const bool foldersKnown = m_settings->value("Interface/folders69", false).toBool();
	if (foldersKnown) {
		setupFolders();
	}
	const bool panelsKnown = m_settings->value("Interface/panels69", false).toBool();
	if (panelsKnown) {
		setupInfoPanels();
	}
	if (!restoreState(m_settings->value("state69").toByteArray(), 69)) {
		resizeDocks({ m_tabsDock, m_detailsDock }, { 235, 285 }, Qt::Horizontal);
		resizeDocks({ m_tabsDock, ui->dockOptions }, { 600, 130 }, Qt::Vertical);
	}
	if (!foldersKnown) {
		setupFolders();
		m_settings->setValue("Interface/folders69", true);
	}
	if (!panelsKnown) {
		setupInfoPanels();
		m_settings->setValue("Interface/panels69", true);
	}
	connect(DownloadStore::of(m_profile, m_downloadQueue), &DownloadStore::fileSaved, m_folders, &FolderPanel::folderUsed);

	// Opened by hand in a small window: keep it
	connect(m_detailsDock->toggleViewAction(), &QAction::triggered, this, [this](bool visible) {
		m_detailsForced = visible && width() < 1050;
		m_detailsAutoHidden = false;
	});

	// The destination only takes the height it needs, the rest is for the tabs
	QTimer::singleShot(0, this, [this]() {
		ui->dockSettingsContents->setMaximumHeight(ui->dockSettingsContents->sizeHint().height() + 6);
	});
	ui->tabWidget->setMinimumWidth(400);
	updateWorkspacePage();
}

// Tree of the folders of the computer, next to the destination
void MainWindow::setupFolders()
{
	m_folders = new FolderPanel(m_settings, this);
	m_foldersDock = new QDockWidget(tr("Folders"), this);
	m_foldersDock->setObjectName("dockFolders69");
	m_foldersDock->setTitleBarWidget(m_folders->header());
	m_foldersDock->setWidget(m_folders);

	const Qt::DockWidgetArea area = dockWidgetArea(ui->dockOptions);
	if (area == Qt::BottomDockWidgetArea || area == Qt::TopDockWidgetArea) {
		// On the left side of the destination
		addDockWidget(area, m_foldersDock);
		splitDockWidget(m_foldersDock, ui->dockOptions, Qt::Horizontal);
		resizeDocks({ m_foldersDock, ui->dockOptions }, { 320, 700 }, Qt::Horizontal);
		resizeDocks({ m_foldersDock }, { 210 }, Qt::Vertical);
	} else {
		// In a column there is only room above it
		addDockWidget(area == Qt::NoDockWidgetArea ? Qt::LeftDockWidgetArea : area, m_foldersDock);
		if (area != Qt::NoDockWidgetArea) {
			splitDockWidget(m_foldersDock, ui->dockOptions, Qt::Vertical);
		}
		resizeDocks({ m_tabsDock, m_foldersDock, ui->dockOptions }, { 360, 260, 120 }, Qt::Vertical);
	}

	connect(m_folders, &FolderPanel::closeAsked, m_foldersDock, &QDockWidget::hide);
	connect(m_folders, &FolderPanel::folderChosen, m_settingsDock, &SettingsDock::setFolder);
	connect(m_settingsDock, &SettingsDock::folderChanged, m_folders, &FolderPanel::setCurrent);
	m_folders->setCurrent(m_settings->value("Save/path").toString());
	QAction *next = nullptr;
	const QList<QAction*> actions = ui->menuView->actions();
	for (int i = 0; i + 1 < actions.count(); ++i) {
		if (actions[i] == ui->dockOptions->toggleViewAction()) {
			next = actions[i + 1];
		}
	}
	ui->menuView->insertAction(next, m_foldersDock->toggleViewAction());
}

// The downloads and the log, always in sight and wherever the user wants them, also as windows of their own
void MainWindow::setupInfoPanels()
{
	auto make = [this](const QString &name, const QString &title, const QString &action, QWidget *widget) {
		auto *dock = new QDockWidget(title, this);
		dock->setObjectName(name);
		dock->setTitleBarWidget(new PanelHeader(title, action, dock));
		dock->setWidget(widget);
		addDockWidget(Qt::BottomDockWidgetArea, dock);
		return dock;
	};
	auto *downloads = new DownloadActivity(m_settings, DownloadStore::of(m_profile, m_downloadQueue), "panel", true, this);
	downloads->setMinimumSize(170, 80);
	downloads->layout()->setContentsMargins(6, 0, 2, 4);
	connect(downloads, &DownloadActivity::openImage, this, [this](const QSharedPointer<Image> &img) { openViewer({ img }, img, nullptr); });
	auto *log = new LogTab(this);
	log->setMinimumSize(170, 80);
	log->setCompact();
	m_downloadsDock = make("dockDownloads69", tr("Downloads"), "panelDownloads", downloads);
	m_logDock = make("dockLog69", tr("Log"), "panelLog", log);
	splitDockWidget(m_downloadsDock, m_logDock, Qt::Horizontal);
	resizeDocks({ m_downloadsDock, m_logDock }, { 560, 440 }, Qt::Horizontal);
	resizeDocks({ m_downloadsDock }, { 170 }, Qt::Vertical);

	QAction *next = nullptr;
	const QList<QAction*> actions = ui->menuView->actions();
	for (int i = 0; i + 1 < actions.count(); ++i) {
		if (actions[i] == ui->dockOptions->toggleViewAction()) {
			next = actions[i + 1];
		}
	}
	ui->menuView->insertAction(next, m_downloadsDock->toggleViewAction());
	ui->menuView->insertAction(next, m_logDock->toggleViewAction());
}

// The details are only useful with pictures
void MainWindow::updateWorkspacePage()
{
	if (!m_workspace || m_rail == nullptr) {
		return;
	}

	QWidget *page = ui->tabWidget->currentWidget();
	const bool pictures = page == nullptr || qobject_cast<SearchTab*>(page) != nullptr || qobject_cast<LikedTab*>(page) != nullptr;
	if (qobject_cast<LikedTab*>(page) != nullptr) {
		m_details->setPage(page);
	} else if (qobject_cast<SearchTab*>(page) != nullptr) {
		m_details->tabChanged(qobject_cast<SearchTab*>(page));
	}
	const bool narrow = width() < 1050;
	if (!narrow) {
		m_detailsForced = false;
	}
	const bool room = pictures && (!narrow || m_detailsForced);
	if (!room && !m_detailsDock->isHidden()) {
		m_detailsAutoHidden = true;
		m_detailsDock->hide();
	} else if (room && m_detailsAutoHidden) {
		m_detailsAutoHidden = false;
		m_detailsDock->show();
	}

	RailButton *button = m_railSearch;
	if (qobject_cast<FavoritesTab*>(page) != nullptr) {
		button = m_railFavorites;
	} else if (qobject_cast<LikedTab*>(page) != nullptr) {
		button = m_railLiked;
	} else if (qobject_cast<DownloadsTab*>(page) != nullptr) {
		button = m_railDownloads;
	} else if (qobject_cast<MonitorsTab*>(page) != nullptr) {
		button = m_railMonitors;
	} else if (qobject_cast<LogTab*>(page) != nullptr) {
		button = m_railLog;
	}
	m_rail->setCurrent(button);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
	QMainWindow::resizeEvent(event);
	if (m_workspace && isVisible()) {
		QTimer::singleShot(0, this, &MainWindow::updateWorkspacePage);
	}
}

QByteArray MainWindow::layoutState()
{
	if (m_detailsAutoHidden) {
		m_detailsAutoHidden = false;
		m_detailsDock->show();
	}
	return saveState(69);
}

// Search tabs in the order of the screen
QList<SearchTab*> MainWindow::orderedTabs() const
{
	QList<SearchTab*> tabs;
	for (int i = 0; i < ui->tabWidget->count(); ++i) {
		auto *tab = qobject_cast<SearchTab*>(ui->tabWidget->widget(i));
		if (tab != nullptr && m_tabs.contains(tab)) {
			tabs.append(tab);
		}
	}
	return tabs;
}

void MainWindow::setTabOrder(const QList<SearchTab*> &tabs)
{
	QList<int> places;
	for (SearchTab *tab : tabs) {
		places.append(ui->tabWidget->indexOf(tab));
	}
	std::sort(places.begin(), places.end());
	for (int i = 0; i < tabs.count(); ++i) {
		const int from = ui->tabWidget->indexOf(tabs[i]);
		if (from >= 0 && from != places[i]) {
			ui->tabWidget->tabBar()->moveTab(from, places[i]);
		}
	}
	m_tabSidebar->refresh();
	updateTabs();
}

// What the tags and the buttons of the details do, in this window or next to a picture in its own window
void MainWindow::connectDetails(DetailsPanel *details)
{
	connect(details, &DetailsPanel::open, this, &MainWindow::loadTagNoTab);
	connect(details, &DetailsPanel::openInNewTab, this, &MainWindow::loadTagTab);
	connect(details, &DetailsPanel::saveImage, this, &MainWindow::saveImage);
	connect(details, &DetailsPanel::previewTag, this, [this, details](const Tag &tag, Site *site) {
		auto *preview = new TagPreview(m_profile, tag, site, qobject_cast<SearchTab*>(ui->tabWidget->currentWidget()), orderedTabs(), details);
		connect(preview, &TagPreview::open, this, &MainWindow::loadTagNoTab);
		connect(preview, &TagPreview::openInNewTab, this, &MainWindow::loadTagTab);
		connect(preview, &TagPreview::changeSearch, details, &DetailsPanel::changeSearch);
		connect(preview, &TagPreview::goToTab, this, [this](SearchTab *tab) { ui->tabWidget->setCurrentWidget(tab); });
		preview->showAt(QCursor::pos());
	});
}

void MainWindow::saveImage(const QSharedPointer<Image> &img)
{
	auto *tab = qobject_cast<SearchTab*>(ui->tabWidget->currentWidget());
	if (tab != nullptr && tab->hasImage(img)) {
		tab->saveImage(img);
		return;
	}
	if (ImageActions::existingFiles(img, m_profile).isEmpty()) {
		ImageActions::save(m_profile, m_downloadQueue, img);
	}
}

void MainWindow::addToDownloads(const QSharedPointer<Image> &img)
{ m_downloadsTab->batchAddUnique(DownloadQueryImage(m_settings, img, img->parentSite())); }

ImageContextMenu *MainWindow::imageMenu(const QSharedPointer<Image> &img, const QList<QSharedPointer<Image>> &images, SearchTab *tab, QWidget *parent)
{
	auto *menu = new ImageContextMenu(m_profile, m_downloadQueue, img, this, tab, parent);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	const QPointer<SearchTab> safeTab = tab;
	connect(menu, &ImageContextMenu::openWindow, this, [this, img, images, safeTab]() { openWindow(images, img, safeTab); });
	return menu;
}

void MainWindow::openViewer(const QList<QSharedPointer<Image>> &images, const QSharedPointer<Image> &image, SearchTab *tab)
{
	if (m_viewer == nullptr) {
		m_viewer = new InlineViewer(m_profile, m_downloadQueue, ui->centralwidget);
		connect(m_viewer, &InlineViewer::imageChanged, m_details, &DetailsPanel::lockImage);
		connect(m_viewer, &InlineViewer::closed, m_details, &DetailsPanel::unlockImage);
		connect(m_viewer, &InlineViewer::closed, this, [this]() {
			// Back on the wall at the last picture
			if (currentWall() != nullptr && m_viewer->image() != nullptr) {
				currentWall()->focus();
				currentWall()->showImage(m_viewer->image().data(), Shortcuts::instance()->lastInputWasKeyboard());
			}
		});
		connect(m_viewer, &InlineViewer::queueRequested, this, &MainWindow::addToDownloads);
		connect(m_viewer, &InlineViewer::separateWindow, this, &MainWindow::openWindow);
		connect(m_viewer, &InlineViewer::contextMenu, this, [this](const QSharedPointer<Image> &img, const QPoint &pos) {
			imageMenu(img, m_viewer->images(), m_viewer->tab(), m_viewer)->popup(pos);
		});
	}
	if (m_viewer->isFull()) {
		m_viewer->toggleFull();
	}
	m_viewer->setGeometry(ui->centralwidget->rect());
	m_viewer->open(images, image, tab);
}

// A picture in its own window
void MainWindow::openWindow(const QList<QSharedPointer<Image>> &images, const QSharedPointer<Image> &image, SearchTab *tab)
{
	const bool reuse = m_settings->value("Viewer/singleWindow", false).toBool();

	// The original Grabber window
	if (!m_workspace || m_settings->value("Extras/originalWindow", false).toBool()) {
		auto *last = qobject_cast<ViewerWindow*>(m_lastWindow);
		if (reuse && last != nullptr) {
			last->reuse(images, image, image->parentSite());
			last->activateWindow();
			return;
		}
		auto *viewer = new ViewerWindow(images, image, image->parentSite(), m_profile, this, tab);
		if (tab != nullptr) {
			connect(viewer, SIGNAL(linkClicked(QString)), tab, SLOT(setTags(QString)));
		} else {
			connect(viewer, SIGNAL(linkClicked(QString)), this, SLOT(loadTagNoTab(QString)));
		}
		connect(viewer, SIGNAL(poolClicked(int, QString)), this, SLOT(addPoolTab(int, QString)));
		viewer->show();
		m_lastWindow = viewer;
		return;
	}

	auto *window = qobject_cast<SeparateViewer*>(m_lastWindow);
	if (window == nullptr || !reuse) {
		window = new SeparateViewer(m_profile, m_downloadQueue);
		window->setWindowIcon(windowIcon());
		connect(this, &MainWindow::destroyed, window, &QWidget::deleteLater);
		connectDetails(window->details());
		connect(window->details(), &DetailsPanel::open, this, [this]() {
			raise();
			activateWindow();
		});
		connect(window->viewer(), &InlineViewer::contextMenu, this, [this, window](const QSharedPointer<Image> &img, const QPoint &pos) {
			imageMenu(img, window->viewer()->images(), window->viewer()->tab(), window)->popup(pos);
		});
		connect(window->viewer(), &InlineViewer::queueRequested, this, &MainWindow::addToDownloads);
		m_lastWindow = window;
	}
	window->open(images, image, tab);
}

bool MainWindow::eventFilter(QObject *object, QEvent *event)
{
	if (object == ui->centralwidget && event->type() == QEvent::Resize && m_viewer != nullptr && !m_viewer->isFull()) {
		m_viewer->setGeometry(ui->centralwidget->rect());
	}
	return QMainWindow::eventFilter(object, event);
}

void MainWindow::goToSearch()
{
	auto *current = qobject_cast<SearchTab*>(ui->tabWidget->currentWidget());
	if (current != nullptr && m_tabs.contains(current)) {
		current->focusSearch();
	} else if (m_lastSearchTab != nullptr && m_tabs.contains(m_lastSearchTab)) {
		ui->tabWidget->setCurrentWidget(m_lastSearchTab);
	} else if (!m_tabs.isEmpty()) {
		ui->tabWidget->setCurrentWidget(m_tabs.first());
	} else {
		addTab();
	}
	updateWorkspacePage();
}

void MainWindow::sidebarMenu(SearchTab *tab)
{
	QMenu menu(this);
	menu.addAction(menuIcon69("lock"), tab->isLocked() ? tr("Unlock tab") : tr("Lock tab"), this, [this, tab]() {
		tab->setLocked(!tab->isLocked());
		updateTabTitle(tab);
		m_tabSidebar->refresh();
		updateTabs();
	});
	QAction *close = menu.addAction(menuIcon69("close"), tr("Close tab"), this, [tab]() { tab->close(); });
	close->setEnabled(!tab->isLocked());
	QAction *closeOthers = menu.addAction(tr("Close the other tabs"), this, [this, tab]() {
		int count = 0;
		for (SearchTab *other : qAsConst(m_tabs)) {
			count += other != tab && !other->isLocked() ? 1 : 0;
		}
		if (QMessageBox::question(this, tr("Close tabs"), tr("Close %n other tab(s)?", "", count), QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
			return;
		}
		ui->tabWidget->setCurrentWidget(tab);
		const QList<SearchTab*> tabs = m_tabs;
		for (SearchTab *other : tabs) {
			if (other != tab && !other->isLocked()) {
				other->close();
			}
		}
	});
	closeOthers->setEnabled(m_tabs.count() > 1);
	menu.addSeparator();
	menu.addAction(menuIcon69("plus"), tr("New tab"), this, [this]() { addTab(); });
	menu.addAction(tr("Add many tabs..."), this, &MainWindow::addTabs);
	menu.addAction(ui->actionRestoreLastClosedTab);
	menu.exec(QCursor::pos());
}

// ----------------------------------------------------------------------------------------------------

MainWindow::~MainWindow()
{
	delete ui;
	ui = nullptr;
}

// 69: line icons for the menus at the top
void MainWindow::setMenuIcons()
{
	const QList<QPair<QAction*, QString>> icons {
		{ ui->actionOptions, "gear" }, { ui->actionFolder, "folder" }, { ui->actionQuit, "exit" }, { ui->actionAboutGrabber, "info" }, { ui->actionAboutQt, "info" },
		{ ui->actionAddtab, "tabPlus" }, { ui->actionAddTabs, "stack" }, { ui->actionAddpooltab, "all" }, { ui->actionClosetab, "close" }, { ui->actionRestoreLastClosedTab, "undo" },
		{ ui->actionSettingsFolder, "folder" }, { ui->actionAboutWebsite, "browser" }, { ui->actionAboutReportBug, "bug" }, { ui->actionAboutGithub, "code" },
		{ ui->actionSaveDownloadsList, "saveAs" }, { ui->actionLoadDownloadsList, "file" }, { ui->actionDonatePaypal, "heart" }, { ui->actionDonatePatreon, "heart" },
	};
	for (const auto &pair : icons) {
		pair.first->setIcon(menuIcon69(pair.second));
	}
}

void MainWindow::focusSearch()
{
	auto *tab = dynamic_cast<SearchTab*>(ui->tabWidget->currentWidget());
	if (tab != nullptr) {
		tab->focusSearch();
	}
}

void MainWindow::onFirstLoad()
{
	// Save all default settings
	auto *ow = new OptionsWindow(m_profile, m_themeLoader, this);
	ow->save();
	ow->deleteLater();

	// Detect and Danbooru Downloader settings
	DanbooruDownloaderImporter ddImporter;
	if (ddImporter.isInstalled()) {
		int reponse = QMessageBox::question(this, "", tr("The Mozilla Firefox addon \"Danbooru Downloader\" has been detected on your system. Do you want to load its preferences?"), QMessageBox::Yes | QMessageBox::No);
		if (reponse == QMessageBox::Yes) {
			ddImporter.import(m_settings);
			return;
		}
	}

	// Open startup window
	auto *swin = new StartWindow(m_profile, this);
	connect(swin, &StartWindow::languageChanged, &m_languageLoader, &LanguageLoader::setLanguage);
	connect(swin, &StartWindow::settingsChanged, m_settingsDock, &SettingsDock::reset);
	connect(swin, &StartWindow::sourceChanged, this, &MainWindow::setSource);
	swin->show();
}

void MainWindow::addTab(const QString &tag, bool background, bool save, SearchTab *source, bool preload)
{
	auto *w = new TagTab(m_profile, m_downloadQueue, this);
	this->addSearchTab(w, background, save, source);

	if (!tag.isEmpty()) {
		w->setTags(tag, preload);
	} else {
		w->focusSearch();
	}
}
void MainWindow::addPoolTab(int pool, const QString &site, bool background, bool save, SearchTab *source)
{
	auto *w = new PoolTab(m_profile, m_downloadQueue, this);
	this->addSearchTab(w, background, save, source);

	if (!site.isEmpty()) {
		w->setSite(site);
	}
	if (pool != 0) {
		w->setPool(pool, site);
	} else {
		w->focusSearch();
	}
}
void MainWindow::addGalleryTab(Site *site, QSharedPointer<Image> gallery, bool background, bool save, SearchTab *source)
{
	auto *w = new GalleryTab(site, std::move(gallery), m_profile, m_downloadQueue, this);
	this->addSearchTab(w, background, save, source);
}
void MainWindow::addSearchTab(SearchTab *w, bool background, bool save, SearchTab *source)
{
	if (source != nullptr) {
		w->setSources(source->sources());
		w->setImagesPerPage(source->imagesPerPage());
		w->setColumns(source->columns());
		w->setPostFilter(source->postFilter());
	}
	connect(w, &SearchTab::batchAddGroup, m_downloadsTab, &DownloadsTab::batchAddGroup);
	connect(w, SIGNAL(batchAddUnique(DownloadQueryImage)), m_downloadsTab, SLOT(batchAddUnique(DownloadQueryImage)));
	connect(w, &SearchTab::titleChanged, this, &MainWindow::updateTabTitle);
	connect(w, &SearchTab::changed, this, &MainWindow::updateTabs);
	connect(w, &SearchTab::closed, this, &MainWindow::tabClosed);

	QString title = w->windowTitle();
	if (title.isEmpty()) {
		title = tr("New tab");
	}

	int pos = m_loaded ? ui->tabWidget->currentIndex() + (!m_tabs.isEmpty() ? 1 : 0) : m_tabs.count();
	int index = ui->tabWidget->insertTab(pos, w, title);
	m_tabs.append(w);

	m_tabSelector->updateCounter();
	if (m_workspace) {
		m_tabSidebar->addTab(w);
		connect(w, &SearchTab::imageHovered, m_details, &DetailsPanel::hoverImage);
	}

	auto *closeTab = new QPushButton(icon69("close", uiColors().dim), "", this);
		closeTab->setFlat(true);
		closeTab->resize(QSize(8, 8));
		connect(closeTab, &QPushButton::clicked, w, &SearchTab::close);
		ui->tabWidget->findChild<QTabBar*>()->setTabButton(index, QTabBar::RightSide, closeTab);

	if (!background) {
		ui->tabWidget->setCurrentIndex(index);
	}

	if (save) {
		saveTabs(m_profile->getPath() + "/tabs.json");
	}
}
void MainWindow::addTabs()
{
	const QString text = QInputDialog::getMultiLineText(this, tr("New tabs"), tr("Tabs"));
	const QStringList tags = text.trimmed().split('\n', Qt::SkipEmptyParts);

	for (int i = 0; i < tags.count(); i++) {
		const QString &tag = tags[i];
		const bool saveTabs = i == tags.count() - 1;
		addTab(tag, true, saveTabs, nullptr, false);
	}
}

bool MainWindow::saveTabs(const QString &filename)
{
	// 69: keep the order shown on the screen
	QList<SearchTab*> ordered;
	for (int i = 0; i < ui->tabWidget->count(); ++i) {
		auto *tab = qobject_cast<SearchTab*>(ui->tabWidget->widget(i));
		if (tab != nullptr && m_tabs.contains(tab)) {
			ordered.append(tab);
		}
	}
	if (ordered.count() == m_tabs.count()) {
		m_tabs = ordered;
	}

	return TabsLoader::save(filename, m_tabs, ui->tabWidget->currentWidget());
}
bool MainWindow::loadTabs(const QString &filename)
{
	QList<SearchTab*> tabs;
	QVariant currentTab;

	if (!TabsLoader::load(filename, tabs, currentTab, m_profile, m_downloadQueue, this)) {
		return false;
	}

	bool preload = m_settings->value("preloadAllTabs", false).toBool();
	for (auto *tab : qAsConst(tabs)) {
		addSearchTab(tab, true, false);
		if (!preload) {
			m_tabsWaitingForPreload.append(tab);
		}
	}

	m_forcedTab = currentTab;
	return true;
}
void MainWindow::tabTitleChanged()
{
	QObject *object = sender();
	QWidget *widget = qobject_cast<QWidget*>(object);
	if (widget != nullptr) {
		updateTabTitle(widget);
	}
}
void MainWindow::updateTabTitle(QWidget *widget)
{
	SearchTab *tab = qobject_cast<SearchTab*>(widget);
	int index = ui->tabWidget->indexOf(widget);
	const QString oldText = ui->tabWidget->tabText(index);
	const QString newText = widget->windowTitle() + (tab != nullptr && tab->isLocked() ? " 🔒" : "");
	if (newText != oldText) {
		ui->tabWidget->setTabText(index, newText);
	}
}
void MainWindow::updateTabs()
{
	if (m_loaded) {
		saveTabs(m_profile->getPath() + "/tabs.json");
	}
}
void MainWindow::tabClosed(SearchTab *tab)
{
	if (ui == nullptr) {
		return;
	}

	// Store closed tab information
	QJsonObject obj;
	tab->write(obj);
	m_closedTabs.push(obj);
	if (m_closedTabs.count() > CLOSED_TAB_HISTORY_MAX) {
		m_closedTabs.removeFirst();
	}

	ui->actionRestoreLastClosedTab->setEnabled(true);

	// 69: go to the next search tab, not to "Favorites" or "Log"
	if (m_loaded && ui->tabWidget->currentWidget() == tab && m_tabs.count() > 1) {
		const int index = ui->tabWidget->indexOf(tab);
		for (int distance = 1; distance < ui->tabWidget->count(); ++distance) {
			auto *before = qobject_cast<SearchTab*>(ui->tabWidget->widget(index - distance));
			auto *after = qobject_cast<SearchTab*>(ui->tabWidget->widget(index + distance));
			SearchTab *next = after != nullptr && m_tabs.contains(after) ? after : (before != nullptr && m_tabs.contains(before) ? before : nullptr);
			if (next != nullptr) {
				ui->tabWidget->setCurrentWidget(next);
				break;
			}
		}
	}

	m_tabs.removeAll(tab);
	m_tabsWaitingForPreload.removeAll(tab);
	if (m_currentTab == tab) {
		m_currentTab = nullptr;
	}
	m_tabSelector->updateCounter();
}
void MainWindow::restoreLastClosedTab()
{
	if (m_closedTabs.isEmpty()) {
		return;
	}

	QJsonObject infos = m_closedTabs.pop();
	SearchTab *tab = TabsLoader::loadTab(infos, m_profile, m_downloadQueue, this, true);
	addSearchTab(tab);

	ui->actionRestoreLastClosedTab->setEnabled(!m_closedTabs.isEmpty());
}
void MainWindow::currentTabChanged(int tab)
{
	Q_UNUSED(tab)

	if (m_viewer != nullptr && m_viewer->isVisible()) {
		m_viewer->closeViewer();
	}
	updateWorkspacePage();
	if (!m_loaded) {
		return;
	}

	setCurrentTab(ui->tabWidget->currentWidget());
}

void MainWindow::setCurrentTab(QWidget *widget)
{
	// Check if it's a special kind of tabs for analytics
	if (qobject_cast<DownloadsTab*>(widget) != nullptr) {
		Analytics::getInstance().sendScreenView("Downloads");
	} else if (qobject_cast<MonitorsTab*>(widget) != nullptr) {
		Analytics::getInstance().sendScreenView("Monitors");
	} else if (qobject_cast<LogTab*>(widget) != nullptr) {
		Analytics::getInstance().sendScreenView("Log");
	}

	// Handle "normal" search tabs
	auto *searchTab = qobject_cast<SearchTab*>(widget);
	if (searchTab != nullptr) {
		// The opening of the window does not always load all tabs, leaving some unloaded
		if (m_tabsWaitingForPreload.contains(searchTab)) {
			searchTab->load();
			m_tabsWaitingForPreload.removeAll(searchTab);
		}

		// Emit the event only if the tab actually changed
		if (m_currentTab != searchTab) {
			emit tabChanged(searchTab);
		}
		m_currentTab = searchTab;
		if (m_tabs.contains(searchTab)) {
			m_lastSearchTab = searchTab;
		}

		Analytics::getInstance().sendScreenView(searchTab->screenName());
	}
}

void MainWindow::closeCurrentTab()
{
	auto *currentTab = ui->tabWidget->currentWidget();
	auto *tab = dynamic_cast<SearchTab*>(currentTab);

	// Non-closable tabs have a maximum width of 16777214 (default: 16777215)
	if (tab != nullptr && !tab->isLocked() && currentTab->maximumWidth() != 16777214) {
		currentTab->close();
	}
}

void MainWindow::tabNext()
{ goToNextTab(1); }
void MainWindow::tabPrev()
{ goToNextTab(-1); }

void MainWindow::goToNextTab(int step)
{
	// 69: the pages (favorites, downloads...) have their own keys, the list on the left only has the searches
	const int count = m_workspace && !m_tabs.isEmpty() ? m_tabs.count() : ui->tabWidget->count();
	const int index = ui->tabWidget->currentIndex();
	if (index >= count) {
		goToSearch();
	} else {
		ui->tabWidget->setCurrentIndex((index + step + count) % count);
	}
}

void MainWindow::saveFolder()
{
	QString path = m_settings->value("Save/path").toString().replace("\\", "/");
	if (path.right(1) == "/") {
		path = path.left(path.length() - 1);
	}
	QDir dir(path);
	if (dir.exists()) {
		showInGraphicalShell(path);
	}
}
void MainWindow::openSettingsFolder()
{
	QDir dir(savePath(""));
	if (dir.exists()) {
		showInGraphicalShell(dir.absolutePath());
	}
}
void MainWindow::pruneSources()
{
	if (m_currentTab != nullptr) {
		m_currentTab->pruneSources();
	}
}


Site *MainWindow::getSelectedSiteOrDefault()
{
	if (m_selectedSites.isEmpty()) {
		return m_profile->getSites().first();
	}

	return m_selectedSites.first();
}


void MainWindow::changeEvent(QEvent *event)
{
	// Automatically re-translate UI on language change
	if (event->type() == QEvent::LanguageChange) {
		ui->retranslateUi(this);
	}
	// Minimize to tray
	else if (event->type() == QEvent::WindowStateChange && (windowState() & Qt::WindowMinimized)) {
		bool tray = m_settings->value("Monitoring/enableTray", false).toBool();
		bool minimizeToTray = m_settings->value("Monitoring/minimizeToTray", false).toBool();
		if (tray && minimizeToTray && m_trayIcon != nullptr && m_trayIcon->isVisible()) {
			QTimer::singleShot(250, this, SLOT(hide()));
		}
	}

	QMainWindow::changeEvent(event);
}

// Save tabs and settings on close
void MainWindow::closeEvent(QCloseEvent *event)
{
	const bool restarting = qApp->property("restart69").toBool();

	// Close to tray
	bool tray = m_settings->value("Monitoring/enableTray", false).toBool();
	bool closeToTray = m_settings->value("Monitoring/closeToTray", false).toBool();
	if (!restarting && tray && closeToTray && m_trayIcon != nullptr && m_trayIcon->isVisible() && !m_closeFromTray) {
		hide();
		event->ignore();
		return;
	}

	// Confirm before closing if there is a batch download or multiple tabs
	if (!restarting && m_settings->value("confirm_close", true).toBool() && (m_tabs.count() > 1 || m_downloadsTab->isDownloading())) {
		QMessageBox msgBox(this);
		msgBox.setText(tr("Are you sure you want to quit?"));
		msgBox.setIcon(QMessageBox::Warning);
		QCheckBox dontShowCheckBox(tr("Don't ask me again"));
		dontShowCheckBox.setCheckable(true);
		#if (QT_VERSION >= QT_VERSION_CHECK(5, 2, 0))
			msgBox.setCheckBox(&dontShowCheckBox);
		#else
			msgBox.addButton(&dontShowCheckBox, QMessageBox::ResetRole);
		#endif
		msgBox.addButton(QMessageBox::Yes);
		msgBox.addButton(QMessageBox::Cancel);
		msgBox.setDefaultButton(QMessageBox::Cancel);
		int response = msgBox.exec();

		// Don't close on "cancel"
		if (response != QMessageBox::Yes) {
			event->ignore();
			return;
		}

		// Remember checkbox
		if (dontShowCheckBox.checkState() == Qt::Checked) {
			m_settings->setValue("confirm_close", false);
		}
	}

	// End analytics session
	Analytics::getInstance().endSession();
	Analytics::getInstance().startSending();

	Mp4Converter::instance()->stop();

	log(QStringLiteral("Saving..."), Logger::Debug);
		saveSession();
		m_settings->setValue("crashed", false);
		m_settings->sync();
		QFile(m_settings->fileName()).copy(m_profile->getPath() + "/old/settings."+QString(VERSION)+".ini");
		m_profile->sync();
	DONE();
	m_loaded = false;

	// The windows of the pictures belong to this one
	for (QWidget *widget : QApplication::topLevelWidgets()) {
		if (qobject_cast<SeparateViewer*>(widget) != nullptr || qobject_cast<ViewerWindow*>(widget) != nullptr) {
			widget->close();
		}
	}

	// Ensore the tray icon is hidden quickly on close
	if (m_trayIcon != nullptr && m_trayIcon->isVisible()) {
		m_trayIcon->hide();
	}

	event->accept();
}

void MainWindow::options()
{
	log(QStringLiteral("Opening options window..."), Logger::Debug);

	auto *options = new OptionsWindow(m_profile, m_themeLoader, this);
	connect(options, &OptionsWindow::languageChanged, &m_languageLoader, &LanguageLoader::setLanguage);
	connect(options, &OptionsWindow::settingsChanged, m_settingsDock, &SettingsDock::reset);
	connect(options, &QDialog::accepted, this, &MainWindow::optionsClosed);
	connect(options, &OptionsWindow::restartNeeded, this, &MainWindow::restart);
	connect(options, &OptionsWindow::backupStarting, this, &MainWindow::saveSession);
	options->show();

	DONE();
}

// GIF, WebM and others which are already on the disk
void MainWindow::convertFolder()
{
	const QString folder = QFileDialog::getExistingDirectory(this, tr("Convert a folder to MP4"), m_settings->value("Save/path").toString());
	if (folder.isEmpty()) {
		return;
	}
	auto *watcher = new QFutureWatcher<QStringList>(this);
	connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher]() {
		watcher->deleteLater();
		QApplication::restoreOverrideCursor();
		const QStringList files = watcher->result();
		if (files.isEmpty()) {
			QMessageBox::information(this, tr("Convert to MP4"), tr("There are no GIF, animated pictures or videos to convert in this folder."));
			return;
		}
		const bool keep = m_settings->value("Save/Mp4/keepOriginal", false).toBool();
		const auto options = Mp4Converter::Options::read(m_settings);
		int already = 0;
		for (const QString &file : files) {
			already += file.endsWith(QLatin1String(".mp4"), Qt::CaseInsensitive) ? 1 : 0;
		}
		const QString sizes = (options.height > 0 ? "\n\n" + tr("Bigger videos become %1p.").arg(options.height) : QString()) + (already > 0 ? "\n\n" + tr("%1 of them are MP4 files already: they only get what is missing (size, thumbnail).").arg(already) : QString());
		const QString question = (files.count() == 1 ? tr("Convert 1 file to MP4?") : tr("Convert %1 files to MP4, also in the folders inside?").arg(files.count())) + sizes + "\n\n" + (keep ? tr("The original files stay there.") : tr("An original file is only deleted when its MP4 file is smaller and plays without an error. This can be changed in Options > Save > Format conversion."));
		if (QMessageBox::question(this, tr("Convert to MP4"), question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
			for (const QString &file : files) {
				Mp4Converter::instance()->add({ file, QString(), {}, nullptr });
			}
			ui->tabWidget->setCurrentWidget(m_downloadsTab);
		}
	});
	QApplication::setOverrideCursor(Qt::BusyCursor);
	const bool keep = m_settings->value("Save/Mp4/keepOriginal", false).toBool();
	const auto options = Mp4Converter::Options::read(m_settings);
	watcher->setFuture(QtConcurrent::run([folder, keep, options]() {
		QStringList files;
		QDirIterator it(folder, { "*.gif", "*.webp", "*.png", "*.apng", "*.avif", "*.webm", "*.mkv", "*.avi", "*.mov", "*.m4v", "*.flv", "*.wmv", "*.mpg", "*.mpeg", "*.ts", "*.3gp", "*.ogv", "*.mp4" }, QDir::Files, QDirIterator::Subdirectories);
		while (it.hasNext()) {
			const QString file = it.next();
			const bool converted = keep && it.fileInfo().suffix().toLower() != QLatin1String("mp4") && QFile::exists(it.fileInfo().path() + "/" + it.fileInfo().completeBaseName() + ".mp4"); // the last time
			if (!converted && Mp4Converter::hasWork(file, options)) {
				files.append(QDir::toNativeSeparators(file));
			}
		}
		return files;
	}));
}

// JPG, PNG and others which are already on the disk
void MainWindow::convertPictureFolder()
{
	const QString folder = QFileDialog::getExistingDirectory(this, tr("Convert a folder of pictures"), m_settings->value("Save/path").toString());
	if (folder.isEmpty()) {
		return;
	}
	const auto options = PictureConverter::Options::read(m_settings);
	const QString name = options.type == QLatin1String("jpg") ? QStringLiteral("JPG") : QStringLiteral("WebP");
	auto *watcher = new QFutureWatcher<QStringList>(this);
	connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher, options, name]() {
		watcher->deleteLater();
		QApplication::restoreOverrideCursor();
		const QStringList files = watcher->result();
		if (files.isEmpty()) {
			QMessageBox::information(this, tr("Convert to %1").arg(name), tr("There are no pictures to convert in this folder."));
			return;
		}
		const QString question = (files.count() == 1 ? tr("Convert 1 picture to %1?").arg(name) : tr("Convert %1 pictures to %2, also in the folders inside?").arg(files.count()).arg(name))
			+ "\n\n" + (options.quality == PictureConverter::lossless && options.type == QLatin1String("webp") ? tr("Quality: lossless.") : tr("Quality: %1.").arg(options.quality))
			+ "\n\n" + (options.keepOriginal ? tr("The original files stay there.") : tr("An original file is only deleted when the new file is smaller and opens correctly. This can be changed in Options > Save > Format conversion."));
		if (QMessageBox::question(this, tr("Convert to %1").arg(name), question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
			for (const QString &file : files) {
				Mp4Converter::instance()->add({ file, QString(), {}, nullptr });
			}
			ui->tabWidget->setCurrentWidget(m_downloadsTab);
		}
	});
	QApplication::setOverrideCursor(Qt::BusyCursor);
	watcher->setFuture(QtConcurrent::run([folder, options]() {
		QStringList files;
		QDirIterator it(folder, { "*.jpg", "*.jpeg", "*.jfif", "*.png", "*.bmp", "*.tif", "*.tiff", "*.tga" }, QDir::Files, QDirIterator::Subdirectories);
		while (it.hasNext()) {
			const QString file = it.next();
			const bool converted = options.keepOriginal && QFile::exists(it.fileInfo().path() + "/" + it.fileInfo().completeBaseName() + "." + options.type); // the last time
			if (!converted && PictureConverter::hasWork(file, options)) {
				files.append(QDir::toNativeSeparators(file));
			}
		}
		return files;
	}));
}

void MainWindow::saveSession()
{
	m_downloadsTab->saveLinkList(m_profile->getPath() + "/restore.igl");
	saveTabs(m_profile->getPath() + "/tabs.json");
	m_settings->setValue(m_workspace ? "state69" : "state", m_workspace ? layoutState() : saveState());
	m_settings->setValue("geometry", saveGeometry());
	m_settings->sync();
	if (m_workspace) {
		updateWorkspacePage(); // layoutState() can show the details
	}
}

// Close and start again, see main.cpp
void MainWindow::restart()
{
	qApp->setProperty("restart69", true);
	QTimer::singleShot(0, this, [this]() {
		close();
		qApp->quit();
	});
}

void MainWindow::optionsClosed()
{
	WallTile::setButtons(ImageActions::shownButtons(m_settings), m_settings->value("Interface/tileCheck", true).toBool());
	WallTile::setMarks(m_settings->value("Interface/markStyle", 0).toInt(), QColor(m_settings->value("Interface/markDownloaded", "#35b8ff").toString()), QColor(m_settings->value("Interface/markLiked", "#ff5b7f").toString()));
	for (SearchTab *tab : qAsConst(m_tabs)) {
		tab->optionsChanged();
		tab->updateCheckboxes();
	}
	if (m_railLock != nullptr) {
		m_railLock->setVisible(LockScreen::hasPassword(m_settings));
	}
}

void MainWindow::setSource(const QString &site)
{
	if (!m_profile->getSites().contains(site)) {
		return;
	}

	m_selectedSites.clear();
	m_selectedSites.append(m_profile->getSites().value(site));

	if (m_tabs.isEmpty()) {
		return;
	}

	m_tabs.first()->saveSources(m_selectedSites);
}

void MainWindow::aboutWebsite()
{
	QDesktopServices::openUrl(QUrl(QString(PROJECT_WEBSITE_URL) + "/"));
}
void MainWindow::aboutGithub()
{
	QDesktopServices::openUrl(QUrl(PROJECT_GITHUB_URL));
}
void MainWindow::aboutReportBug()
{
	QDesktopServices::openUrl(QUrl(QString(PROJECT_GITHUB_URL) + "/issues/new/choose"));
}
void MainWindow::aboutDonatePaypal()
{
	QDesktopServices::openUrl(QUrl(PROJECT_DONATE_PAYPAL_URL));
}
void MainWindow::aboutDonatePatreon()
{
	QDesktopServices::openUrl(QUrl(PROJECT_DONATE_PATREON_URL));
}

void MainWindow::aboutAuthor()
{
	AboutWindow *aw = new AboutWindow(QString(VERSION), this);
	aw->show();
}

void MainWindow::blacklistFix()
{
	auto *win = new BlacklistFix1(getSelectedSiteOrDefault(), m_profile, this);
	win->show();
}
void MainWindow::emptyDirsFix()
{
	auto *win = new EmptyDirsFix1(m_profile, this);
	win->show();
}
void MainWindow::md5FixOpen()
{
	auto *win = new Md5Fix(m_profile, this);
	win->show();
}
void MainWindow::renameExisting()
{
	auto *win = new RenameExisting1(getSelectedSiteOrDefault(), m_profile, this);
	win->show();
}
void MainWindow::utilTagLoader()
{
	auto *win = new TagLoader(m_profile);
	win->show();
}
void MainWindow::utilMd5DatabaseConverter()
{
	auto *win = new Md5DatabaseConverter(m_profile);
	win->show();
}

void MainWindow::tabContextMenuRequested(const QPoint &pos)
{
	Q_UNUSED(pos)

	int tabIndex = ui->tabWidget->tabBar()->tabAt(pos);

	auto *menu = new QMenu(this);
	if (tabIndex != -1) {
		auto *tab = dynamic_cast<SearchTab*>(ui->tabWidget->widget(tabIndex));
		if (tab != nullptr && tab->maximumWidth() != 16777214) {
			if (tab->isLocked()) {
				menu->addAction(menuIcon69("lock"), tr("Unlock tab"), [this, tab]() {
					tab->setLocked(false);
					updateTabTitle(tab);
				});
			} else {
				menu->addAction(menuIcon69("lock"), tr("Lock tab"), [this, tab]() {
					tab->setLocked(true);
					updateTabTitle(tab);
				});
			}
			menu->addSeparator();
		}
	}
	menu->addAction(ui->actionAddtab);
	menu->addAction(ui->actionRestoreLastClosedTab);
	menu->exec(QCursor::pos());
}



void MainWindow::loadMd5(const QString &path, bool newTab, bool background, bool save, SearchTab *source)
{
	QFile file(path);
	if (file.open(QFile::ReadOnly)) {
		QString md5 = QCryptographicHash::hash(file.readAll(), QCryptographicHash::Md5).toHex();
		file.close();

		loadTag("md5:" + md5, newTab, background, save, source);
	}
}
void MainWindow::loadTag(const QString &tag, bool newTab, bool background, bool save, SearchTab *source)
{
	if (tag.startsWith("http://") || tag.startsWith("https://")) {
		QDesktopServices::openUrl(tag);
		return;
	}

	// 69: the order of m_tabs is not the order of the tab bar, so use the tab itself (the wrong tab could change)
	auto *current = qobject_cast<SearchTab*>(ui->tabWidget->currentWidget());
	if (newTab || m_tabs.isEmpty()) {
		addTab(tag, background, save, source);
	} else if (current != nullptr && m_tabs.contains(current)) {
		current->setTags(tag);
	} else {
		addTab(tag, false, save, source);
	}
}
void MainWindow::loadTagTab(const QString &tag)
{ loadTag(tag.isEmpty() ? m_link : QUrl::fromPercentEncoding(tag.toUtf8()), true); }
void MainWindow::loadTagNoTab(const QString &tag)
{ loadTag(tag.isEmpty() ? m_link : QUrl::fromPercentEncoding(tag.toUtf8()), false); }


void MainWindow::trayIconActivated(QSystemTrayIcon::ActivationReason reason)
{
	if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
		showNormal();
	}
}

void MainWindow::trayMessageClicked()
{
	// No op
}

void MainWindow::trayClose()
{
	m_closeFromTray = true;
	close();
	m_closeFromTray = false;
}


void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
	const QMimeData *mimeData = event->mimeData();

	// Drop a text containing a URL
	if (mimeData->hasText()) {
		QString url = mimeData->text();
		if (isUrl(url)) {
			event->acceptProposedAction();
			return;
		}
	}

	// Drop URLs
	if (mimeData->hasUrls()) {
		QList<QUrl> urlList = mimeData->urls();
		for (int i = 0; i < urlList.size() && i < 32; ++i) {
			QString path = urlList.at(i).toLocalFile();
			QFileInfo fileInfo(path);
			if (fileInfo.exists() && fileInfo.isFile()) {
				event->acceptProposedAction();
				return;
			}
		}
	}
}

void MainWindow::dropEvent(QDropEvent *event)
{
	const QMimeData *mimeData = event->mimeData();

	// Drop a text containing a URL
	if (mimeData->hasText()) {
		QString url = mimeData->text();
		if (isUrl(url)) {
			QEventLoop loopLoad;
			NetworkReply *reply = m_networkManager.get(QNetworkRequest(QUrl(url)));
			connect(reply, &NetworkReply::finished, &loopLoad, &QEventLoop::quit);
			loopLoad.exec();

			if (reply->error() == NetworkReply::NetworkError::NoError) {
				QString md5 = QCryptographicHash::hash(reply->readAll(), QCryptographicHash::Md5).toHex();
				loadTag("md5:" + md5, true, false);
			}
			return;
		}
	}

	// Drop URLs
	if (mimeData->hasUrls()) {
		QList<QUrl> urlList = mimeData->urls();
		for (int i = 0; i < urlList.size() && i < 32; ++i) {
			const QString local = urlList.at(i).toLocalFile();
			if (QFileInfo(local).suffix() == "igl") {
				m_downloadsTab->loadLinkList(local);
			} else {
				loadMd5(local, true, false);
			}
		}
	}
}
