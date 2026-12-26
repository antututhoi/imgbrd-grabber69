#ifndef SEARCH_TAB_H
#define SEARCH_TAB_H

#include <QCheckBox>
#include <QLabel>
#include <QLayout>
#include <QList>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalMapper>
#include <QSpinBox>
#include <QStackedWidget>
#include <QWidget>
#include "models/image.h"
#include "models/page-information.h"
#include "models/search-query/search-query.h"


class DownloadQueryGroup;
class DownloadQueryImage;
class DownloadQueue;
class Favorite;
class MainWindow;
class NetworkReply;
class Profile;
class ImagePreview;
class FixedSizeGridLayout;
class TextEdit;
class VerticalScrollArea;
class WallCursor;
class QFrame;
class QSlider;

class SearchTab : public QWidget
{
	Q_OBJECT

	protected:
		SearchTab(Profile *profile, DownloadQueue *downloadQueue, MainWindow *parent, QString screenName);

	public:
		~SearchTab() override;
		void init();
		virtual QList<Site*> sources();
		virtual QString tags() const = 0;
		const QList<Tag> &results() const;
		const QString &wiki() const;
		int imagesPerPage() const;
		int columns() const;
		QStringList postFilter(bool includeGlobal = false) const;
		virtual void setTags(const QString &tags, bool preload = true) = 0;
		virtual bool validateImage(const QSharedPointer<Image> &img, QString &error);
		virtual void setSources(const QList<Site*> &sources);
		void setImagesPerPage(int ipp);
		void setColumns(int columns);
		void setPostFilter(const QStringList &postFilter);
		virtual QList<Site*> loadSites() const;
		virtual void onLoad();
		virtual void write(QJsonObject &json) const = 0;
		const QString &screenName() const;
		bool isLocked() const;
		void setLocked(bool locked);

		// 69: new layout
		QPixmap tabPicture() const;
		QPixmap pictureOf(const QSharedPointer<Image> &img) const;
		bool hasImage(const QSharedPointer<Image> &img) const;
		int resultsTotal() const;
		QString sitesLabel() const;
		void saveImage(const QSharedPointer<Image> &img);
		bool eventFilter(QObject *object, QEvent *event) override;

		// 69: the selection stays when the page changes, until it is cleared or used
		const QList<QSharedPointer<Image>> &selection() const;
		int selectionCount() const;
		bool isSelected(const QSharedPointer<Image> &img) const;
		void setSelected(const QSharedPointer<Image> &img, bool selected);
		void toggleSelected(const QSharedPointer<Image> &img);

		// 69: shortcuts
		WallCursor *wallCursor() const;
		bool canRunShortcut(const QString &id) const;
		void runShortcut(const QString &id);
		void selectRange(const QSharedPointer<Image> &img); // from the last one to this one
		void zoomWall(int direction);
		void applyShape();

	protected:
		void setSelectedSources(QSettings *settings);
		void setTagsFromPages(const QMap<QString, QList<QSharedPointer<Page>>> &pages);
		void addHistory(const SearchQuery &query, int page, int ipp, int cols);
		QStringList reasonsToFail(Page *page, const QStringList &completion = QStringList(), QString *meant = nullptr);
		void clear();
		TextEdit *createAutocomplete(bool completer = true);
		QWidget *createImageThumbnail();
		FixedSizeGridLayout *createImagesLayout(QSettings *settings);
		virtual void thumbnailContextMenu(QMenu *menu, const QSharedPointer<Image> &img);
		QList<QSharedPointer<Page>> getPagesToDownload();
		QList<Site*> sourcesWithResults(bool eager = false);

	public slots:
		void contextSaveSelected();
		void clearSelection();
		void showSelection();
		void openInWindow(const QSharedPointer<Image> &img);

	protected slots:
		void setMergeResultsMode(bool merged);
		void setEndlessLoadingMode(bool enabled);
		void toggleSource(const QString &url);
		void setFavoriteImage(const QString &name);

	private:
		void setupWorkspace();
		void polishButtons();
		void setCompact(bool compact);
		void setWallWidth(int width, bool save = true);
		void updateSelection();
		void selectAll();
		QPushButton *buttonFor(const QString &id) const;
		void refreshSelected(const QSharedPointer<Image> &img); // same picture, loaded again
		QList<QSharedPointer<Image>> visibleImages(const QSharedPointer<Image> &img) const;
		void applyHide();
		void addLayout(QLayout *layout, int row, int column);

