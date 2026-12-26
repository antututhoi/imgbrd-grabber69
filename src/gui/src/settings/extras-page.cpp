#include "settings/extras-page.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>
#include "extras69.h"
#include "image-actions.h"
#include "models/profile.h"
#include "ui/lock-screen.h"
#include "ui/ui-colors.h"
#include "ui/wall-tile.h"


ExtrasPage::ExtrasPage(Profile *profile, QWidget *parent)
	: QWidget(parent), m_profile(profile)
{
	QSettings *settings = profile->getSettings();
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	auto *content = new QWidget(scroll);
	content->setObjectName("extrasContent");
	content->setLayout(new QVBoxLayout());
	content->layout()->setContentsMargins(0, 0, 8, 0);
	scroll->setWidget(content);
	outer->addWidget(scroll);

	QWidget *look = addGroup(tr("Layout"));
	addSwitch(look, "Interface/workspace69", true, tr("New layout (after a restart)"), tr("Icon bar, tab list, picture wall and details. Off: the original Grabber layout."));
	addSwitch(look, "Interface/wallSharp", true, tr("Sharp pictures on the wall"), tr("Loads a bigger picture when the small one would be blurry. Uses more internet."));
	addSwitch(look, "Extras/playOnHover", true, tr("Play GIFs and videos under the mouse"));

	QWidget *tiles = addGroup(tr("Buttons on the pictures"));
	addTileButtons(tiles);

	QWidget *marks = addGroup(tr("Marks on downloaded and liked pictures"));
	addMarks(marks);

	QWidget *viewer = addGroup(tr("Viewer"));
	addSwitch(viewer, "Extras/inlineViewer", true, tr("Open pictures inside the window"), tr("Off: a click opens a new window."));
	addSwitch(viewer, "Extras/originalWindow", false, tr("New windows: use the original Grabber window"), tr("Off: the new viewer, with the details and tags on the right."));
	addSwitch(viewer, "Extras/filmStrip", true, tr("Row of small pictures at the bottom"));
	addSwitch(viewer, "Extras/showNotes", true, tr("Show translation notes"));

	QWidget *search = addGroup(tr("Search"));
	addSwitch(search, "Extras/searchHistory", true, tr("Remember my searches"));
	auto *row = new QHBoxLayout();
	m_marked = new QLineEdit(Extras69::get(profile)->markedTags().join(' '), search);
	m_marked->setPlaceholderText(tr("tags separated by spaces"));
	m_marked->setToolTip(tr("Pictures with one of these tags get a star on the wall"));
	row->addWidget(new QLabel(tr("Marked tags"), search));
	row->addWidget(m_marked, 1);
	static_cast<QVBoxLayout*>(search->layout())->addLayout(row);

	QWidget *likes = addGroup(tr("Liked pictures"));
	addSwitch(likes, "Extras/downloadOnLike", false, tr("Download a picture when I like it"));
	addSwitch(likes, "Extras/likeOnDownload", false, tr("Like a picture when I download it"));

	QWidget *lock = addGroup(tr("Privacy"));
	addSwitch(lock, "Extras/blurOnLeave", false, tr("Blur the window when I use another program"));
	auto *lockRow = new QHBoxLayout();
	m_lockLabel = new QLabel(lock);
	m_lockButton = new QPushButton(lock);
	m_unlockButton = new QPushButton(tr("Remove"), lock);
	lockRow->addWidget(m_lockLabel, 1);
	lockRow->addWidget(m_lockButton);
	lockRow->addWidget(m_unlockButton);
	static_cast<QVBoxLayout*>(lock->layout())->addLayout(lockRow);
	auto *minutesRow = new QHBoxLayout();
	m_lockMinutes = new QSpinBox(lock);
	m_lockMinutes->setRange(0, 600);
	m_lockMinutes->setSpecialValueText(tr("Never"));
	m_lockMinutes->setSuffix(tr(" min"));
	m_lockMinutes->setValue(settings->value("Extras/lockMinutes", 0).toInt());
	minutesRow->addWidget(new QLabel(tr("Lock again after using another program for"), lock), 1);
	minutesRow->addWidget(m_lockMinutes);
	static_cast<QVBoxLayout*>(lock->layout())->addLayout(minutesRow);

	auto askOld = [this, settings]() {
		if (!LockScreen::hasPassword(settings)) {
			return true;
		}
		bool ok = false;
		const QString old = QInputDialog::getText(this, tr("Password"), tr("Current password"), QLineEdit::Password, QString(), &ok);
		if (ok && !LockScreen::checkPassword(settings, old)) {
			QMessageBox::warning(this, tr("Password"), tr("Wrong password"));
			return false;
		}
		return ok;
	};
	connect(m_lockButton, &QPushButton::clicked, this, [this, settings, askOld]() {
		if (!askOld()) {
			return;
		}
		bool ok = false;
		const QString first = QInputDialog::getText(this, tr("Password"), tr("New password"), QLineEdit::Password, QString(), &ok);
		if (!ok || first.isEmpty()) {
			return;
		}
		const QString second = QInputDialog::getText(this, tr("Password"), tr("The same password again"), QLineEdit::Password, QString(), &ok);
		if (!ok) {
			return;
		}
		if (first != second) {
			QMessageBox::warning(this, tr("Password"), tr("The two passwords are different, nothing was changed."));
			return;
		}
		LockScreen::setPassword(settings, first);
		refreshLock();
	});
	connect(m_unlockButton, &QPushButton::clicked, this, [this, settings, askOld]() {
		if (askOld()) {
			LockScreen::setPassword(settings, QString());
			refreshLock();
		}
	});
	refreshLock();
	auto *info = new QLabel(tr("The password hides the window. It does not encrypt your files."), lock);
	info->setObjectName("panelInfo");
	info->setWordWrap(true);
	lock->layout()->addWidget(info);

	static_cast<QVBoxLayout*>(content->layout())->addStretch(1);
}

