#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#define CLOSED_TAB_HISTORY_MAX 20

#include <QMainWindow>
#include <QPointer>
#include <QStack>
#include <QSystemTrayIcon>
#include <QVariant>
#include "language-loader.h"
#include "network/network-manager.h"
#include "shortcuts/shortcuts.h"


namespace Ui
{
	class MainWindow;
}


class SearchTab;
class DetailsPanel;
class FavoritesTab;
class FolderPanel;
class ImageContextMenu;
class InlineViewer;
class LikedTab;
class LockScreen;
class NavRail;
class QDockWidget;
class RailButton;
class TabSidebar;
class Profile;
class DownloadQueue;
class DownloadsTab;
class Image;
class LogTab;
class Favorite;
class MonitoringCenter;
class MonitorsTab;
class QSettings;
class SettingsDock;
class Site;
class TabSelector;
class Tag;
class ThemeLoader;
class WallCursor;

class MainWindow : public QMainWindow, public ShortcutHost
{
	Q_OBJECT

	public:
		explicit MainWindow(Profile *profile);
		~MainWindow() override;
		Ui::MainWindow *ui;
		Site *getSelectedSiteOrDefault();
		ImageContextMenu *imageMenu(const QSharedPointer<Image> &img, const QList<QSharedPointer<Image>> &images, SearchTab *tab, QWidget *parent); // 69: show it with popup()
		void saveImage(const QSharedPointer<Image> &img); // 69
		void addToDownloads(const QSharedPointer<Image> &img); // 69

		// 69: shortcuts, see main-window-shortcuts.cpp
		QStringList shortcutAreas(const ShortcutTrigger &trigger) override;
		bool canRunShortcut(const QString &id, const ShortcutTrigger &trigger) override;
		void runShortcut(const QString &id, const ShortcutTrigger &trigger) override;

	public slots:
		// Menus
		void options();
		void optionsClosed();
		void restart(); // 69
		void convertFolder(); // 69
		void convertPictureFolder();
		void saveSession(); // 69: tabs, layout, downloads list...
		void aboutAuthor();
		void aboutWebsite();
		void aboutGithub();
		void aboutReportBug();
		void aboutDonatePaypal();
		void aboutDonatePatreon();
		void saveFolder();
		void openSettingsFolder();
		void pruneSources();
		void blacklistFix();
		void emptyDirsFix();
		void md5FixOpen();
		void renameExisting();
		void utilTagLoader();
		void utilMd5DatabaseConverter();
		void changeEvent(QEvent *event) override;
		void resizeEvent(QResizeEvent *event) override;
		// Tabs
		void addTab(const QString &tag = "", bool background = false, bool save = true, SearchTab *source = nullptr, bool preload = true);
		void addPoolTab(int pool = 0, const QString &site = "", bool background = false, bool save = true, SearchTab *source = nullptr);
		void addGalleryTab(Site *site, QSharedPointer<Image> gallery, bool background = false, bool save = true, SearchTab *source = nullptr);
		void addSearchTab(SearchTab*, bool background = false, bool save = true, SearchTab *source = nullptr);
		void addTabs();
		void tabTitleChanged();
		void updateTabTitle(QWidget*);
		void tabClosed(SearchTab*);
		void restoreLastClosedTab();
		void currentTabChanged(int);
		void closeCurrentTab();
		bool saveTabs(const QString &filename);
		bool loadTabs(const QString &filename);
		void updateTabs();
		void focusSearch();
		void tabNext();
		void tabPrev();
		void goToNextTab(int step);
		void setCurrentTab(QWidget *widget);
		void openViewer(const QList<QSharedPointer<Image>> &images, const QSharedPointer<Image> &image, SearchTab *tab); // 69
		void openWindow(const QList<QSharedPointer<Image>> &images, const QSharedPointer<Image> &image, SearchTab *tab); // 69
		// Tag list
		void loadMd5(const QString &path, bool newTab = true, bool background = true, bool save = true, SearchTab *source = nullptr);
		void loadTag(const QString &tag, bool newTab = true, bool background = true, bool save = true, SearchTab *source = nullptr);
		void loadTagTab(const QString &tag);
		void loadTagNoTab(const QString &tag);
		// System tray
		void trayIconActivated(QSystemTrayIcon::ActivationReason reason);
		void trayMessageClicked();
		void trayClose();
		// Others
		void closeEvent(QCloseEvent *event) override;
		void onFirstLoad();
		void init(const QStringList &args, const QMap<QString, QString> &params);
		void parseArgs(const QStringList &args, const QMap<QString, QString> &params);
		void setSource(const QString &site);
		void initialLoginsFinished();
		void tabContextMenuRequested(const QPoint &pos);

