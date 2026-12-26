#include "viewer/separate-viewer.h"
#include <QApplication>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include "models/image.h"
#include "models/profile.h"
#include "tabs/search-tab.h"
#include "ui/details-panel.h"
#include "ui/ui-colors.h"
#include "viewer/inline-viewer.h"


SeparateViewer::SeparateViewer(Profile *profile, DownloadQueue *downloadQueue)
	: QWidget(nullptr, Qt::Window), m_profile(profile)
{
	setAttribute(Qt::WA_DeleteOnClose);
	setObjectName("separateViewer");
	setWindowTitle(QStringLiteral("Grabber"));
	setMinimumSize(420, 320);

	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 4, 0, 4);
	layout->setSpacing(4);
	m_area = new QWidget(this);
	m_area->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	layout->addWidget(m_area, 1);
	m_details = new DetailsPanel(profile, this);
	m_details->setFixedWidth(285);
	layout->addWidget(m_details);

	m_viewer = new InlineViewer(profile, downloadQueue, m_area);
	QPushButton *panel = nullptr;
	m_viewer->setOwnWindow(&panel);
	connect(panel, &QPushButton::toggled, this, &SeparateViewer::showDetails);
	m_area->installEventFilter(this);
	connect(m_viewer, &InlineViewer::closed, this, &QWidget::close);
	connect(m_viewer, &InlineViewer::imageChanged, this, [this](const QSharedPointer<Image> &img, const QPixmap &pixmap) {
		m_details->lockImage(img, pixmap);
		setWindowTitle(!img->name().isEmpty() ? img->name() : QStringLiteral("#%1").arg(img->id()));
	});

	const bool details = profile->getSettings()->value("Extras/windowDetails", true).toBool();
	panel->setChecked(details);
	m_details->setVisible(details);

	// Same place as the last time, a bit further when another one is already there
	QSettings *settings = profile->getSettings();
	if (!restoreGeometry(settings->value("Viewer/geometry69").toByteArray())) {
		const QSize screen = this->screen()->availableSize();
		resize(qMin(1120, screen.width() - 80), qMin(780, screen.height() - 100));
	}
	int others = 0;
	for (QWidget *widget : QApplication::topLevelWidgets()) {
		others += widget != this && widget->isVisible() && qobject_cast<SeparateViewer*>(widget) != nullptr ? 1 : 0;
	}
	if (others > 0 && !isMaximized() && !isFullScreen()) {
		const QRect room = this->screen()->availableGeometry();
		const int step = 32 * (others % 6);
		move(qBound(room.left(), x() + step, qMax(room.left(), room.right() - 300)), qBound(room.top(), y() + step, qMax(room.top(), room.bottom() - 300)));
	}
}

InlineViewer *SeparateViewer::viewer() const
{ return m_viewer; }
DetailsPanel *SeparateViewer::details() const
{ return m_details; }

QStringList SeparateViewer::shortcutAreas(const ShortcutTrigger &trigger)
{ return m_viewer->shortcutAreas(trigger); }
bool SeparateViewer::canRunShortcut(const QString &id, const ShortcutTrigger &trigger)
{ return m_viewer->canRunShortcut(id, trigger); }
void SeparateViewer::runShortcut(const QString &id, const ShortcutTrigger &trigger)
{ m_viewer->runShortcut(id, trigger); }

void SeparateViewer::open(const QList<QSharedPointer<Image>> &images, const QSharedPointer<Image> &image, SearchTab *tab)
{
	show();
	if (m_viewer->isFull()) {
		m_viewer->toggleFull();
	}
	m_viewer->setGeometry(m_area->rect());
	m_viewer->open(images, image, tab);
	raise();
	activateWindow();
	m_viewer->setFocus();
}

void SeparateViewer::showDetails(bool visible)
{
	m_details->setVisible(visible);
	m_profile->getSettings()->setValue("Extras/windowDetails", visible);
	m_viewer->setFocus();
}

bool SeparateViewer::eventFilter(QObject *object, QEvent *event)
{
	if (object == m_area && event->type() == QEvent::Resize && !m_viewer->isFull()) {
		m_viewer->setGeometry(m_area->rect());
	}
	return QWidget::eventFilter(object, event);
}

void SeparateViewer::closeEvent(QCloseEvent *event)
{
	if (m_viewer->isFull()) {
		m_viewer->toggleFull();
	}
	m_viewer->stop();
	m_profile->getSettings()->setValue("Viewer/geometry69", saveGeometry());
	event->accept();
}
