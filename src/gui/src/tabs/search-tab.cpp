#include "tabs/search-tab.h"
#include <QCompleter>
#include <QFrame>
#include <QHBoxLayout>
#include <QScrollBar>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QEventLoop>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QSet>
#include <QtMath>
#include <algorithm>
#include "downloader/download-query-image.h"
#include "downloader/download-queue.h"
#include "downloader/image-downloader.h"
#include "extras69.h"
#include "filename/filename.h"
#include "functions.h"
#include "helpers.h"
#include "image-context-menu.h"
#include "image-actions.h"
#include "logger.h"
#include "main-window.h"
#include "models/api/api.h"
#include "models/favorite.h"
#include "models/filtering/post-filter.h"
#include "models/page.h"
#include "models/profile.h"
#include "models/site.h"
#include "shortcuts/shortcuts.h"
#include "sources/sources-window.h"
#include "tabs/image-preview.h"
#include "ui/filter-popup.h"
#include "ui/fixed-size-grid-layout.h"
#include "ui/QBouton.h"
#include "ui/text-edit.h"
#include "ui/selection-popup.h"
#include "ui/ui-colors.h"
#include "ui/verticalscrollarea.h"
#include "ui/wall-cursor.h"
#include "ui/wall-shape.h"
#include "ui/wall-tile.h"

#define FIXED_IMAGE_WIDTH 150


SearchTab::SearchTab(Profile *profile, DownloadQueue *downloadQueue, MainWindow *parent, QString screenName)
	: QWidget(parent), m_profile(profile), m_downloadQueue(downloadQueue), m_screenName(std::move(screenName)), m_sites(profile->getSites()), m_favorites(profile->getFavorites()), m_parent(parent), m_settings(profile->getSettings()), m_pageMax(-1), m_stop(true), m_from_history(false), m_history_cursor(0)
{
	setAttribute(Qt::WA_DeleteOnClose);

	// Checkboxes
	m_checkboxesSignalMapper = new QSignalMapper(this);
	connect(m_checkboxesSignalMapper, &QSignalMapper::mappedString, this, &SearchTab::toggleSource);

	// Modifiers
	for (auto it = m_sites.constBegin(); it != m_sites.constEnd(); ++it) {
		Site *site = it.value();
		const QStringList modifiers = site->getApis().first()->modifiers();
		m_completion.append(modifiers);
	}
	m_completion.removeDuplicates();

	// Auto-complete list
	m_completion.append(profile->getAutoComplete());

	setSelectedSources(m_settings);
}

void SearchTab::init()
{
	m_endlessLoadingEnabled = true;
	m_endlessLoadOffset = 0;
	const QString infinite = m_settings->value("infiniteScroll", "disabled").toString();

	// Always hide scroll button before results are loaded
	if (ui_buttonEndlessLoad != nullptr) {
		ui_buttonEndlessLoad->hide();
	}

	if (infinite == "scroll") {
		connect(ui_scrollAreaResults, &VerticalScrollArea::endOfScrollReached, this, &SearchTab::endlessLoad);
	}

	if (infinite != "disabled" && ui_checkMergeResults != nullptr) {
		connect(ui_checkMergeResults, &QCheckBox::toggled, this, &SearchTab::setMergeResultsMode);
	}

	// Fill post-filter explicitely if necessary
	if (m_settings->value("globalPostFilterExplicit", false).toBool()) {
		QString globalPostFilter = m_settings->value("globalPostFilter").toString();
		m_postFiltering->setText(globalPostFilter);
	}

	// Every button can have its own shortcut
	for (const char *id : { "page.first", "page.previous", "page.next", "page.last", "page.back", "page.forward", "page.reload", "page.filter", "page.more", "page.sources", "page.monitor", "page.download", "page.downloadAll", "page.hide" }) {
		QPushButton *button = buttonFor(id);
		if (button != nullptr) {
			Shortcuts::bind(button, id);
		}
	}
}


// 69: new layout -------------------------------------------------------------------------------------

void SearchTab::setupWorkspace()
{
	m_wallWidth = qBound(110, m_settings->value("Interface/wallWidth", 220).toInt(), 520);

	// The scroll area must not add empty space around the wall
	if (ui_scrollAreaResults != nullptr) {
		ui_scrollAreaResults->viewport()->installEventFilter(this);
		ui_scrollAreaResults->installEventFilter(this);
	}
	installEventFilter(this);
	if (ui_scrollAreaResults != nullptr) {
		m_wallCursor = new WallCursor(ui_scrollAreaResults, [this]() {
			QList<ImagePreview*> previews;
			for (const auto &img : qAsConst(m_images)) {
				previews.append(m_boutons.value(img.data(), nullptr));
			}
			return previews;
		}, this);
	}

	// "Get selected" is in the selection bar
	if (ui_buttonGetSel != nullptr) {
		ui_buttonGetSel->hide();
	}

	// Picture size
	auto *fields = findChild<QHBoxLayout*>("layoutFields");
	if (fields != nullptr) {
		m_wallSlider = new QSlider(Qt::Horizontal, this);
		m_wallSlider->setObjectName("wallSlider");
		m_wallSlider->setRange(110, 520);
		m_wallSlider->setValue(m_wallWidth);
		m_wallSlider->setFixedWidth(110);
		m_wallSlider->setToolTip(tr("Picture size"));
		Shortcuts::bind(m_wallSlider, "wall.bigger");
		connect(m_wallSlider, &QSlider::valueChanged, this, [this](int value) { setWallWidth(value); });
		m_hideButton = new QPushButton(this);
		m_hideButton->setObjectName("hideButton");
		m_hideButton->setToolTip(tr("Hide some pictures (downloaded, AI, videos...)"));
		m_hideButton->setFocusPolicy(Qt::TabFocus);
		connect(m_hideButton, &QPushButton::clicked, this, [this]() {
			auto *popup = new HidePopup(m_profile, this);
			connect(popup, &HidePopup::changed, this, &SearchTab::applyHide);
			popup->showUnder(m_hideButton);
		});
		m_shapeButton = new QPushButton(this);
		m_shapeButton->setObjectName("shapeButton");
		m_shapeButton->setToolTip(tr("Shape of the pictures"));
		m_shapeButton->setFocusPolicy(Qt::TabFocus);
		Shortcuts::bind(m_shapeButton, "wall.shape");
		connect(m_shapeButton, &QPushButton::clicked, this, [this]() { WallShape::showMenu(m_shapeButton, m_settings, [this]() { applyShape(); }); });
		fields->addWidget(m_hideButton);
		fields->addWidget(m_shapeButton);
		fields->addSpacing(6);
		fields->addWidget(m_wallSlider);
	}

	// Bar shown when pictures are selected
	m_selectionBar = new QFrame(this);
	m_selectionBar->setObjectName("selectionBar");
	auto *layout = new QHBoxLayout(m_selectionBar);
	layout->setContentsMargins(8, 7, 8, 7);
	layout->setSpacing(6);
	auto addButton = [&](const QString &icon, const QString &text, const QString &tooltip, bool main, const QString &action) {
		auto *button = new QPushButton(icon69(icon, main ? uiColors().onAccent : uiColors().onTonal), text, m_selectionBar);
		button->setObjectName(main ? "selectionMain" : "selectionButton");
		button->setToolTip(tooltip);
		button->setFocusPolicy(Qt::TabFocus);
		Shortcuts::bind(button, action);
		layout->addWidget(button);
		return button;
	};
	m_selectionShow = addButton("all", QString(), tr("Show the selected pictures of every page"), false, "page.showSelection");
	connect(m_selectionShow, &QPushButton::clicked, this, &SearchTab::showSelection);
	connect(addButton("download", tr("Download"), tr("Download the selected pictures now"), true, "page.downloadSelected"), &QPushButton::clicked, this, &SearchTab::contextSaveSelected);
	connect(addButton("queue", tr("Add to list"), tr("Add the selected pictures to the Downloads page"), false, "page.queueSelected"), &QPushButton::clicked, this, &SearchTab::getSel);
	connect(addButton("selected", tr("This page"), tr("Select every picture on this page"), false, "page.selectAll"), &QPushButton::clicked, this, &SearchTab::selectAll);
	connect(addButton("close", QString(), tr("Clear the selection"), false, "page.clearSelection"), &QPushButton::clicked, this, &SearchTab::clearSelection);
	m_selectionBar->hide();

	polishButtons();
	applyShape();
	applyHide();
}

