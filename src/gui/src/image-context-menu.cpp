#include "image-context-menu.h"
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFontMetrics>
#include <QSettings>
#include "extras69.h"
#include "functions.h"
#include "helpers.h"
#include "main-window.h"
#include "models/image.h"
#include "models/profile.h"
#include "reverse-search/reverse-search-engine.h"
#include "reverse-search/reverse-search-loader.h"
#include "tabs/search-tab.h"
#include "ui/menu-row.h"
#include "ui/ui-colors.h"


ImageContextMenu::ImageContextMenu(Profile *profile, DownloadQueue *downloadQueue, QSharedPointer<Image> img, MainWindow *mw, SearchTab *tab, QWidget *parent)
	: QMenu(parent), m_profile(profile), m_downloadQueue(downloadQueue), m_settings(profile->getSettings()), m_image(std::move(img)), m_mainWindow(mw), m_tab(tab)
{
	m_files = ImageActions::existingFiles(m_image, m_profile);

	addQuickButtons();
	if (!m_image->isGallery()) {
		addAction(menuIcon69("saveAs"), tr("Save as..."), this, [this]() { ImageActions::saveAs(m_profile, m_downloadQueue, m_image, parentWidget(), m_watcher); });
		addFolders();
	}
	if (!m_files.isEmpty()) {
		addAction(menuIcon69("trash"), tr("Delete the downloaded file"), this, [this]() {
			m_image->remove(m_files);
			emit filesChanged();
		});
	}
	addSeparator();
	addCopy();
	addReverseSearch();
	if (!m_image->md5().isEmpty()) {
		addAction(menuIcon69("hash"), tr("Search MD5"), this, SLOT(searchMd5()));
	}
	if (m_tab != nullptr && m_tab->selectionCount() > 0) {
		addSeparator();
		const QPointer<SearchTab> selection = m_tab;
		addAction(menuIcon69("download"), tr("Download the %n selected", "", m_tab->selectionCount()), this, [selection]() {
			if (selection != nullptr) {
				selection->contextSaveSelected();
			}
		});
		addAction(menuIcon69("all"), tr("Show the selected pictures..."), this, [selection]() {
			if (selection != nullptr) {
				selection->showSelection();
			}
		});
	}
}

void ImageContextMenu::setWatcher(const ImageActions::Watcher &watcher)
{ m_watcher = watcher; }


void ImageContextMenu::addQuickButtons()
{
	auto *row = new MenuRow(this);

	Profile *profile = m_profile;
	DownloadQueue *queue = m_downloadQueue;
	const QSharedPointer<Image> image = m_image;
	const QPointer<SearchTab> tab = m_tab;

	if (m_files.isEmpty()) {
		row->add("download", tr("Download"), [this, profile, queue, image]() { ImageActions::save(profile, queue, image, m_watcher); });
	} else {
		row->add("check", tr("Already downloaded: show it in its folder"), [this]() { showInGraphicalShell(m_files.first()); }, QColor("#3fbf73"));
	}
	if (!m_image->isGallery()) {
		Extras69 *extras = Extras69::get(profile);
		const bool liked = extras->isLiked(image);
		row->add(liked ? "heartFull" : "heart", liked ? tr("Remove from liked pictures") : tr("Like"), [extras, image, liked, profile, queue, this]() {
			extras->setLiked(image, !liked);
			if (!liked && m_files.isEmpty() && profile->getSettings()->value("Extras/downloadOnLike", false).toBool()) {
				ImageActions::save(profile, queue, image, m_watcher);
			}
		}, liked ? QColor("#ff5b7f") : QColor());
		if (tab != nullptr) {
			const bool selected = tab->isSelected(image);
			row->add(selected ? "selected" : "select", selected ? tr("Unselect") : tr("Select"), [tab, image, selected]() {
				if (tab != nullptr) {
					tab->setSelected(image, !selected);
				}
			});
		}
		row->add("window", tr("Open in a new window"), [this]() { emit openWindow(); });
	}
	if (!m_image->pageUrl().isEmpty()) {
		row->add("browser", tr("Open in browser"), [image]() { QDesktopServices::openUrl(image->pageUrl()); });
	}
}

void ImageContextMenu::addFolders()
{
	QMenu *folders = addMenu(menuIcon69("folder"), tr("Save to folder"));
	const QStringList recent = ImageActions::recentFolders(m_settings);
	for (const QString &folder : recent) {
		// The end of the path is the useful part
		const QString text = fontMetrics().elidedText(folder, Qt::ElideLeft, 320);
		QAction *action = folders->addAction(menuIcon69("folder"), QString(text).replace('&', "&&"), this, [this, folder]() { ImageActions::saveTo(m_profile, m_downloadQueue, m_image, folder, m_watcher); });
		action->setToolTip(folder);
	}
	if (!recent.isEmpty()) {
		folders->addSeparator();
	}
	folders->addAction(menuIcon69("folderPlus"), tr("Other folder..."), this, [this]() { ImageActions::saveTo(m_profile, m_downloadQueue, m_image, ImageActions::askFolder(m_profile, parentWidget()), m_watcher); });
}

void ImageContextMenu::addCopy()
{
	QMenu *copy = addMenu(menuIcon69("copy"), tr("Copy"));
	auto text = [copy, this](const QString &icon, const QString &title, const QString &value) {
		if (!value.isEmpty()) {
			copy->addAction(menuIcon69(icon), title, this, [value]() { QApplication::clipboard()->setText(value); });
		}
	};
	if (!ImageActions::localFile(m_image, m_profile).isEmpty()) {
		if (!m_image->isVideo()) {
			copy->addAction(menuIcon69("image"), tr("Picture"), this, [this]() { ImageActions::copyPicture(m_image, m_profile); });
		}
		copy->addAction(menuIcon69("file"), tr("File"), this, [this]() { ImageActions::copyFile(m_image, m_profile); });
		copy->addSeparator();
	}
	text("tag", tr("Tags"), m_image->tagsString().join(' '));
	text("tag", tr("Tags with their type"), m_image->tagsString(true).join(' '));
	copy->addSeparator();
	text("link", tr("Link to the page"), m_image->pageUrl().toString());
	text("link", tr("Link to the file"), m_image->fileUrl().toString());
}

void ImageContextMenu::addReverseSearch()
{
	ReverseSearchLoader loader(m_settings);
	m_reverseSearchEngines = loader.getAllReverseSearchEngines();
	if (m_reverseSearchEngines.isEmpty()) {
		return;
	}
	QMenu *menu = addMenu(menuIcon69("search"), tr("Find this picture on"));
	for (int i = 0; i < m_reverseSearchEngines.count(); ++i) {
		const ReverseSearchEngine &engine = m_reverseSearchEngines[i];
		menu->addAction(engine.icon(), engine.name(), this, [this, i]() { reverseImageSearch(i); });
	}
}

void ImageContextMenu::searchMd5()
{
	m_mainWindow->addTab("md5:" + m_image->md5());
}

void ImageContextMenu::reverseImageSearch(int i)
{
	if (i < 0 || i >= m_reverseSearchEngines.count()) {
		return;
	}

	m_reverseSearchEngines[i].searchByUrl(m_image->fileUrl());
}
