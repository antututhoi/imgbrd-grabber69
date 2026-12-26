#ifndef IMAGE_CONTEXT_MENU_H
#define IMAGE_CONTEXT_MENU_H

#include <QList>
#include <QMenu>
#include <QPointer>
#include <QSharedPointer>
#include "image-actions.h"
#include "reverse-search/reverse-search-engine.h"


class DownloadQueue;
class Image;
class MainWindow;
class Profile;
class QSettings;
class SearchTab;

// 69: menu of a picture: round buttons for what is used all the time, then the rest
class ImageContextMenu : public QMenu
{
	Q_OBJECT

	public:
		// "tab" is where the picture can be selected, it can be null
		ImageContextMenu(Profile *profile, DownloadQueue *downloadQueue, QSharedPointer<Image> img, MainWindow *mw, SearchTab *tab, QWidget *parent = nullptr);
		void setWatcher(const ImageActions::Watcher &watcher);

	signals:
		void filesChanged(); // a file was deleted
		void openWindow();

	protected slots:
		void searchMd5();
		void reverseImageSearch(int i);

	private:
		void addQuickButtons();
		void addFolders();
		void addCopy();
		void addReverseSearch();

		Profile *m_profile;
		DownloadQueue *m_downloadQueue;
		QSettings *m_settings;
		QSharedPointer<Image> m_image;
		MainWindow *m_mainWindow;
		QPointer<SearchTab> m_tab;
		QStringList m_files;
		ImageActions::Watcher m_watcher;
		QList<ReverseSearchEngine> m_reverseSearchEngines;
};

#endif // IMAGE_CONTEXT_MENU_H