// Clean icons instead of "<<" or "O&k"
void SearchTab::polishButtons()
{
	auto setIcon = [this](const char *name, const QString &icon, const QString &tooltip) {
		auto *button = findChild<QPushButton*>(name);
		if (button == nullptr) {
			return;
		}
		button->setText(QString());
		button->setIcon(icon69(icon));
		button->setIconSize(QSize(18, 18));
		button->setMinimumWidth(30);
		button->setMaximumWidth(40);
		if (!tooltip.isEmpty() && button->toolTip().isEmpty()) {
			button->setToolTip(tooltip);
		}
		button->style()->unpolish(button);
		button->style()->polish(button);
	};
	setIcon("buttonFirstPage", "first", tr("First page"));
	setIcon("buttonPreviousPage", "left", tr("Previous page"));
	setIcon("buttonNextPage", "right", tr("Next page"));
	setIcon("buttonLastPage", "last", tr("Last page"));
	setIcon("buttonHistoryBack", "left", tr("Previous search"));
	setIcon("buttonHistoryNext", "right", tr("Next search"));
	setIcon("buttonTags", "search", tr("Search"));
	setIcon("buttonSearch", "filter", tr("Advanced search"));
	setIcon("pushButton", "tune", tr("More options"));

	// Do not stretch the other buttons on a wide window
	for (const char *name : { "buttonSourcesList", "buttonMonitor", "buttonGetpage", "buttonGetAll" }) {
		auto *button = findChild<QPushButton*>(name);
		if (button != nullptr) {
			button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
			if (!button->text().isEmpty()) {
				button->setProperty("fullText", button->text());
			}
		}
	}
	setCompact(width() < 715);
}

// Icons instead of texts for the buttons at the bottom when there is no room
void SearchTab::setCompact(bool compact)
{
	m_compact = compact;
	const QList<QPair<const char*, QString>> buttons { { "buttonSourcesList", "browser" }, { "buttonMonitor", "bell" }, { "buttonGetpage", "download" }, { "buttonGetAll", "stack" } };
	for (const auto &pair : buttons) {
		auto *button = findChild<QPushButton*>(pair.first);
		if (button == nullptr) {
			continue;
		}
		const QString text = button->property("fullText").toString();
		const QString wanted = compact ? QString() : text;
		if (button->text() == wanted && button->icon().isNull() != compact) {
			continue;
		}
		button->setText(wanted);
		button->setIcon(compact ? icon69(pair.second) : QIcon());
		button->setToolTip(compact ? QString(text).remove('&') : QString());
		button->style()->unpolish(button);
		button->style()->polish(button);
	}
}

WallCursor *SearchTab::wallCursor() const
{ return m_wallCursor; }

void SearchTab::zoomWall(int direction)
{ setWallWidth(m_wallWidth + 25 * direction); }

void SearchTab::applyShape()
{
	WallShape::apply(m_settings);
	if (m_shapeButton != nullptr) {
		WallShape::setIcon(m_shapeButton, m_settings);
	}
	for (FixedSizeGridLayout *layout : qAsConst(m_layouts)) {
		layout->setWallShape(WallShape::ratio(m_settings));
	}
	for (ImagePreview *preview : qAsConst(m_boutons)) {
		if (preview->tile() != nullptr) {
			preview->tile()->update();
		}
	}
}

void SearchTab::selectRange(const QSharedPointer<Image> &img)
{ toggleImage(m_images.indexOf(img), true, true); }

QPushButton *SearchTab::buttonFor(const QString &id) const
{
	static const QHash<QString, const char*> names {
		{ "page.first", "buttonFirstPage" }, { "page.previous", "buttonPreviousPage" }, { "page.next", "buttonNextPage" }, { "page.last", "buttonLastPage" },
		{ "page.back", "buttonHistoryBack" }, { "page.forward", "buttonHistoryNext" }, { "page.reload", "buttonTags" }, { "page.filter", "buttonSearch" },
		{ "page.more", "pushButton" }, { "page.sources", "buttonSourcesList" }, { "page.monitor", "buttonMonitor" }, { "page.download", "buttonGetpage" },
		{ "page.downloadAll", "buttonGetAll" },
	};
	if (id == QLatin1String("page.hide")) {
		return m_hideButton;
	}
	return names.contains(id) ? findChild<QPushButton*>(names.value(id)) : nullptr;
}

bool SearchTab::canRunShortcut(const QString &id) const
{
	if (id == QLatin1String("page.selectAll") || id == QLatin1String("page.reload")) {
		return true;
	}
	if (id.endsWith(QLatin1String("Selection")) || id.endsWith(QLatin1String("Selected"))) {
		return !m_selection.isEmpty();
	}
	const QPushButton *button = buttonFor(id);
	return button != nullptr && button->isEnabled() && button->isVisible();
}

void SearchTab::runShortcut(const QString &id)
{
	if (id == QLatin1String("page.selectAll")) {
		selectAll();
	} else if (id == QLatin1String("page.clearSelection")) {
		clearSelection();
	} else if (id == QLatin1String("page.showSelection")) {
		showSelection();
	} else if (id == QLatin1String("page.downloadSelected")) {
		contextSaveSelected();
	} else if (id == QLatin1String("page.queueSelected")) {
		getSel();
	} else if (id == QLatin1String("page.reload")) {
		load();
	} else if (buttonFor(id) != nullptr) {
		buttonFor(id)->click();
	}
}

void SearchTab::setWallWidth(int width, bool save)
{
	width = qBound(110, width, 520);
	if (save) {
		m_settings->setValue("Interface/wallWidth", width);
	}
	if (width == m_wallWidth) {
		return;
	}
	m_wallWidth = width;

	if (m_wallSlider != nullptr && m_wallSlider->value() != width) {
		const QSignalBlocker blocker(m_wallSlider);
		m_wallSlider->setValue(width);
	}
	for (FixedSizeGridLayout *layout : qAsConst(m_layouts)) {
		layout->setWall(width);
	}
}

void SearchTab::applyHide()
{
	if (m_hideButton == nullptr) {
		return;
	}
	int hidden = 0;
	for (ImagePreview *preview : qAsConst(m_boutons)) {
		hidden += preview->applyHide() ? 1 : 0;
	}
	for (FixedSizeGridLayout *layout : qAsConst(m_layouts)) {
		layout->invalidate();
	}

	const bool active = HidePopup::anyActive(m_profile);
	m_hideButton->setIcon(icon69(active ? "eyeOff" : "eye", active ? uiColors().onAccent : uiColors().onTonal));
	m_hideButton->setIconSize(QSize(18, 18));
	m_hideButton->setText(active && hidden > 0 ? QString::number(hidden) : QString());
	m_hideButton->setProperty("active", active);
	m_hideButton->style()->unpolish(m_hideButton);
	m_hideButton->style()->polish(m_hideButton);
}

const QList<QSharedPointer<Image>> &SearchTab::selection() const
{ return m_selection; }
int SearchTab::selectionCount() const
{ return m_selection.count(); }

// The same picture is a new object each time its page is loaded
static QString selectionKey(const QSharedPointer<Image> &img)
{
	const QString site = img->parentSite() != nullptr ? img->parentSite()->url() : QString();
	if (img->id() != 0) {
		return site + "/" + QString::number(img->id());
	}
	return !img->md5().isEmpty() ? img->md5() : site + "/" + img->url().toString();
}

bool SearchTab::isSelected(const QSharedPointer<Image> &img) const
{ return !img.isNull() && !m_selection.isEmpty() && m_selectionKeys.contains(selectionKey(img)); }

void SearchTab::setSelected(const QSharedPointer<Image> &img, bool selected)
{
	if (img.isNull()) {
		return;
	}
	const QString key = selectionKey(img);
	const int index = m_selectionKeys.indexOf(key);
	if (selected == (index >= 0)) {
		return;
	}
	if (selected) {
		m_selection.append(img);
		m_selectionKeys.append(key);
	} else {
		m_selection.removeAt(index);
		m_selectionKeys.removeAt(index);
	}
	for (ImagePreview *preview : qAsConst(m_boutons)) {
		if (preview->image() == img || selectionKey(preview->image()) == key) {
			preview->setChecked(selected);
		}
	}
	updateSelection();
}

void SearchTab::toggleSelected(const QSharedPointer<Image> &img)
{
	setSelected(img, !isSelected(img));
	m_lastToggle = m_images.indexOf(img); // where a range begins
}

void SearchTab::refreshSelected(const QSharedPointer<Image> &img)
{
	const int index = m_selection.isEmpty() ? -1 : m_selectionKeys.indexOf(selectionKey(img));
	if (index >= 0) {
		m_selection[index] = img;
	}
}

void SearchTab::clearSelection()
{
	if (m_selection.isEmpty()) {
		return;
	}
	m_selection.clear();
	m_selectionKeys.clear();
	for (ImagePreview *preview : qAsConst(m_boutons)) {
		preview->setChecked(false);
	}
	updateSelection();
}

