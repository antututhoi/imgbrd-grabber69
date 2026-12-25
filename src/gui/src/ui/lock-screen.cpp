#include "ui/lock-screen.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>
#include "ui/ui-colors.h"


BlurCover::BlurCover(QWidget *window)
	: QWidget(window)
{
	hide();
	window->installEventFilter(this);
}

void BlurCover::cover()
{
	QWidget *window = parentWidget();
	hide();
	// Very small then big again: a strong blur, and quick
	const QPixmap full = window->grab();
	const QSize tiny = (QSizeF(full.size()) / 28).toSize().expandedTo(QSize(4, 4));
	m_picture = full.scaled(tiny, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	setGeometry(window->rect());
	show();
	raise();
}

void BlurCover::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	QPainter painter(this);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	painter.drawPixmap(rect(), m_picture);
	QColor shade = uiColors().bg;
	shade.setAlpha(90);
	painter.fillRect(rect(), shade);
}

bool BlurCover::eventFilter(QObject *object, QEvent *event)
{
	if (object == parentWidget() && event->type() == QEvent::Resize && isVisible()) {
		setGeometry(parentWidget()->rect());
	}
	return QWidget::eventFilter(object, event);
}


class LockWidget : public QWidget
{
	public:
		using QWidget::QWidget;

	protected:
		void paintEvent(QPaintEvent *event) override
		{
			Q_UNUSED(event)
			const UiColors &c = uiColors();
			QPainter painter(this);
			painter.fillRect(rect(), c.bg);
			drawIcon69(painter, "lock", QRectF(width() / 2.0 - 32, height() / 2.0 - 150, 64, 64), c.accent, 1.5);
		}
};


LockScreen::LockScreen(QSettings *settings, QWidget *window)
	: QObject(window), m_settings(settings), m_window(window)
{
	connect(qApp, &QGuiApplication::applicationStateChanged, this, &LockScreen::stateChanged);
	m_timer = new QTimer(this);
	m_timer->setSingleShot(true);
	connect(m_timer, &QTimer::timeout, this, &LockScreen::lock);
	window->installEventFilter(this);
}

bool LockScreen::hasPassword(const QSettings *settings)
{ return !settings->value("Extras/lockHash").toString().isEmpty(); }

static QString hash(const QString &salt, const QString &password)
{
	QByteArray value = (salt + password).toUtf8();
	for (int i = 0; i < 20000; ++i) {
		value = QCryptographicHash::hash(value, QCryptographicHash::Sha256);
	}
	return value.toHex();
}

void LockScreen::setPassword(QSettings *settings, const QString &password)
{
	if (password.isEmpty()) {
		settings->remove("Extras/lockHash");
		settings->remove("Extras/lockSalt");
	} else {
		const QString salt = QString::number(QRandomGenerator::system()->generate64(), 16);
		settings->setValue("Extras/lockSalt", salt);
		settings->setValue("Extras/lockHash", hash(salt, password));
	}
	settings->sync();
}

bool LockScreen::checkPassword(const QSettings *settings, const QString &password)
{ return hash(settings->value("Extras/lockSalt").toString(), password) == settings->value("Extras/lockHash").toString(); }

bool LockScreen::isLocked() const
{ return m_screen != nullptr; }

void LockScreen::lock()
{
	if (isLocked() || !hasPassword(m_settings)) {
		return;
	}

	m_screen = new LockWidget(m_window);
	auto *layout = new QVBoxLayout(m_screen);
	layout->addStretch(1);
	auto *title = new QLabel(tr("Grabber is locked"), m_screen);
	title->setObjectName("panelTitle");
	title->setAlignment(Qt::AlignCenter);
	layout->addWidget(title);
	layout->addSpacing(12);
	auto *row = new QHBoxLayout();
	row->addStretch(1);
	m_edit = new QLineEdit(m_screen);
	m_edit->setEchoMode(QLineEdit::Password);
	m_edit->setPlaceholderText(tr("Password"));
	m_edit->setFixedWidth(230);
	auto *ok = new QPushButton(icon69("right", uiColors().onAccent), QString(), m_screen);
	ok->setObjectName("mainAction");
	row->addWidget(m_edit);
	row->addWidget(ok);
	row->addStretch(1);
	layout->addLayout(row);
	m_message = new QLabel(m_screen);
	m_message->setObjectName("panelInfo");
	m_message->setAlignment(Qt::AlignCenter);
	layout->addWidget(m_message);
	layout->addStretch(1);
	connect(m_edit, &QLineEdit::returnPressed, this, &LockScreen::tryUnlock);
	connect(ok, &QPushButton::clicked, this, &LockScreen::tryUnlock);

	// The other windows (viewers, options) are hidden too
	for (QWidget *widget : QApplication::topLevelWidgets()) {
		if (widget != m_window && widget->isWindow() && widget->isVisible() && widget->windowType() != Qt::ToolTip) {
			widget->close();
		}
	}
	m_screen->setGeometry(m_window->rect());
	m_screen->show();
	m_screen->raise();
	m_edit->setFocus();
	qApp->installEventFilter(this);
}

void LockScreen::tryUnlock()
{
	if (checkPassword(m_settings, m_edit->text())) {
		qApp->removeEventFilter(this);
		m_window->installEventFilter(this);
		m_screen->hide();
		m_screen->deleteLater();
		m_screen = nullptr;
		return;
	}
	m_edit->clear();
	m_message->setText(tr("Wrong password"));
}

bool LockScreen::eventFilter(QObject *object, QEvent *event)
{
	if (object == m_window && event->type() == QEvent::Resize && isLocked()) {
		m_screen->setGeometry(m_window->rect());
	}
	if (isLocked()) {
		// Nothing behind the lock can be used, keyboard shortcuts included
		const QEvent::Type type = event->type();
		if (type == QEvent::Shortcut || type == QEvent::Drop || type == QEvent::DragEnter) {
			return true;
		}
		if (type == QEvent::KeyPress || type == QEvent::ShortcutOverride || type == QEvent::KeyRelease) {
			auto *widget = qobject_cast<QWidget*>(object);
			if (widget != nullptr && widget != m_screen && !m_screen->isAncestorOf(widget)) {
				m_edit->setFocus();
				return true;
			}
		}
		if (type == QEvent::ChildAdded && object == m_window) {
			QTimer::singleShot(0, this, [this]() {
				if (m_screen != nullptr) {
					m_screen->raise();
				}
			});
		}
	}
	return QObject::eventFilter(object, event);
}

void LockScreen::stateChanged(Qt::ApplicationState state)
{
	if (state == Qt::ApplicationActive) {
		m_timer->stop();
		for (const auto &cover : qAsConst(m_covers)) {
			if (cover != nullptr) {
				cover->deleteLater();
			}
		}
		m_covers.clear();
		return;
	}
	if (state != Qt::ApplicationInactive) {
		return;
	}

	if (m_settings->value("Extras/blurOnLeave", false).toBool()) {
		for (QWidget *widget : QApplication::topLevelWidgets()) {
			if (widget->isVisible() && (widget->windowType() == Qt::Window || widget->windowType() == Qt::Dialog) && !m_covers.contains(widget) && !(isLocked() && widget == m_window)) {
				auto *cover = new BlurCover(widget);
				cover->cover();
				m_covers.insert(widget, cover);
			}
		}
	}
	const int minutes = m_settings->value("Extras/lockMinutes", 0).toInt();
	if (minutes > 0 && hasPassword(m_settings)) {
		m_timer->start(minutes * 60 * 1000);
	}
}
