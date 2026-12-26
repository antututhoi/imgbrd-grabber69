#include "tabs/liked-tab.h"
#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include "extras69.h"
#include "main-window.h"
#include "models/image.h"
#include "models/profile.h"
#include "tabs/image-preview.h"
#include "ui/fixed-size-grid-layout.h"
#include "ui/ui-colors.h"
#include "ui/verticalscrollarea.h"
#include "ui/wall-tile.h"

static const int PAGE = 60;


LikedTab::LikedTab(Profile *profile, DownloadQueue *downloadQueue, MainWindow *parent)
	: QWidget(parent), m_profile(profile), m_downloadQueue(downloadQueue), m_parent(parent)
{
	setWindowTitle(tr("Liked"));
	auto *layout = new QVBoxLayout(this);

	auto *top = new QHBoxLayout();
	auto *title = new QLabel(tr("Liked pictures"), this);
	title->setObjectName("panelTitle");
	m_count = new QLabel(this);
	m_count->setObjectName("panelCount");
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter by tags"));
	m_filter->setClearButtonEnabled(true);
	m_order = new QComboBox(this);
	m_order->addItems({ tr("Newest first"), tr("Oldest first"), tr("Random") });
	m_downloadAll = new QPushButton(icon69("download"), tr("Download all"), this);
	m_downloadAll->setFocusPolicy(Qt::NoFocus);
	top->addWidget(title);
	top->addWidget(m_count);
	top->addSpacing(8);
	top->addWidget(m_filter, 1);
	top->addWidget(m_order);
	top->addWidget(m_downloadAll);
	layout->addLayout(top);

	m_scroll = new VerticalScrollArea(this);
	m_scroll->setFrameShape(QFrame::NoFrame);
	auto *content = new QWidget(m_scroll);
	auto *column = new QVBoxLayout(content);
	column->setContentsMargins(0, 0, 0, 0);
	m_empty = new QLabel(tr("Nothing here yet. Click the heart on a picture to keep it here."), content);
	m_empty->setObjectName("panelInfo");
	m_empty->setAlignment(Qt::AlignCenter);
	m_empty->setMinimumHeight(160);
	column->addWidget(m_empty);
	m_wallWidget = new QWidget(content);
	column->addWidget(m_wallWidget);
	m_more = new QPushButton(tr("Show more"), content);
	connect(m_more, &QPushButton::clicked, this, &LikedTab::showMore);
	column->addWidget(m_more, 0, Qt::AlignHCenter);
	column->addStretch(1);
	m_scroll->setWidget(content);
	m_scroll->viewport()->installEventFilter(this);
	connect(m_scroll, &VerticalScrollArea::endOfScrollReached, this, &LikedTab::showMore);
	layout->addWidget(m_scroll, 1);

	m_timer = new QTimer(this);
	m_timer->setSingleShot(true);
	m_timer->setInterval(250);
	connect(m_timer, &QTimer::timeout, this, &LikedTab::refresh);
	connect(m_filter, &QLineEdit::textChanged, m_timer, QOverload<>::of(&QTimer::start));
	connect(m_order, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &LikedTab::refresh);
	connect(Extras69::get(profile), &Extras69::likedChanged, this, [this]() {
		// Do not make pictures jump under the mouse: the page is updated the next time it is opened
		m_dirty = true;
		m_count->setText(QString::number(Extras69::get(m_profile)->likedCount()));
		if (!isVisible()) {
			return;
		}
		m_empty->setVisible(Extras69::get(m_profile)->likedCount() == 0);
	});

	connect(m_downloadAll, &QPushButton::clicked, this, [this]() {
		if (m_images.count() > 20 && QMessageBox::question(this, tr("Download all"), tr("Download %n picture(s)?", "", m_images.count()), QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
			return;
		}
		while (m_shown < m_images.count()) {
			showMore();
		}
		for (ImagePreview *preview : qAsConst(m_previews)) {
			preview->saveImage();
		}
	});
}

void LikedTab::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	const int width = m_profile->getSettings()->value("Interface/wallWidth", 220).toInt();
	if (m_dirty) {
		refresh();
	} else if (m_wall != nullptr) {
		m_wall->setWall(width);
	}
}