void SearchTab::showSelection()
{
	if (m_selection.isEmpty()) {
		return;
	}
	auto *popup = new SelectionPopup(this, this);
	connect(popup, &SelectionPopup::openImage, this, [this](const QSharedPointer<Image> &img) {
		if (m_workspace && m_settings->value("Extras/inlineViewer", true).toBool()) {
			m_parent->openViewer(m_selection.contains(img) ? m_selection : QList<QSharedPointer<Image>> { img }, img, this);
		} else {
			m_parent->openWindow(m_selection.contains(img) ? m_selection : QList<QSharedPointer<Image>> { img }, img, this);
		}
	});
	QWidget *area = ui_scrollAreaResults != nullptr ? static_cast<QWidget*>(ui_scrollAreaResults) : this;
	popup->showOver(area, m_selectionBar != nullptr && m_selectionBar->isVisible() ? m_selectionBar->height() + 22 : 14);
}

void SearchTab::updateSelection()
{
	emit selectionChanged();
	if (ui_buttonGetSel != nullptr) {
		ui_buttonGetSel->setEnabled(!m_selection.isEmpty());
	}
	if (m_selectionBar == nullptr) {
		return;
	}

	const int count = m_selection.count();
	for (ImagePreview *preview : qAsConst(m_boutons)) {
		if (preview->tile() != nullptr) {
			preview->tile()->setSelecting(count > 0);
		}
	}

	if (count == 0) {
		m_selectionBar->hide();
		return;
	}
	m_selectionShow->setText(tr("%n selected", "", count));
	m_selectionBar->adjustSize();
	const QWidget *area = ui_scrollAreaResults != nullptr ? static_cast<QWidget*>(ui_scrollAreaResults) : this;
	const QPoint corner = area->mapTo(this, QPoint(0, 0));
	const int width = qMin(m_selectionBar->sizeHint().width(), qMax(60, area->width() - 8));
	m_selectionBar->setGeometry(corner.x() + (area->width() - width) / 2, corner.y() + area->height() - m_selectionBar->sizeHint().height() - 14, width, m_selectionBar->sizeHint().height());
	m_selectionBar->show();
	m_selectionBar->raise();
}

void SearchTab::selectAll()
{
	for (ImagePreview *preview : qAsConst(m_boutons)) {
		const QSharedPointer<Image> &img = preview->image();
		if (!img->isGallery() && !preview->isHidden() && !isSelected(img)) {
			m_selection.append(img);
			m_selectionKeys.append(selectionKey(img));
			preview->setChecked(true);
		}
	}
	updateSelection();
}

bool SearchTab::eventFilter(QObject *object, QEvent *event)
{
	if (m_workspace) {
		if (object == this) {
			if (event->type() == QEvent::LanguageChange) {
				QTimer::singleShot(0, this, &SearchTab::polishButtons);
			} else if (event->type() == QEvent::StyleChange) {
				// not directly: changing icons can trigger a new style change
				if (!property("polishing").toBool()) {
					setProperty("polishing", true);
					QTimer::singleShot(0, this, [this]() {
						polishButtons();
						setProperty("polishing", false);
					});
				}
			} else if (event->type() == QEvent::Resize && (width() < 715) != m_compact) {
				setCompact(width() < 715);
			} else if (event->type() == QEvent::Show) {
				setWallWidth(m_settings->value("Interface/wallWidth", 220).toInt(), false);
				applyShape();
				applyHide();
			}
		} else if (ui_scrollAreaResults != nullptr && event->type() == QEvent::Resize && object == ui_scrollAreaResults) {
			QTimer::singleShot(0, this, &SearchTab::updateSelection);
		}
	}
	return QWidget::eventFilter(object, event);
}

QPixmap SearchTab::tabPicture() const
{
	for (const auto &img : m_images) {
		const QPixmap pixmap = img->previewImage();
		if (!pixmap.isNull()) {
			return pixmap;
		}
	}
	return {};
}

bool SearchTab::hasImage(const QSharedPointer<Image> &img) const
{ return !img.isNull() && m_images.contains(img); }

QPixmap SearchTab::pictureOf(const QSharedPointer<Image> &img) const
{
	ImagePreview *preview = m_boutons.value(img.data(), nullptr);
	if (preview != nullptr && preview->tile() != nullptr && !preview->tile()->pixmap().isNull()) {
		return preview->tile()->pixmap();
	}
	return img.isNull() ? QPixmap() : const_cast<const Image*>(img.data())->previewImage();
}

int SearchTab::resultsTotal() const
{
	int total = -1;
	for (const auto &pages : m_pages) {
		if (!pages.isEmpty() && pages.first()->isValid() && pages.first()->imagesCount() > 0) {
			total = qMax(0, total) + pages.first()->imagesCount();
		}
	}
	return total;
}

QString SearchTab::sitesLabel() const
{
	const QList<Site*> sites = loadSites();
	if (sites.isEmpty()) {
		return tr("No source");
	}
	return sites.count() == 1 ? sites.first()->name() : tr("%n source(s)", "", sites.count());
}

void SearchTab::saveImage(const QSharedPointer<Image> &img)
{
	if (m_boutons.contains(img.data())) {
		m_boutons[img.data()]->saveImage();
	}
}

// ----------------------------------------------------------------------------------------------------

SearchTab::~SearchTab()
{
	m_pages.clear();
	m_images.clear();
	qDeleteAll(m_checkboxes);
	m_checkboxes.clear();

	for (QLayout *layout : qAsConst(m_siteLayouts)) {
		clearLayout(layout);
	}
	qDeleteAll(m_siteLayouts);
	m_siteLayouts.clear();
	m_layouts.clear();

	m_boutons.clear();
}


void SearchTab::setSelectedSources(QSettings *settings)
{
	QStringList sav = settings->value("sites").toStringList();
	for (const QString &key : sav) {
		if (!m_sites.contains(key)) {
			continue;
		}

		m_selectedSources.append(m_sites.value(key));
	}
}

void SearchTab::optionsChanged()
{
	log(QStringLiteral("Updating settings for tab \"%1\".").arg(windowTitle()), Logger::Debug);
	// ui->retranslateUi(this);

	if (m_selectionBar == nullptr && isWorkspace(m_settings)) {
		m_workspace = true;
		setupWorkspace();
	}

	ui_spinImagesPerPage->setValue(m_settings->value("limit", 20).toInt());
	ui_spinColumns->setValue(m_settings->value("columns", 1).toInt());

	/*QPalette p = ui->widgetResults->palette();
	p.setColor(ui->widgetResults->backgroundRole(), QColor(m_settings->value("serverBorderColor", "#000000").toString()));
	ui->widgetResults->setPalette(p);*/
	ui_layoutResults->setHorizontalSpacing(m_settings->value("Margins/main", 10).toInt());
}

void SearchTab::setTagsFromPages(const QMap<QString, QList<QSharedPointer<Page>>> &pages)
{
	// Tags for this page
	QList<Tag> tagList;
	QStringList tagsGot;
	for (const auto &ps : pages) {
		const auto page = ps.last();
		if (!page->isValid()) {
			continue;
		}

		QList<Tag> tags = page->tags();
 		m_completion.append(m_profile->addAutoComplete(tags));
		for (const Tag &tag : tags) {
			if (!tag.text().isEmpty()) {
				// If we already have this tag in the list, we increase its count
				if (tagsGot.contains(tag.text())) {
					const int index = tagsGot.indexOf(tag.text());
					tagList[index].setCount(tagList[index].count() + tag.count());
				} else {
					tagList.append(tag);
					tagsGot.append(tag.text());
				}
			}
		}
	}

	// We sort tags by frequency
	std::sort(tagList.begin(), tagList.end(), sortTagsByCount);

	m_tags = tagList;
	Extras69::get(m_profile)->rememberTypes(tagList);
	emit tagsChanged();
}

QStringList SearchTab::reasonsToFail(Page *page, const QStringList &completion, QString *meant)
{
	QStringList reasons = QStringList();

	// No valid API
	if (!page->isValid()) {
		reasons.append(tr("invalid or missing login information"));
		return reasons;
	}

	// Filtered images
	if (page->pageImageCount() > 0) {
		reasons.append(tr("all images filtered"));
		return reasons;
	}

	// If the request yielded no source, the server may be offline
	if (!page->hasSource()) {
		reasons.append(tr("server offline"));
	}

	// Some sources do not allow more than two tags per search
	if (page->search().count() > 2) {
		reasons.append(tr("too many tags"));
	}

	// Many sources don't allow browsing after page 1000
	if (page->page() > 1000) {
		reasons.append(tr("page too far"));
	}

	// Auto-correct
	if (meant != nullptr && !page->search().isEmpty()) {
		QMap<QString, QString> results, clean;
		QList<QChar> modifiers { '~', '-' };

		int c = 0;
		for (QString tag : page->search()) {
			QChar modifier;
			if (modifiers.contains(tag[0])) {
				modifier = tag[0];
				tag = tag.mid(1);
			}

			int lev = qCeil((tag.length() - 1) / 4.0);
			for (const QString &comp : completion) {
				// Ignore tags that are too long
				if (abs(comp.length() - tag.length()) > lev) {
					continue;
				}

				const int d = levenshtein(tag, comp);
				if (d < lev) {
					if (results[tag].isEmpty()) {
						c++;
					}
					results[tag] = "<b>" + comp + "</b>";
					clean[tag] = comp;
					lev = d;
				}
			}

			if (lev == 0) {
				results[tag] = tag;
				c--;
			}

			if (!modifier.isNull() && results.contains(tag)) {
				results[tag].prepend(modifier);
				if (clean.contains(tag)) {
					clean[tag].prepend(modifier);
				}
			}
		}

		if (c > 0) {
			QStringList res = results.values(), cl = clean.values();
			*meant = QString(R"(<a href="%1" style="text-decoration:none;">%2</a>)").arg(cl.join(" ").toHtmlEscaped(), res.join(" "));
		}
	}

	return reasons;
}

