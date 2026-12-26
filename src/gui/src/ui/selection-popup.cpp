#include "ui/selection-popup.h"
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>
#include "models/image.h"
#include "models/site.h"
#include "tabs/search-tab.h"
#include "ui/ui-colors.h"
#include "ui/wall-tile.h"

static const int TILE = 124;
static const int SPACE = 8;
static const int AT_ONCE = 60;


SelectionPopup::SelectionPopup(SearchTab *tab, QWidget *parent)
	: PopupBox(parent), m_tab(tab), m_images(tab->selection())
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(18, 14, 12, 14);
	layout->setSpacing(10);

	auto *top = new QHBoxLayout();
	auto *title = new QLabel(tr("Selected pictures"), this);
	title->setObjectName("panelTitle");
	m_count = new QLabel(this);
	m_count->setObjectName("panelCount");
	auto *closeButton = new QPushButton(icon69("close"), QString(), this);
	closeButton->setToolTip(tr("Close"));
	closeButton->setFocusPolicy(Qt::TabFocus);
	connect(closeButton, &QPushButton::clicked, this, &QWidget::close);
	top->addWidget(title);
	top->addWidget(m_count);
	top->addStretch(1);
	top->addWidget(closeButton);
	layout->addLayout(top);

	auto *hint = new QLabel(tr("Click a picture to see it. Click its round mark to take it out."), this);
	hint->setObjectName("panelInfo");
	layout->addWidget(hint);

	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_content = new QWidget(scroll);
	m_content->setObjectName("detailsContent");
	m_grid = new QGridLayout(m_content);
	m_grid->setContentsMargins(0, 0, 0, 0);
	m_grid->setSpacing(SPACE);
	m_grid->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	scroll->setWidget(m_content);
	layout->addWidget(scroll, 1);
	connect(scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, scroll](int value) {
		if (value > scroll->verticalScrollBar()->maximum() - 2 * TILE) {
			addTiles(AT_ONCE);
		}
	});

	auto *buttons = new QHBoxLayout();
	auto *clear = new QPushButton(icon69("trash"), tr("Clear"), this);
	clear->setToolTip(tr("Unselect everything, no file is deleted"));
	auto *queue = new QPushButton(icon69("queue"), tr("Add to list"), this);
	auto *download = new QPushButton(icon69("download", uiColors().onAccent), tr("Download"), this);
	download->setObjectName("mainAction");
	for (QPushButton *button : { clear, queue, download }) {
		button->setFocusPolicy(Qt::TabFocus);
	}
	connect(clear, &QPushButton::clicked, this, [this]() {
		if (m_tab != nullptr) {
			m_tab->clearSelection();
		}
		close();
	});
	connect(queue, &QPushButton::clicked, this, [this]() {
		if (m_tab != nullptr) {
			m_tab->getSel();
		}
		close();
	});
	connect(download, &QPushButton::clicked, this, [this]() {
		if (m_tab != nullptr) {
			m_tab->contextSaveSelected();
		}
		close();
	});
	buttons->addWidget(clear);
	buttons->addStretch(1);
	buttons->addWidget(queue);
	buttons->addWidget(download);
	layout->addLayout(buttons);
	connect(tab, &QObject::destroyed, this, &QWidget::close);

	refresh();
}

void SelectionPopup::refresh()
{
	m_count->setText(QString::number(m_tab != nullptr ? m_tab->selectionCount() : 0));
}

// Only some at a time: the selection can be very long
void SelectionPopup::addTiles(int count)
{
	const int end = qMin(m_images.count(), m_tiles.count() + count);
	for (int i = m_tiles.count(); i < end; ++i) {
		const QSharedPointer<Image> img = m_images[i];
		auto *tile = new WallTile(m_content);
		tile->setPlain(true);
		tile->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
		tile->setFixedSize(TILE, TILE);
		const QPixmap picture = m_tab != nullptr ? m_tab->pictureOf(img) : img->previewImage();
		if (!picture.isNull()) {
			tile->setPixmap(picture);
		}
		tile->setChecked(m_tab != nullptr && m_tab->isSelected(img));
		if (img->isVideo()) {
			tile->setBadge("VIDEO");
		} else if (!img->isAnimated().isEmpty()) {
			tile->setBadge(img->isAnimated().toUpper());
		}
		connect(tile, &WallTile::toggled, this, [this, img](bool checked) {
			if (m_tab != nullptr) {
				m_tab->setSelected(img, checked);
			}
			refresh();
		});
		connect(tile, &WallTile::clicked, this, [this, img]() {
			// After this popup is closed, else it would stay over the viewer
			QTimer::singleShot(0, this, [this, img]() {
				emit openImage(img);
				close();
			});
		});
		m_grid->addWidget(tile, i / m_columns, i % m_columns);
		m_tiles.append(tile);
	}
}

void SelectionPopup::showOver(QWidget *area, int bottom)
{
	const int width = qBound(300, area->width() - 24, 5 * (TILE + SPACE) + 48);
	m_columns = qMax(1, (width - 48 + SPACE) / (TILE + SPACE));
	const int rows = (m_images.count() + m_columns - 1) / m_columns;
	const int wanted = rows * (TILE + SPACE) + 150;
	const int height = qBound(240, wanted, qMax(240, area->height() - bottom - 10));
	addTiles(AT_ONCE);

	resize(width, height);
	const QPoint corner = area->mapToGlobal(QPoint((area->width() - width) / 2, area->height() - bottom - height));
	move(corner.x(), qMax(area->mapToGlobal(QPoint(0, 0)).y(), corner.y()));
	show();
}