// Which round buttons are on the pictures, and in which order
void ExtrasPage::addTileButtons(QWidget *group)
{
	auto *layout = static_cast<QVBoxLayout*>(group->layout());
	auto *info = new QLabel(tr("Shown when the mouse is over a picture. The first one is in the corner. Small pictures only show the first ones."), group);
	info->setObjectName("panelInfo");
	info->setWordWrap(true);
	layout->addWidget(info);

	auto *row = new QHBoxLayout();
	m_tileButtons = new QListWidget(group);
	m_tileButtons->setDragDropMode(QAbstractItemView::InternalMove);
	m_tileButtons->setDefaultDropAction(Qt::MoveAction);
	m_tileButtons->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_tileButtons->setIconSize(QSize(18, 18));

	// The chosen ones first, in their order
	const QStringList shown = ImageActions::shownButtons(m_profile->getSettings());
	QStringList ids = shown;
	for (const auto &button : ImageActions::buttons()) {
		if (!ids.contains(button.id)) {
			ids.append(button.id);
		}
	}
	for (const QString &id : qAsConst(ids)) {
		for (const auto &button : ImageActions::buttons()) {
			if (button.id == id) {
				auto *item = new QListWidgetItem(menuIcon69(button.icon), button.text, m_tileButtons);
				item->setData(Qt::UserRole, id);
				item->setFlags((item->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsDropEnabled);
				item->setCheckState(shown.contains(id) ? Qt::Checked : Qt::Unchecked);
			}
		}
	}
	m_tileButtons->setFixedHeight(m_tileButtons->count() * 30 + 12);
	row->addWidget(m_tileButtons, 1);

	auto *arrows = new QVBoxLayout();
	for (int step : { -1, 1 }) {
		auto *arrow = new QPushButton(icon69(step < 0 ? "up" : "down"), QString(), group);
		arrow->setToolTip(step < 0 ? tr("Move up") : tr("Move down"));
		connect(arrow, &QPushButton::clicked, this, [this, step]() {
			const int from = m_tileButtons->currentRow();
			const int to = from + step;
			if (from >= 0 && to >= 0 && to < m_tileButtons->count()) {
				m_tileButtons->insertItem(to, m_tileButtons->takeItem(from));
				m_tileButtons->setCurrentRow(to);
			}
		});
		arrows->addWidget(arrow);
	}
	arrows->addStretch(1);
	row->addLayout(arrows);
	layout->addLayout(row);
	addSwitch(group, "Interface/tileCheck", true, tr("Round mark to select pictures"), tr("Off: select with Ctrl + click or the right click menu."));
}

// How a picture shows that it was downloaded or liked
void ExtrasPage::addMarks(QWidget *group)
{
	QSettings *settings = m_profile->getSettings();
	auto *row = new QHBoxLayout();
	m_markStyle = new QComboBox(group);
	m_markStyle->addItems({ tr("Coloured frame and sign"), tr("Only a sign"), tr("Frame, sign and darker when downloaded") });
	m_markStyle->setCurrentIndex(qBound(0, settings->value("Interface/markStyle", 0).toInt(), 2));
	row->addWidget(m_markStyle, 1);
	const QList<QPair<QString, QString>> colors { { "markDownloaded", tr("Downloaded") }, { "markLiked", tr("Liked") } };
	for (const auto &pair : colors) {
		auto *button = new QPushButton(pair.second, group);
		const QString key = "Interface/" + pair.first;
		const QColor color = pair.first == QLatin1String("markLiked") ? WallTile::likedColor() : WallTile::savedColor();
		m_markColors.insert(key, color);
		auto show = [button](const QColor &c) { button->setIcon(icon69("dotFull", c)); };
		show(color);
		connect(button, &QPushButton::clicked, this, [this, key, show]() {
			const QColor chosen = QColorDialog::getColor(m_markColors.value(key), this, tr("Colour"));
			if (chosen.isValid()) {
				m_markColors[key] = chosen;
				show(chosen);
			}
		});
		row->addWidget(button);
	}
	static_cast<QVBoxLayout*>(group->layout())->addLayout(row);
	auto *info = new QLabel(tr("Pictures you downloaded stay marked when you move or delete the file."), group);
	info->setObjectName("panelInfo");
	info->setWordWrap(true);
	group->layout()->addWidget(info);
}

QWidget *ExtrasPage::addGroup(const QString &title)
{
	auto *content = findChild<QWidget*>("extrasContent");
	auto *box = new QGroupBox(title, content);
	auto *layout = new QVBoxLayout(box);
	layout->setSpacing(6);
	content->layout()->addWidget(box);
	return box;
}

void ExtrasPage::addSwitch(QWidget *group, const QString &key, bool def, const QString &text, const QString &tooltip)
{
	auto *check = new QCheckBox(text, group);
	check->setToolTip(tooltip);
	check->setChecked(m_profile->getSettings()->value(key, def).toBool());
	group->layout()->addWidget(check);
	m_switches.append({ key, check });
}

void ExtrasPage::refreshLock()
{
	const bool has = LockScreen::hasPassword(m_profile->getSettings());
	m_lockLabel->setText(has ? tr("Password at the start: on") : tr("Password at the start: off"));
	m_lockButton->setText(has ? tr("Change...") : tr("Set a password..."));
	m_unlockButton->setVisible(has);
}

void ExtrasPage::save()
{
	QSettings *settings = m_profile->getSettings();
	for (const auto &pair : qAsConst(m_switches)) {
		settings->setValue(pair.first, pair.second->isChecked());
	}
	QStringList tiles;
	for (int i = 0; i < m_tileButtons->count(); ++i) {
		if (m_tileButtons->item(i)->checkState() == Qt::Checked) {
			tiles.append(m_tileButtons->item(i)->data(Qt::UserRole).toString());
		}
	}
	settings->setValue("Interface/tileButtons", tiles.join(' '));
	settings->setValue("Interface/markStyle", m_markStyle->currentIndex());
	for (auto it = m_markColors.constBegin(); it != m_markColors.constEnd(); ++it) {
		settings->setValue(it.key(), it.value().name());
	}
	settings->setValue("Extras/lockMinutes", m_lockMinutes->value());
	const QStringList marked = m_marked->text().split(' ', Qt::SkipEmptyParts);
	if (marked != Extras69::get(m_profile)->markedTags()) {
		Extras69::get(m_profile)->setMarkedTags(marked);
	}
}