void SearchTab::clear()
{
	// Reset loading variables
	m_stop = true;
	m_pageMax = -1;
	m_endlessLoadOffset = 0;

	// Clear page details
	m_tags.clear();
	emit tagsChanged();
	m_wiki.clear();
	emit wikiChanged();

	// Clear layout
	for (int i = 0; i < ui_layoutResults->rowCount(); ++i) {
		ui_layoutResults->setRowMinimumHeight(i, 0);
	}
	for (QLayout *layout : qAsConst(m_siteLayouts)) {
		clearLayout(layout);
	}
	qDeleteAll(m_siteLayouts);
	m_siteLayouts.clear();
	m_layouts.clear();

	for (auto b : m_boutons) {
		b->deleteLater();
	}
	m_boutons.clear();

	qDeleteAll(m_siteLabels);
	m_siteLabels.clear();
	clearLayout(ui_layoutResults);

	// Abort current loadings
	for (const auto &pages : qAsConst(m_pages)) {
		for (const auto &page : pages) {
			page->abort();
			page->abortTags();
		}
	}
	for (auto it = m_thumbnailsLoading.constBegin(); it != m_thumbnailsLoading.constEnd(); ++it) {
		it.key()->abort();
	}

	m_pages.clear();
	m_images.clear();

	// The selection stays for the next page (the original layout can't show it), but Shift + click starts again
	if (m_selectionBar == nullptr) {
		clearSelection();
	}
	m_lastToggle = -1;
	m_thumbnailsLoading.clear();
	m_validImages.clear();
}

TextEdit *SearchTab::createAutocomplete(bool withCompleter)
{
	auto *ret = new TextEdit(m_profile, this);
	connect(ret, &TextEdit::returnPressed, this, &SearchTab::load);
	connect(ret, &TextEdit::addedFavorite, this, &SearchTab::setFavoriteImage);

	// Add auto-complete if necessary
	if (withCompleter && m_settings->value("autocompletion", true).toBool()) {
		auto *completer = new QCompleter(m_completion, ret);
		completer->setCaseSensitivity(Qt::CaseInsensitive);

		ret->setCompleter(completer);
	}

	return ret;
}

void SearchTab::setMergeResultsMode(bool merged)
{
	// Restore endless loading mode
	if (merged == m_pageMergedMode) {
		setEndlessLoadingMode(m_endlessLoadingEnabledPast);
	}
	// Disable endless loading
	else {
		m_endlessLoadingEnabledPast = m_endlessLoadingEnabled;
		setEndlessLoadingMode(false);
	}
}

void SearchTab::setEndlessLoadingMode(bool enabled)
{
	// Toggle endless loading button
	if (ui_buttonEndlessLoad != nullptr && m_settings->value("infiniteScroll", "disabled") == "button") {
		ui_buttonEndlessLoad->setVisible(enabled);
	}

	m_endlessLoadingEnabled = enabled;
}

void SearchTab::finishedLoading(Page *page)
{
	if (m_stop) {
		return;
	}

	m_lastPageInformation = page->pageInformation();

	// Filter images depending on tabs
	QList<QSharedPointer<Image>> validImages;
	int filteredImages = 0;
	QString error;
	for (const QSharedPointer<Image> &img : page->images()) {
		if (validateImage(img, error)) {
			validImages.append(img);
		} else if (!error.isEmpty()) {
			filteredImages++;
			log(error);
		}
	}
	m_validImages.insert(page, validImages);

	// Remove already existing images for merged results
	const bool merged = ui_checkMergeResults != nullptr && ui_checkMergeResults->isChecked();
	const QList<QSharedPointer<Image>> images = merged ? mergeResults(page->page(), validImages) : validImages;

	m_images.append(images);

	updatePaginationButtons(page);
	addResultsPage(page, images, merged, filteredImages);

	if (!m_settings->value("useregexfortags", true).toBool()) {
		setTagsFromPages(m_pages);
	}

	postLoading(page, images);
}

void SearchTab::failedLoading(Page *page)
{
	if (m_stop) {
		return;
	}

	const bool merged = ui_checkMergeResults != nullptr && ui_checkMergeResults->isChecked();
	addResultsPage(page, QList<QSharedPointer<Image>>(), merged, 0);

	postLoading(page, page->isValid() ? page->images() : QList<QSharedPointer<Image>>());
}

void SearchTab::httpsRedirect(Page *page)
{
	QSettings *settings = m_profile->getSettings();

	const QString action = settings->value("ssl_autocorrect", "ask").toString();
	bool setSsl = action == "always";

	if (action == "ask") {
		QMessageBox box(this);
		box.setWindowTitle(tr("HTTPS redirection detected"));
		box.setText(tr("An HTTP to HTTPS redirection has been detected for the website %1. Do you want to enable SSL on it? The recommended setting is 'yes'.").arg(page->site()->url()));
		QPushButton *yes = box.addButton(QMessageBox::Yes);
		QPushButton *always = box.addButton(tr("Always"), QMessageBox::YesRole);
		QPushButton *neverWebsite = box.addButton(tr("Never for that website"), QMessageBox::NoRole);
		QPushButton *never = box.addButton(tr("Never"), QMessageBox::NoRole);
		box.exec();

		if (box.clickedButton() == yes) {
			setSsl = true;
		} else if (box.clickedButton() == always) {
			setSsl = true;
			settings->setValue("ssl_autocorrect", "always");
		} else if (box.clickedButton() == neverWebsite) {
			page->site()->setSetting("ssl_never_correct", true, false);
		} else if (box.clickedButton() == never) {
			settings->setValue("ssl_autocorrect", "never");
		}
	}

	if (setSsl) {
		log(QStringLiteral("[%1] Enabling HTTPS").arg(page->site()->url()), Logger::Info);
		page->site()->setSetting("ssl", true, false);
	}
}

void SearchTab::postLoading(Page *page, const QList<QSharedPointer<Image>> &images)
{
	Q_UNUSED(page)

	m_page++;

	const bool merged = ui_checkMergeResults != nullptr && ui_checkMergeResults->isChecked();
	const bool finished = m_page == m_pages.count() || (merged && ui_progressMergeResults != nullptr && ui_progressMergeResults->value() == ui_progressMergeResults->maximum());

	if (merged) {
		// Increase the progress bar status
		if (ui_progressMergeResults != nullptr) {
			ui_progressMergeResults->setValue(ui_progressMergeResults->value() + 1);
		}

		// Hide progress bar when we load the last page
		if (ui_stackedMergeResults != nullptr && finished) {
			ui_stackedMergeResults->setCurrentIndex(1);
		}

		// Create the label when loading the first page
		if (m_page == 1 && m_siteLabels.isEmpty()) {
			auto *txt = new QLabel(this);
			txt->setOpenExternalLinks(true);
			setMergedLabelText(txt, m_images);
			m_siteLabels.insert(nullptr, txt);

			ui_layoutResults->addWidget(txt, 0, 0);
			ui_layoutResults->setRowMinimumHeight(0, txt->sizeHint().height() + 10);
		} else if (!m_siteLabels.isEmpty()) {
			setMergedLabelText(m_siteLabels[nullptr], m_images);
		}
	}

	// Load thumbnails
	for (const auto &img : images) {
		addResultsImage(img, page, merged);
	}
	applyHide();

	// Re-enable endless loading if all sources have reached the last page
	if (finished && page->isValid()) {
		bool allFinished = true;
		for (auto ps : qAsConst(m_pages)) {
			if (!ps.first()->isValid() || !ps.last()->isValid()) {
				continue;
			}
			const int pagesCount = ps.first()->pagesCount();
			const int imagesPerPage = ps.first()->imagesPerPage();
			if ((ps.last()->page() < pagesCount || pagesCount == -1) && ps.last()->pageImageCount() >= imagesPerPage) {
				allFinished = false;
			}
		}
		if (!allFinished) {
			setEndlessLoadingMode(true);
		}
	}

	ui_buttonGetAll->setDisabled(m_images.empty());
	ui_buttonGetPage->setDisabled(m_images.empty());
	ui_buttonGetSel->setDisabled(m_images.empty());
}

