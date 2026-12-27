#include "image-context-menu.h"
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFontMetrics>
#include <QSettings>
#include "external/mp4-converter.h"
#include "external/picture-converter.h"
#include "extras69.h"
#include "functions.h"
#include "helpers.h"
#include "main-window.h"
#include "models/image.h"
#include "models/profile.h"
#include "reverse-search/reverse-search-engine.h"
#include "reverse-search/reverse-search-loader.h"
#include "shortcuts/shortcuts.h"
#include "tabs/search-tab.h"
#include "ui/menu-row.h"
#include "ui/ui-colors.h"


ImageContextMenu::ImageContextMenu(Profile *profile, DownloadQueue *downloadQueue, QSharedPointer<Image> img, MainWindow *mw, SearchTab *tab, QWidget *parent)
	: QMenu(parent), m_profile(profile), m_downloadQueue(downloadQueue), m_settings(profile->getSettings()), m_image(std::move(img)), m_mainWindow(mw), m_tab(tab)
{
	m_files = ImageActions::existingFiles(m_image, m_profile);

	addQuickButtons();
	if (!m_image->isGallery()) {
		addAction(menuIcon69("saveAs"), Shortcuts::instance()->menuText(tr("Save as..."), "wall.saveAs"), this, [this]() { ImageActions::saveAs(m_profile, m_downloadQueue, m_image, parentWidget(), m_watcher); });
		addFolders();
	}
	const auto pictures = PictureConverter::Options::read(m_settings);
	const bool moving = !m_files.isEmpty() && Mp4Converter::isMoving(m_files.first());
	if (moving || (!m_files.isEmpty() && PictureConverter::hasWork(m_files.first(), pictures))) {
		const QString file = m_files.first();
		const QString md5 = m_image->md5();
		addAction(menuIcon69(moving ? "play" : "image"), moving ? tr("Convert the file to MP4") : (pictures.type == QLatin1String("jpg") ? tr("Convert the file to JPG") : tr("Convert the file to WebP")), this, [file, md5]() { Mp4Converter::instance()->add({ file, md5, {}, nullptr }); });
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
		addAction(menuIcon69("download"), Shortcuts::instance()->menuText(tr("Download the %n selected", "", m_tab->selectionCount()), "page.downloadSelected"), this, [selection]() {
			if (selection != nullptr) {
				selection->contextSaveSelected();
			}
		});
		addAction(menuIcon69("all"), Shortcuts::instance()->menuText(tr("Show the selected pictures..."), "page.showSelection"), this, [selection]() {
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
	auto keys = [](const QString &text, const QString &id) { return Shortcuts::instance()->withKeys(text, id); };

	Profile *profile = m_profile;
	DownloadQueue *queue = m_downloadQueue;
	const QSharedPointer<Image> image = m_image;
	const QPointer<SearchTab> tab = m_tab;

	if (m_files.isEmpty()) {
		row->add("download", keys(tr("Download"), "wall.download"), [this, profile, queue, image]() { ImageActions::save(profile, queue, image, m_watcher); });
	} else {
		row->add("check", tr("Already downloaded: show it in its folder"), [this]() { showInGraphicalShell(m_files.first()); }, QColor("#3fbf73"));
	}
	if (!m_image->isGallery()) {
		Extras69 *extras = Extras69::get(profile);
		const bool liked = extras->isLiked(image);
		row->add(liked ? "heartFull" : "heart", keys(liked ? tr("Remove from liked pictures") : tr("Like"), "wall.like"), [extras, image, liked, profile, queue, this]() {
			extras->setLiked(image, !liked);
			if (!liked && m_files.isEmpty() && profile->getSettings()->value("Extras/downloadOnLike", false).toBool()) {
				ImageActions::save(profile, queue, image, m_watcher);
			}
		}, liked ? QColor("#ff5b7f") : QColor());
		if (tab != nullptr) {
			const bool selected = tab->isSelected(image);
			row->add(selected ? "selected" : "select", keys(selected ? tr("Unselect") : tr("Select"), "wall.select"), [tab, image, selected]() {
				if (tab != nullptr) {
					tab->setSelected(image, !selected);
				}
			});
		}
		row->add("window", keys(tr("Open in a new window"), "wall.window"), [this]() { emit openWindow(); });
	}
	if (!m_image->pageUrl().isEmpty()) {
		row->add("browser", keys(tr("Open in browser"), "wall.browser"), [image]() { QDesktopServices::openUrl(image->pageUrl()); });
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
	folders->addAction(menuIcon69("folderPlus"), Shortcuts::instance()->menuText(tr("Other folder..."), "wall.saveTo"), this, [this]() { ImageActions::saveTo(m_profile, m_downloadQueue, m_image, ImageActions::askFolder(m_profile, parentWidget()), m_watcher); });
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
			copy->addAction(menuIcon69("image"), Shortcuts::instance()->menuText(tr("Picture"), "wall.copyPicture"), this, [this]() { ImageActions::copyPicture(m_image, m_profile); });
		}
		copy->addAction(menuIcon69("file"), Shortcuts::instance()->menuText(tr("File"), "wall.copyFile"), this, [this]() { ImageActions::copyFile(m_image, m_profile); });
		copy->addSeparator();
	}
	text("tag", Shortcuts::instance()->menuText(tr("Tags"), "wall.tags"), m_image->tagsString().join(' '));
	text("tag", tr("Tags with their type"), m_image->tagsString(true).join(' '));
	copy->addSeparator();
	text("link", Shortcuts::instance()->menuText(tr("Link to the page"), "wall.link"), m_image->pageUrl().toString());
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