	public slots:
		// Sources
		void openSourcesWindow();
		void pruneSources();
		void saveSources(const QList<Site *> &sel, bool canLoad = true);
		void updateCheckboxes();
		// Zooms
		void openImage(int absolutePosition);
		void openImage(const QSharedPointer<Image> &image);
		// Pagination
		void firstPage();
		void previousPage();
		void nextPage();
		void lastPage();
		// Focus search field
		virtual void focusSearch() = 0;
		// Batch
		void getSel();
		// History
		void historyBack();
		void historyNext();
		// Results
		virtual void load() = 0;
		virtual void updateTitle() = 0;
		void loadTags(SearchQuery query);
		void endlessLoad();
		void loadPage();
		virtual void addResultsPage(Page *page, const QList<QSharedPointer<Image>> &images, bool merged, int filteredImages, const QString &noResultsMessage = nullptr);
		void setMergedLabelText(QLabel *txt, const QList<QSharedPointer<Image>> &images);
		virtual void setPageLabelText(QLabel *txt, Page *page, const QList<QSharedPointer<Image>> &images, int filteredImages, const QString &noResultsMessage = nullptr);
		void addResultsImage(const QSharedPointer<Image> &img, Page *page, bool merge = false);
		void finishedLoadingPreview();
		// Merged
		QList<QSharedPointer<Image>> mergeResults(int page, const QList<QSharedPointer<Image>> &results);
		void addMergedMd5(int page, const QString &md5);
		bool containsMergedMd5(int page, const QString &md5);
		// Loading
		void finishedLoading(Page *page);
		void failedLoading(Page *page);
		void httpsRedirect(Page *page);
		void postLoading(Page *page, const QList<QSharedPointer<Image>> &images);
		void finishedLoadingTags(Page *page);
		void updatePaginationButtons(Page *page);
		// Image selection
		void toggleImage(int id, bool toggle, bool range);
		// Others
		void optionsChanged();

	signals:
		// Tab events
		void titleChanged(SearchTab*);
		void changed(SearchTab*);
		void closed(SearchTab*);

		// Batch
		void batchAddGroup(const DownloadQueryGroup &);
		void batchAddUnique(const DownloadQueryImage &);

		void tagsChanged();
		void previewsChanged();
		void imageHovered(const QSharedPointer<Image> &img, const QPixmap &pixmap);
		void wikiChanged();
		void selectionChanged();

	protected:
		Profile *m_profile;
		DownloadQueue *m_downloadQueue;
		QString m_screenName;
		PageInformation m_lastPageInformation;
		const QMap<QString, Site*> &m_sites;
		QMap<Image*, ImagePreview*> m_boutons;
		QList<QSharedPointer<Image>> m_selection;
		QStringList m_selectionKeys; // same order as m_selection
		QList<Site*> m_selectedSources;
		QSignalMapper *m_checkboxesSignalMapper;
		QList<QCheckBox*> m_checkboxes;
		QList<Favorite> &m_favorites;
		QList<Tag> m_tags;
		MainWindow *m_parent;
		QSettings *m_settings;
		QString m_wiki;
		QMap<Page*, QList<QSharedPointer<Image>>> m_validImages;
		QMap<QString, QMap<QString, QString>> m_lastUrls;
		bool m_isLocked = false;

		QStringList m_completion;
		QMap<ImagePreview*, QSharedPointer<Image>> m_thumbnailsLoading;
		QList<QSharedPointer<Image>> m_images;
		QMap<QString, QList<QSharedPointer<Page>>> m_pages;
		QMap<QString, QSharedPointer<Page>> m_lastPages;
		QMap<Site*, QLabel*> m_siteLabels;
		QMap<Site*, QVBoxLayout*> m_siteLayouts;
		QMap<Page*, FixedSizeGridLayout*> m_layouts;
		int m_page;
		int m_pageMax;
		bool m_stop;
		int m_lastToggle = -1;
		bool m_endlessLoadingEnabled = false, m_endlessLoadingEnabledPast = false;
		int m_endlessLoadOffset = 0;
		bool m_pageMergedMode;

		// History
		bool m_from_history;
		int m_history_cursor;
		QList<QMap<QString, QString>> m_history;
		SearchQuery m_lastQuery;
		bool m_hasLastQuery = false;
		QList<QPair<int, QSet<QString>>> m_mergedMd5s;

		// 69: new layout
		bool m_workspace = false;
		bool m_compact = false;
		int m_wallWidth = 220;
		WallCursor *m_wallCursor = nullptr;
		QFrame *m_selectionBar = nullptr;
		QPushButton *m_selectionShow = nullptr;
		QSlider *m_wallSlider = nullptr;
		QPushButton *m_hideButton = nullptr;
		QPushButton *m_shapeButton = nullptr;

		// UI stuff
		TextEdit *m_postFiltering = nullptr;
		QCheckBox *ui_checkMergeResults = nullptr;
		QProgressBar *ui_progressMergeResults = nullptr;
		QStackedWidget *ui_stackedMergeResults = nullptr;
		QSpinBox *ui_spinPage = nullptr;
		QSpinBox *ui_spinImagesPerPage = nullptr;
		QSpinBox *ui_spinColumns = nullptr;
		QWidget *ui_widgetMeant = nullptr;
		QLabel *ui_labelMeant = nullptr;
		QGridLayout *ui_layoutResults = nullptr;
		QLayout *ui_layoutSourcesList = nullptr;
		QPushButton *ui_buttonHistoryBack = nullptr;
		QPushButton *ui_buttonHistoryNext = nullptr;
		QPushButton *ui_buttonNextPage = nullptr;
		QPushButton *ui_buttonLastPage = nullptr;
		QPushButton *ui_buttonGetAll = nullptr;
		QPushButton *ui_buttonGetPage = nullptr;
		QPushButton *ui_buttonGetSel = nullptr;
		QPushButton *ui_buttonFirstPage = nullptr;
		QPushButton *ui_buttonPreviousPage = nullptr;
		QPushButton *ui_buttonEndlessLoad = nullptr;
		VerticalScrollArea *ui_scrollAreaResults = nullptr;
};

#endif // SEARCH_TAB_H