void SearchTab::updatePaginationButtons(Page *page)
{
	const int pageNum = ui_spinPage->value();

	// Update max page counter
	int pageCount = page->pagesCount();
	int maxPages = page->maxPagesCount();
	if (pageCount <= 0 && maxPages > 0) {
		pageCount = maxPages;
	}
	if (pageCount > m_pageMax || m_pageMax == -1) {
		m_pageMax = pageCount;
	}

	// Update page spinbox max value
	ui_spinPage->setMaximum(page->imagesCount() == -1 || page->pagesCount() == -1 ? 100000 : qMax(1, qMax(pageNum, m_pageMax)));

	// Enable/disable buttons
	ui_buttonNextPage->setEnabled(m_pageMax > pageNum || page->imagesCount() == -1 || page->pagesCount() == -1 || (page->imagesCount() == 0 && page->pageImageCount() > 0));
	ui_buttonLastPage->setEnabled(m_pageMax > pageNum || page->imagesCount() == -1 || page->pagesCount() == -1);
}

void SearchTab::finishedLoadingTags(Page *page)
{
	setTagsFromPages(m_pages);

	// Wiki
	if (!page->wiki().isEmpty()) {
		m_wiki = page->wiki();
		emit wikiChanged();
	}

	updatePaginationButtons(page);

	// Update image and page count
	QList<QSharedPointer<Image>> images;
	int filteredImages = 0;
	QString error;
	for (const QSharedPointer<Image> &img : page->images()) {
		if (validateImage(img, error)) {
			images.append(img);
		} else {
			filteredImages++;
		}
	}

	if (ui_checkMergeResults != nullptr && ui_checkMergeResults->isChecked() && m_siteLabels.contains(nullptr)) {
		setMergedLabelText(m_siteLabels[nullptr], m_images);
	} else if (m_siteLabels.contains(page->site())) {
		setPageLabelText(m_siteLabels[page->site()], page, images, filteredImages);
	}
}

void SearchTab::finishedLoadingPreview()
{
	auto *preview = qobject_cast<ImagePreview*>(sender());

	if (m_stop) {
		return;
	}

	// Try to find associated image
	QSharedPointer<Image> img;
	if (m_thumbnailsLoading.contains(preview)) {
		img = m_thumbnailsLoading[preview];
		m_thumbnailsLoading.remove(preview);
	} else {
		log(QStringLiteral("Could not find image related to loaded thumbnail"), Logger::Error);
		return;
	}

	// Download whitelist images on thumbnail view
	Blacklist whitelistedTags;
	for (const QString &tag : m_settings->value("whitelistedtags").toString().split(" ", Qt::SkipEmptyParts)) {
		whitelistedTags.add(tag);
	}
	QStringList detected = m_profile->getBlacklist().match(img->tokens(m_profile));
	QStringList whitelisted = whitelistedTags.match(img->tokens(m_profile));
	if (!whitelisted.isEmpty() && m_settings->value("whitelist_download", "image").toString() == "page") {
		bool download = false;
		if (!detected.isEmpty()) {
			const int answer = QMessageBox::question(this, "Grabber", tr("Some tags from the image are in the whitelist: %1. However, some tags are in the blacklist: %2. Do you want to download it anyway?").arg(whitelisted.join(", "), detected.join(", ")), QMessageBox::Yes | QMessageBox::Open | QMessageBox::No);
			if (answer == QMessageBox::Yes) {
				download = true;
			} else if (answer == QMessageBox::Open) {
				openImage(img);
			}
		} else {
			download = true;
		}

		if (download) {
			auto downloader = new ImageDownloader(m_profile, img, m_settings->value("Save/filename").toString(), m_settings->value("Save/path").toString(), 1, true, true, this);
			m_downloadQueue->add(DownloadQueue::Background, downloader);
		}
	}
}

/**
 * Get the proportion (from 0 to 1) of known tag types in a given image.
 */
double getImageKnownTagProportion(const QSharedPointer<Image> &img)
{
	if (img->tags().isEmpty()) {
		return 0;
	}

	int known = 0;
	for (const Tag &tag : img->tags()) {
		if (!tag.type().isUnknown()) {
			known++;
		}
	}

	return (static_cast<double>(known) / static_cast<double>(img->tags().count()));
}

QList<QSharedPointer<Image>> SearchTab::mergeResults(int page, const QList<QSharedPointer<Image>> &results)
{
	QMap<QString, double> pageMd5s;
	for (const QSharedPointer<Image> &img : qAsConst(m_images)) {
		QString md5 = img->md5();
		if (md5.isEmpty()) {
			continue;
		}

		const double proportion = getImageKnownTagProportion(img);
		pageMd5s[md5] = proportion;
		addMergedMd5(page, md5);
	}

	QMap<QString, int> imgMd5s;
	for (int i = 0; i < m_images.count(); ++i) {
		imgMd5s.insert(m_images[i]->md5(), i);
	}

	QList<QSharedPointer<Image>> ret;
	for (const QSharedPointer<Image> &img : results) {
		QString md5 = img->md5();
		const double proportion = getImageKnownTagProportion(img);

		if (md5.isEmpty() || ((!pageMd5s.contains(md5) || proportion > pageMd5s[md5]) && !containsMergedMd5(page, md5))) {
			if (pageMd5s.contains(md5) && proportion > pageMd5s[md5]) {
				m_images[imgMd5s[md5]] = img;
				pageMd5s[md5] = proportion;
			} else {
				ret.append(img);

				if (!md5.isEmpty()) {
					pageMd5s[md5] = proportion;
					addMergedMd5(page, md5);
				}
			}
		}
	}

	return ret;
}

void SearchTab::addMergedMd5(int page, const QString &md5)
{
	for (QPair<int, QSet<QString>> &pair : m_mergedMd5s) {
		if (pair.first == page) {
			pair.second.insert(md5);
			return;
		}
	}

	QSet<QString> set;
	set.insert(md5);
	m_mergedMd5s.append(QPair<int, QSet<QString>>(page, set));
}

bool SearchTab::containsMergedMd5(int page, const QString &md5)
{
	for (const QPair<int, QSet<QString>> &pair : qAsConst(m_mergedMd5s)) {
		// We only check the sets before the page was loaded
		if (pair.first == page) {
			break;
		}

		if (pair.second.contains(md5)) {
			return true;
		}
	}

	return false;
}