void LikedTab::refresh()
{
	if (!isVisible()) {
		m_dirty = true;
		return;
	}
	m_dirty = false;

	// Start again with an empty wall
	qDeleteAll(m_previews);
	m_previews.clear();
	m_shown = 0;
	auto *wallWidget = new QWidget(m_wallWidget->parentWidget());
	m_wall = new FixedSizeGridLayout(6, 6);
	m_wall->setContentsMargins(0, 0, 4, 8);
	m_wall->setWall(m_profile->getSettings()->value("Interface/wallWidth", 220).toInt());
	wallWidget->setLayout(m_wall);
	delete m_wallWidget->parentWidget()->layout()->replaceWidget(m_wallWidget, wallWidget);
	m_wallWidget->deleteLater();
	m_wallWidget = wallWidget;
	m_wallWidget->show();

	const QStringList filter = m_filter->text().toLower().split(' ', Qt::SkipEmptyParts);
	m_images.clear();
	const auto liked = Extras69::get(m_profile)->liked();
	for (const auto &img : liked) {
		const QString tags = " " + img->tagsString().join(' ').toLower() + " ";
		bool ok = true;
		for (const QString &word : filter) {
			ok = ok && (word.startsWith('-') && word.length() > 1 ? !tags.contains(word.mid(1)) : tags.contains(word));
		}
		if (ok) {
			m_images.append(img);
		}
	}
	if (m_order->currentIndex() == 1) {
		std::reverse(m_images.begin(), m_images.end());
	} else if (m_order->currentIndex() == 2) {
		std::shuffle(m_images.begin(), m_images.end(), *QRandomGenerator::global());
	}

	m_count->setText(m_images.count() == liked.count() ? QString::number(liked.count()) : QStringLiteral("%1 / %2").arg(m_images.count()).arg(liked.count()));
	m_empty->setText(liked.isEmpty() ? tr("Nothing here yet. Click the heart on a picture to keep it here.") : tr("No liked picture has these tags."));
	m_empty->setVisible(m_images.isEmpty());
	m_downloadAll->setEnabled(!m_images.isEmpty());
	showMore();
}

void LikedTab::showMore()
{
	const int end = qMin(m_images.count(), m_shown + PAGE);
	for (int i = m_shown; i < end; ++i) {
		const QSharedPointer<Image> img = m_images[i];
		auto *container = new QWidget(m_wallWidget);
		auto *preview = new ImagePreview(img, container, m_profile, m_downloadQueue, m_parent, this);
		m_previews.append(preview);
		preview->tile()->setSelectable(false);
		m_wall->insertWidget(i, container);
		connect(preview, &ImagePreview::clicked, this, [this, img]() { m_parent->openViewer(m_images, img, nullptr); });
		connect(preview, &ImagePreview::windowRequested, this, [this, img]() { m_parent->openWindow(m_images, img, nullptr); });
		connect(preview, &ImagePreview::queueRequested, this, [this, img]() { m_parent->addToDownloads(img); });
		connect(preview, &ImagePreview::hovered, this, [this, preview]() { emit imageHovered(preview->image(), preview->tile()->pixmap()); });
		preview->load();
	}
	m_shown = end;
	m_more->setVisible(m_shown < m_images.count());
}

bool LikedTab::eventFilter(QObject *object, QEvent *event)
{
	if (event->type() == QEvent::Wheel && object == m_scroll->viewport() && m_wall != nullptr) {
		auto *wheel = static_cast<QWheelEvent*>(event);
		if (wheel->modifiers().testFlag(Qt::ControlModifier)) {
			QSettings *settings = m_profile->getSettings();
			const int width = qBound(110, settings->value("Interface/wallWidth", 220).toInt() + (wheel->angleDelta().y() > 0 ? 25 : -25), 520);
			settings->setValue("Interface/wallWidth", width);
			m_wall->setWall(width);
			return true;
		}
	}
	return QWidget::eventFilter(object, event);
}