		// Drag & drop
		void dragEnterEvent(QDragEnterEvent *event) override;
		void dropEvent(QDropEvent *event) override;

	signals:
		void tabChanged(SearchTab *tab);

	protected:
		void initialLoginsDone();

	private:
		// 69: new layout
		void setupWorkspace();
		void updateWorkspacePage();
		void goToSearch();
		void sidebarMenu(SearchTab *tab);
		QByteArray layoutState();
		void setTabOrder(const QList<SearchTab*> &tabs);
		void connectDetails(DetailsPanel *details);
		void setMenuIcons();
		void setupFolders();
		void setupInfoPanels();
		void setupShortcuts();
		void showShortcuts();
		void runWallShortcut(const QString &id, const ShortcutTrigger &trigger);
		WallCursor *currentWall() const;
		bool isViewerOpen() const;
		void focusPictures();
		void focusPart(int step);
		void openOptions(const QString &page);
		QList<SearchTab*> orderedTabs() const;
		bool eventFilter(QObject *object, QEvent *event) override;

	private:
		Profile *m_profile;
		QList<Favorite> &m_favorites;
		int m_waitForLogin;
		bool m_loaded;
		QVariant m_forcedTab;
		QSettings *m_settings;
		QString m_link;
		LanguageLoader m_languageLoader;
		SearchTab *m_currentTab;
		QList<SearchTab*> m_tabs, m_tabsWaitingForPreload;
		QList<Site*> m_selectedSites;
		FavoritesTab *m_favoritesTab;
		DownloadsTab *m_downloadsTab;
		MonitorsTab *m_monitorsTab;
		LogTab *m_logTab = nullptr;
		bool m_restore;
		QList<Tag> m_currentTags;
		QStack<QJsonObject> m_closedTabs;
		NetworkManager m_networkManager;
		TabSelector *m_tabSelector;
		DownloadQueue *m_downloadQueue;
		SettingsDock *m_settingsDock;
		ThemeLoader *m_themeLoader;

		// System tray
		QSystemTrayIcon *m_trayIcon;
		bool m_closeFromTray = false;
		MonitoringCenter *m_monitoringCenter;

		// 69: new layout
		bool m_workspace = false;
		bool m_detailsAutoHidden = false;
		bool m_detailsForced = false;
		NavRail *m_rail = nullptr;
		RailButton *m_railSearch = nullptr, *m_railFavorites = nullptr, *m_railDownloads = nullptr, *m_railMonitors = nullptr, *m_railLog = nullptr;
		TabSidebar *m_tabSidebar = nullptr;
		DetailsPanel *m_details = nullptr;
		QDockWidget *m_tabsDock = nullptr, *m_detailsDock = nullptr, *m_foldersDock = nullptr, *m_downloadsDock = nullptr, *m_logDock = nullptr;
		FolderPanel *m_folders = nullptr;
		QPointer<SearchTab> m_lastSearchTab;
		RailButton *m_railLiked = nullptr, *m_railLock = nullptr;
		LikedTab *m_likedTab = nullptr;
		InlineViewer *m_viewer = nullptr;
		QPointer<QWidget> m_lastWindow; // of a picture
		LockScreen *m_lock = nullptr;
};

#endif // MAIN_WINDOW_H