void SearchTab::addResultsPage(Page *page, const QList<QSharedPointer<Image>> &images, bool merged, int filteredImages, const QString &noResultsMessage)
{
	if (merged) {
		return;
	}

	const int pos = m_pages.keys().indexOf(page->website());
	if (pos < 0) {
		return;
	}

	const int page_x = pos % ui_spinColumns->value();
	const int page_y = (pos / ui_spinColumns->value()) * 2;

	Site *site = page->site();
	if (!m_siteLabels.contains(site)) {
		auto *txt = new QLabel(this);
		txt->setOpenExternalLinks(true);
		m_siteLabels.insert(site, txt);

		ui_layoutResults->addWidget(txt, page_y, page_x);
		ui_layoutResults->setRowMinimumHeight(page_y, txt->sizeHint().height() + 10);
	}
	setPageLabelText(m_siteLabels[site], page, images, filteredImages, noResultsMessage);

	if (m_siteLayouts.contains(page->site()) && m_pages.value(page->website()).count() == 1) {
		addLayout(m_siteLayouts[page->site()], page_y + 1, page_x);
	}
}
void SearchTab::setMergedLabelText(QLabel *txt, const QList<QSharedPointer<Image>> &images)
{
	int maxPage = 0;
	int sumImages = 0;
	int firstPage = ui_spinPage->value() + m_endlessLoadOffset;
	int lastPage = ui_spinPage->value() + m_endlessLoadOffset;

	for (const auto &ps : qAsConst(m_pages)) {
		const QSharedPointer<Page> first = ps.first();
		if (!first->isValid()) {
			continue;
		}

		const int imagesCount = first->imagesCount();
		if (imagesCount > 0) {
			sumImages += first->imagesCount();
		}

		for (const QSharedPointer<Page> &p : ps) {
			const int pagesCount = p->pagesCount();
			if (pagesCount > maxPage) {
				maxPage = pagesCount;
			}

			if (p->page() < firstPage) {
				firstPage = p->page();
			}
			if (p->page() > lastPage) {
				lastPage = p->page();
			}
		}
	}

	QString links;
	if (m_pages.count() > 5) {
		links = tr("Multiple sources");
	} else {
		for (const auto &ps : qAsConst(m_pages)) {
			const auto &p = ps.last();
			if (p->isValid()) {
				links += QString(!links.isEmpty() ? ", " : QString()) + "<a href=\"" + p->url().toString().toHtmlEscaped() + "\">" + p->site()->name() + "</a>";
			}
		}
	}

	const QString page = firstPage != lastPage ? QStringLiteral("%1-%2").arg(firstPage).arg(lastPage) : QString::number(lastPage);
	const QString countLabel = tr("Page %1 of %2 (%3 of %4)").arg(page).arg(maxPage).arg(images.count()).arg(tr("max %1").arg(sumImages));
	txt->setText(QString(links + " - " + countLabel));
}
void SearchTab::setPageLabelText(QLabel *txt, Page *page, const QList<QSharedPointer<Image>> &images, int filteredImages, const QString &noResultsMessage)
{
	// No results message
	if (images.isEmpty()) {
		QString meant;
		QStringList reasons = reasonsToFail(page, m_completion, &meant);
		if (!meant.isEmpty() && ui_widgetMeant != nullptr) {
			ui_widgetMeant->show();
			ui_labelMeant->setText(meant);
		}

		const QString name = page->isValid() ? QStringLiteral("<a href=\"%1\">%2</a>").arg(page->url().toString().toHtmlEscaped(), page->site()->name()) : page->site()->name();
		const QString msg = noResultsMessage == nullptr ? tr("No result") : noResultsMessage;
		txt->setText(name + " - " + msg + (reasons.count() > 0 ? "<br/>" + tr("Possible reasons: %1").arg(reasons.join(", ")) : QString()));
		return;
	}

	const int pageCount = page->pagesCount();
	const int imageCount = page->imagesCount();

	int firstPage = images.count() > 0 ? page->page() : 0;
	int lastPage = images.count() > 0 ? page->page() : 0;
	int totalCount = 0;
	for (const QSharedPointer<Page> &p : m_pages[page->website()]) {
		if (p->images().count() == 0) {
			continue;
		}
		if (p->page() < firstPage || firstPage == 0) {
			firstPage = p->page();
		}
		if (p->page() > lastPage) {
			lastPage = p->page();
		}
		totalCount += p->images().count();
		filteredImages += p->filteredImageCount();
	}

	const QString pageLabel = firstPage != lastPage ? QString("%1-%2").arg(firstPage).arg(lastPage) : QString::number(lastPage);
	const QString pageCountStr = pageCount > 0
		? (page->pagesCount(false) == -1 ? "~" : QString()) + QString::number(pageCount)
		: (page->maxPagesCount() == -1 ? "?" : tr("max %1").arg(page->maxPagesCount()));
	const QString imageCountStr = imageCount > 0
		? (page->imagesCount(false) == -1 ? "~" : QString()) + QString::number(imageCount)
		: (page->maxImagesCount() == -1 ? "?" : tr("max %1").arg(page->maxImagesCount()));

	const QString countLabel = tr("Page %1 of %2 (%3 of %4)").arg(pageLabel, pageCountStr).arg(totalCount).arg(imageCountStr);
	QString label = "<a href=\"" + page->url().toString().toHtmlEscaped() + "\">" + page->site()->name() + "</a> - " + countLabel;

	// Filtered images count
	if (filteredImages > 0 && m_settings->value("showFilteredImagesCount", true).toBool()) {
		label += " - " + tr("%1 filtered").arg(filteredImages);
	}

	txt->setText(label);

	/*if (page->search().join(" ") != m_search->toPlainText() && m_settings->value("showtagwarning", true).toBool()) {
		QStringList uncommon = m_search->toPlainText().toLower().trimmed().split(" ", Qt::SkipEmptyParts);
		uncommon.append(m_settings->value("add").toString().toLower().trimmed().split(" ", Qt::SkipEmptyParts));
		for (int i = 0; i < page->search().size(); i++) {
			if (uncommon.contains(page->search().at(i))) {
				uncommon.removeAll(page->search().at(i));
			}
		}
		if (!uncommon.isEmpty()) {
			txt->setText(txt->text()+"<br/>"+QString(tr("Des modificateurs ont été otés de la recherche car ils ne sont pas compatibles avec cet imageboard : %1.")).arg(uncommon.join(" ")));
		}
	}*/

	// Show warnings
	if (!page->errors().isEmpty() && m_settings->value("showwarnings", true).toBool()) {
		txt->setText(txt->text() + "<br/>" + page->errors().join("<br/>"));
	}
}

QWidget *SearchTab::createImageThumbnail()
{
	auto *w = new QWidget(this);

	const bool fixedWidthLayout = !m_workspace && m_settings->value("resultsFixedWidthLayout", false).toBool();
	const int borderSize = m_settings->value("borders", 3).toInt();
	const qreal upscale = m_settings->value("thumbnailUpscale", 1.0).toDouble();
	const int imageSize = qFloor(FIXED_IMAGE_WIDTH * upscale);

	if (fixedWidthLayout) {
		const int dim = imageSize + borderSize * 2;
		w->setFixedSize(QSize(dim, dim)  / devicePixelRatio());
	}

	return w;
}

void SearchTab::thumbnailContextMenu(QMenu *menu, const QSharedPointer<Image> &img)
{
	Q_UNUSED(menu)
	Q_UNUSED(img)
}

void SearchTab::contextSaveSelected()
{
	const QList<QSharedPointer<Image>> images = m_selection;
	for (const QSharedPointer<Image> &img : images) {
		ImageActions::save(m_profile, m_downloadQueue, img, [this, img](ImageDownloader *downloader) {
			ImagePreview *preview = m_boutons.value(img.data(), nullptr);
			if (preview != nullptr) {
				preview->watchDownload(downloader);
			}
		});
	}
	clearSelection();
}


QList<QSharedPointer<Page>> SearchTab::getPagesToDownload()
{
	const bool unloaded = m_settings->value("getunloadedpages", false).toBool();

	QList<QSharedPointer<Page>> pages;
	if (unloaded) {
		QStringList keys = m_sites.keys();
		for (int i = 0; i < m_checkboxes.count(); i++) {
			if (m_checkboxes[i]->isChecked() && m_pages.contains(keys[i])) {
				pages.append(m_pages[keys[i]].first());
			}
		}
	} else {
		for (auto it = m_pages.begin(); it != m_pages.end(); ++it) {
			pages.append(it.value().first());
		}
	}

	return pages;
}

void SearchTab::addResultsImage(const QSharedPointer<Image> &img, Page *page, bool merge)
{
	// Skip invalid images (placeholders and similar)
	if (!img->isValid()) {
		return;
	}

	// Early return if the layout has already been removed
	Page *layoutKey = merge && m_layouts.contains(nullptr) ? nullptr : page;
	if (!m_layouts.contains(layoutKey)) {
		return;
	}

	// Calculate image absolute position
	int absolutePosition = m_images.indexOf(img);
	if (absolutePosition < 0 && !img->md5().isEmpty()) {
		int j = 0;
		for (const QSharedPointer<Image> &i : page->images()) {
			if (i->md5() == img->md5()) {
				absolutePosition = j;
				break;
			}
			j++;
		}
	}

	// Calculate relative position compared to validated images
	int relativePosition = merge
		? absolutePosition
		: m_validImages[page].indexOf(img);

	auto *widget = createImageThumbnail();

	auto *preview = new ImagePreview(img, widget, m_profile, m_downloadQueue, m_parent, this);
	preview->setCustomContextMenu([this](QMenu *menu, const QSharedPointer<Image> &img) { this->thumbnailContextMenu(menu, img); });
	m_boutons.insert(img.data(), preview);
	m_thumbnailsLoading.insert(preview, img);

	FixedSizeGridLayout *layout = m_layouts[layoutKey];
	layout->insertWidget(relativePosition, widget);

	if (isSelected(img)) {
		refreshSelected(img);
		preview->setChecked(true);
	}
	if (preview->tile() != nullptr) {
		preview->tile()->setSelecting(!m_selection.isEmpty());
		connect(preview, &ImagePreview::hovered, this, [this, preview]() {
			emit imageHovered(preview->image(), preview->tile()->pixmap());
			m_wallCursor->mouseOver(preview);
		});
		connect(preview, &ImagePreview::pixmapChanged, this, &SearchTab::previewsChanged);
	}
	connect(preview, &ImagePreview::finished, this, &SearchTab::finishedLoadingPreview);
	connect(preview, &ImagePreview::clicked, [this, absolutePosition]() { this->openImage(absolutePosition); });
	connect(preview, &ImagePreview::windowRequested, this, [this, img]() { openInWindow(img); });
	connect(preview, &ImagePreview::queueRequested, this, [this, img]() { emit batchAddUnique(DownloadQueryImage(m_settings, img, img->parentSite())); });
	connect(preview, &ImagePreview::toggled, [this, absolutePosition](bool toggle, bool range) { this->toggleImage(absolutePosition, toggle, range); });
	preview->load();
}

void SearchTab::addHistory(const SearchQuery &query, int page, int ipp, int cols)
{
	QMap<QString, QString> history;
	if (!query.gallery.isNull()) {
		history["gallery"] = query.gallery->name();
	} else {
		history["tags"] = query.tags.join(' ');
	}
	history["page"] = QString::number(page);
	history["ipp"] = QString::number(ipp);
	history["columns"] = QString::number(cols);
	m_history.append(history);

	if (m_history.size() > 1) {
		m_history_cursor++;
		ui_buttonHistoryBack->setEnabled(true);
		ui_buttonHistoryNext->setEnabled(false);
	}
}
void SearchTab::historyBack()
{
	if (m_history_cursor <= 0) {
		return;
	}

	m_from_history = true;
	m_history_cursor--;

	ui_spinPage->setValue(m_history[m_history_cursor]["page"].toInt());
	ui_spinImagesPerPage->setValue(m_history[m_history_cursor]["ipp"].toInt());
	ui_spinColumns->setValue(m_history[m_history_cursor]["columns"].toInt());
	setTags(m_history[m_history_cursor]["tags"]);

	ui_buttonHistoryNext->setEnabled(true);
	if (m_history_cursor == 0) {
		ui_buttonHistoryBack->setEnabled(false);
	}
}
void SearchTab::historyNext()
{
	if (m_history_cursor >= m_history.size() - 1) {
		return;
	}

	m_from_history = true;
	m_history_cursor++;

	ui_spinPage->setValue(m_history[m_history_cursor]["page"].toInt());
	ui_spinImagesPerPage->setValue(m_history[m_history_cursor]["ipp"].toInt());
	ui_spinColumns->setValue(m_history[m_history_cursor]["columns"].toInt());
	setTags(m_history[m_history_cursor]["tags"]);

	ui_buttonHistoryBack->setEnabled(true);
	if (m_history_cursor == m_history.size() - 1) {
		ui_buttonHistoryNext->setEnabled(false);
	}
}

void SearchTab::getSel()
{
	const QList<QSharedPointer<Image>> images = m_selection;
	for (const QSharedPointer<Image> &img : images) {
		emit batchAddUnique(DownloadQueryImage(m_settings, img, img->parentSite()));
	}
	clearSelection();
}

void SearchTab::updateCheckboxes()
{
	if (ui_layoutSourcesList == nullptr) {
		return;
	}

	log(QStringLiteral("Updating checkboxes."));

	qDeleteAll(m_checkboxes);
	m_checkboxes.clear();

	const int n = m_settings->value("Sources/Letters", 3).toInt();
	int m = n;

	for (auto it = m_sites.constBegin(); it != m_sites.constEnd(); ++it) {
		Site *site = it.value();
		QString url = site->url();

		if (url.startsWith("www.")) {
			url = url.right(url.length() - 4);
		} else if (url.startsWith("chan.")) {
			url = url.right(url.length() - 5);
		}

		if (n < 0) {
			m = url.indexOf('.');
			if (n < -1 && url.indexOf('.', m + 1) != -1) {
				m = url.indexOf('.', m + 1);
			}
		}

		auto *checkBox = new QCheckBox(url.left(m), this);
			checkBox->setChecked(m_selectedSources.contains(site));
			m_checkboxesSignalMapper->setMapping(checkBox, it.key());
			connect(checkBox, SIGNAL(toggled(bool)), m_checkboxesSignalMapper, SLOT(map()));
			ui_layoutSourcesList->addWidget(checkBox);

		m_checkboxes.append(checkBox);
	}

	DONE();
}

void SearchTab::openImage(int id)
{
	if (id < 0 || id >= m_images.count()) {
		return;
	}

	const QSharedPointer<Image> &image = m_images.at(id);

	if (m_settings->value("warnblacklisted", true).toBool()) {
		QStringList detected = m_profile->getBlacklist().match(image->tokens(m_profile));
		if (!detected.isEmpty()) {
			const int reply = QMessageBox::question(parentWidget(), tr("Blacklist"), tr("%n tag figuring in the blacklist detected in this image: %1. Do you want to display it anyway?", "", detected.size()).arg(detected.join(", ")), QMessageBox::Yes | QMessageBox::No);
			if (reply == QMessageBox::No) {
				return;
			}
		}
	}

	openImage(image);
}

void SearchTab::openImage(const QSharedPointer<Image> &image)
{
	if (image->isGallery()) {
		m_parent->addGalleryTab(image->parentSite(), image);
		return;
	}

	// 69: viewer inside the window, with the pictures which are not hidden
	if (m_workspace && m_settings->value("Extras/inlineViewer", true).toBool()) {
		m_parent->openViewer(visibleImages(image), image, this);
	} else {
		openInWindow(image);
	}
}

QList<QSharedPointer<Image>> SearchTab::visibleImages(const QSharedPointer<Image> &image) const
{
	QList<QSharedPointer<Image>> visible;
	for (const auto &img : qAsConst(m_images)) {
		ImagePreview *preview = m_boutons.value(img.data(), nullptr);
		if (img == image || preview == nullptr || !preview->isHidden()) {
			visible.append(img);
		}
	}
	return visible;
}

void SearchTab::openInWindow(const QSharedPointer<Image> &img)
{ m_parent->openWindow(visibleImages(img), img, this); }


void SearchTab::toggleImage(int id, bool toggle, bool range)
{
	if (id < 0 || id >= m_images.count()) {
		return;
	}

	// Shift + click: everything since the last click becomes like this one
	QList<int> ids { id };
	if (range && m_lastToggle >= 0 && m_lastToggle < m_images.count()) {
		for (int i = qMin(id, m_lastToggle); i <= qMax(id, m_lastToggle); ++i) {
			ids.append(i);
		}
	}
	for (int i : qAsConst(ids)) {
		const QSharedPointer<Image> &img = m_images[i];
		// Sometimes happen with range selection when an image hasn't loaded yet
		ImagePreview *preview = m_boutons.value(img.data(), nullptr);
		if (preview != nullptr && (i == id || !preview->isHidden())) {
			setSelected(img, toggle);
		}
	}
	m_lastToggle = id;
}



void SearchTab::openSourcesWindow()
{
	auto *sourcesWindow = new SourcesWindow(m_profile, m_selectedSources, this);
	connect(sourcesWindow, SIGNAL(valid(QList<Site*>)), this, SLOT(saveSources(QList<Site*>)));
	sourcesWindow->show();
}

QList<Site*> SearchTab::sourcesWithResults(bool eager)
{
	if (m_images.isEmpty() && !eager) {
		return m_selectedSources;
	}

	QSet<Site*> ret;
	for (const auto &img : qAsConst(m_images)) {
		ret.insert(img->parentSite());
	}
	return ret.values();
}

void SearchTab::pruneSources()
{
	if (m_images.isEmpty()) {
		return;
	}

	log(QStringLiteral("Pruning sources..."), Logger::Info);

	QSet<Site*> sitesWithImages;
	for (const QSharedPointer<Image> &img : qAsConst(m_images)) {
		if (!sitesWithImages.contains(img->parentSite())) {
			sitesWithImages.insert(img->parentSite());
		}
	}

	QList<Site*> goodSources;
	QStringList removedSources;
	for (Site *site : m_selectedSources) {
		if (sitesWithImages.contains(site)) {
			goodSources.append(site);
		} else {
			removedSources.append(site->name());
		}
	}

	this->setSources(goodSources);
	log(QStringLiteral("Sources pruned: %1").arg(removedSources.isEmpty() ? "none" : removedSources.join(", ")), Logger::Info);
}


void SearchTab::saveSources(const QList<Site*> &sel, bool canLoad)
{
	log(QStringLiteral("Saving sources..."));

	// Reset page counter when adding a new source
	for (Site *site : sel) {
		if (!m_selectedSources.contains(site)) {
			ui_spinPage->setValue(1);
		}
	}

	QStringList sav;
	sav.reserve(sel.count());
	for (Site *enabled : sel) {
		sav.append(enabled->url());
	}
	m_settings->setValue("sites", sav);
	setSources(sel);

	// Log into new sources
	for (Site *site : sel) {
		site->login();
	}

	DONE();

	m_mergedMd5s.clear();
	if (m_history.isEmpty() && canLoad) {
		load();
	}
}


void SearchTab::loadTags(SearchQuery query)
{
	log(QStringLiteral("Loading results..."));

	// Save history
	m_profile->getHistory()->addQuery(query, loadSites());

	// Enable or disable scroll mode
	const bool resultsScrollArea = m_settings->value("resultsScrollArea", true).toBool();
	ui_scrollAreaResults->setScrollEnabled(resultsScrollArea);

	// Append "additional tags" setting
	if (query.gallery.isNull()) {
		query.tags.append(m_settings->value("add").toString().trimmed().split(" ", Qt::SkipEmptyParts));
	}

	// Save previous pages
	m_lastPages.clear();
	for (Site *sel : qAsConst(m_selectedSources)) {
		const QString &site = sel->url();
		if (m_pages.contains(site)) {
			m_lastPages.insert(site, m_pages[site].last());
		}
	}

	clear();

	// Disable download buttons
	ui_buttonGetAll->setEnabled(false);
	ui_buttonGetPage->setEnabled(false);
	ui_buttonGetSel->setEnabled(false);

	// Disable pagination buttons
	ui_buttonNextPage->setEnabled(false);
	ui_buttonLastPage->setEnabled(false);

	if (!m_from_history) {
		addHistory(query, ui_spinPage->value(), ui_spinImagesPerPage->value(), ui_spinColumns->value());
	}
	m_from_history = false;

	if (m_hasLastQuery && query != m_lastQuery) {
		m_mergedMd5s.clear();
	}
	if (m_hasLastQuery && query != m_lastQuery && m_history_cursor == m_history.size() - 1) {
		ui_spinPage->setValue(1);
	}
	m_lastQuery = query;
	m_hasLastQuery = true;

	if (ui_widgetMeant != nullptr) {
		ui_widgetMeant->hide();
	}
	ui_buttonFirstPage->setEnabled(ui_spinPage->value() > 1);
	ui_buttonPreviousPage->setEnabled(ui_spinPage->value() > 1);

	const bool merged = ui_checkMergeResults != nullptr && ui_checkMergeResults->isChecked();
	m_pageMergedMode = merged;
	if (merged) {
		m_layouts.insert(nullptr, createImagesLayout(m_settings));
	}

	loadPage();

	emit changed(this);
}

void SearchTab::endlessLoad()
{
	if (!m_endlessLoadingEnabled) {
		return;
	}

	const bool rememberPage = m_settings->value("infiniteScrollRememberPage", false).toBool();

	if (rememberPage) {
		ui_spinPage->setValue(ui_spinPage->value() + 1);
	} else {
		m_endlessLoadOffset++;
	}

	loadPage();
}

void SearchTab::loadPage()
{
	const bool merged = ui_checkMergeResults != nullptr && ui_checkMergeResults->isChecked();
	const int perPage = ui_spinImagesPerPage->value();
	const int currentPage = ui_spinPage->value() + m_endlessLoadOffset;
	setEndlessLoadingMode(false);

	m_page = 0;

	// Reset merged state
	if (merged && ui_progressMergeResults != nullptr) {
		ui_progressMergeResults->setValue(0);
		ui_progressMergeResults->setMaximum(m_pages.count());
	}
	if (ui_stackedMergeResults != nullptr) {
		ui_stackedMergeResults->setCurrentIndex(merged ? 0 : 1);
	}

	for (Site *site : loadSites()) {
		// Stored URL
		SearchQuery query = m_lastQuery;
		if (m_lastUrls.contains(site->url())) {
			query.urls = m_lastUrls.take(site->url());
		}

		// Load results
		const QStringList postFiltering = postFilter(true);
		Page *page = new Page(m_profile, site, m_sites.values(), query, currentPage, perPage, postFiltering, false, this, 0, m_lastPageInformation);
		connect(page, &Page::finishedLoading, this, &SearchTab::finishedLoading);
		connect(page, &Page::failedLoading, this, &SearchTab::failedLoading);
		connect(page, &Page::httpsRedirect, this, &SearchTab::httpsRedirect);

		// Skip invalid pages
		if (!page->isValid()) {
			failedLoading(page);
			continue;
		}

		// Keep pointer to the new page
		if (m_lastPages.contains(page->website())) {
			page->setLastPage(m_lastPages[page->website()]->pageInformation());
		}
		if (!m_pages.contains(page->website())) {
			m_pages.insert(page->website(), QList<QSharedPointer<Page>>());
		}
		m_pages[page->website()].append(QSharedPointer<Page>(page));

		// Set up the layout
		if (!merged) {
			FixedSizeGridLayout *pageLayout = createImagesLayout(m_settings);
			m_layouts.insert(page, pageLayout);
			if (!m_siteLayouts.contains(site)) {
				m_siteLayouts.insert(site, new QVBoxLayout());
			}
			m_siteLayouts[site]->addLayout(pageLayout);
		}

		m_stop = false;

		// Load tags if necessary
		if (m_settings->value("useregexfortags", true).toBool()) {
			connect(page, &Page::finishedLoadingTags, this, &SearchTab::finishedLoadingTags);
			page->loadTags();
		}

		// Start loading
		page->load();
	}
	if (merged && !m_layouts.empty() && m_endlessLoadOffset == 0) {
		addLayout(m_layouts[nullptr], 1, 0);
	}
}

void SearchTab::addLayout(QLayout *layout, int row, int column)
{
	if (m_workspace) {
		layout->setContentsMargins(0, 0, 4, 8);
	}
	auto *layoutWidget = new QWidget;
	layoutWidget->setLayout(layout);
	ui_layoutResults->addWidget(layoutWidget, row, column);
}

FixedSizeGridLayout *SearchTab::createImagesLayout(QSettings *settings)
{
	const int hSpace = settings->value("Margins/horizontal", 6).toInt();
	const int vSpace = settings->value("Margins/vertical", 6).toInt();
	auto *l = new FixedSizeGridLayout(hSpace, vSpace);
	if (m_workspace) {
		l->setWallShape(WallShape::ratio(m_settings));
		l->setWall(m_wallWidth);
		l->setContentsMargins(0, 0, 0, 0);
		return l;
	}

	const bool fixedWidthLayout = settings->value("resultsFixedWidthLayout", false).toBool();
	if (fixedWidthLayout) {
		const int borderSize = settings->value("borders", 3).toInt();
		const qreal upscale = settings->value("thumbnailUpscale", 1.0).toDouble();
		l->setFixedWidth(qFloor(FIXED_IMAGE_WIDTH * upscale + borderSize * 2));
	}

	return l;
}


bool SearchTab::validateImage(const QSharedPointer<Image> &img, QString &error)
{
	QStringList detected = m_profile->getBlacklist().match(img->tokens(m_profile));
	if (!detected.isEmpty() && m_settings->value("hideblacklisted", false).toBool()) {
		error = QStringLiteral("Image #%1 ignored. Reason: %2.").arg(img->id()).arg("\"" + detected.join(", ") + "\"");
		return false;
	}

	return true;
}

QList<Site*> SearchTab::loadSites() const
{ return m_selectedSources; }


void SearchTab::setSources(const QList<Site*> &sources)
{
	m_selectedSources = sources;
	updateCheckboxes();
}
void SearchTab::toggleSource(const QString &url)
{
	Site *site = m_sites.value(url);

	const int removed = m_selectedSources.removeAll(site);
	if (removed == 0) {
		m_selectedSources.append(site);
	}
}
void SearchTab::setFavoriteImage(const QString &name)
{
	// When all images are filtered or if there are no results, we can't use any thumbnail for the new favorite
	if (m_images.isEmpty()) {
		return;
	}

	for (Favorite &fav : m_favorites) {
		if (fav.getName() == name) {
			fav.setImage(m_images.first()->previewImage());
			m_profile->emitFavorite();
			return;
		}
	}
}

QList<Site*> SearchTab::sources()
{ return m_selectedSources; }

const QList<Tag> &SearchTab::results() const
{ return m_tags; }
const QString &SearchTab::wiki() const
{ return m_wiki; }

void SearchTab::onLoad()
{}


void SearchTab::firstPage()
{
	ui_spinPage->setValue(1);
	load();
}
void SearchTab::previousPage()
{
	if (ui_spinPage->value() > 1) {
		ui_spinPage->setValue(ui_spinPage->value() - 1);
		load();
	}
}
void SearchTab::nextPage()
{
	if (ui_spinPage->value() < ui_spinPage->maximum()) {
		ui_spinPage->setValue(ui_spinPage->value() + 1);
		load();
	}
}
void SearchTab::lastPage()
{
	ui_spinPage->setValue(m_pageMax);
	load();
}

void SearchTab::setImagesPerPage(int ipp)
{ ui_spinImagesPerPage->setValue(ipp); }
void SearchTab::setColumns(int columns)
{ ui_spinColumns->setValue(columns); }
void SearchTab::setPostFilter(const QStringList &postFilter)
{ m_postFiltering->setText(postFilter.join(' ')); }

int SearchTab::imagesPerPage() const
{ return ui_spinImagesPerPage->value(); }
int SearchTab::columns() const
{ return ui_spinColumns->value(); }
QStringList SearchTab::postFilter(bool includeGlobal) const
{
	QString ret = m_postFiltering->toPlainText();
	if (includeGlobal && !m_settings->value("globalPostFilterExplicit", false).toBool()) {
		QString globalPostFilter = m_settings->value("globalPostFilter").toString();
		if (!globalPostFilter.isEmpty()) {
			ret += " " + globalPostFilter;
		}
	}
	return ret.split(' ', Qt::SkipEmptyParts);
}

const QString &SearchTab::screenName() const
{ return m_screenName; }

bool SearchTab::isLocked() const
{ return m_isLocked; }
void SearchTab::setLocked(bool locked)
{ m_isLocked = locked; }
