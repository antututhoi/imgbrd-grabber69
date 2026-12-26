#include "shortcuts/shortcut-dialog.h"
#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <utility>
#include "shortcuts/shortcuts.h"
#include "ui/ui-colors.h"


ShortcutDialog::ShortcutDialog(const QString &id, const QString &old, Bindings bindings, QWidget *parent)
	: QDialog(parent), m_id(id), m_bindings(std::move(bindings))
{
	const Shortcuts::Action *action = Shortcuts::instance()->action(id);
	setWindowTitle(tr("Shortcut"));
	setMinimumWidth(430);

	auto *layout = new QVBoxLayout(this);
	layout->setSpacing(10);
	auto *title = new QLabel(action != nullptr ? action->text : QString(), this);
	title->setObjectName("panelTitle");
	title->setWordWrap(true);
	layout->addWidget(title);

	m_area = new QFrame(this);
	m_area->setObjectName("shortcutArea");
	m_area->setMinimumHeight(130);
	auto *inside = new QVBoxLayout(m_area);
	m_keys = new QLabel(old.isEmpty() ? tr("Press the keys") : Shortcuts::label(old), m_area);
	m_keys->setObjectName("shortcutKeys");
	m_keys->setAlignment(Qt::AlignCenter);
	auto *help = new QLabel(tr("or click, double click or turn the wheel in this box"), m_area);
	help->setObjectName("panelInfo");
	help->setAlignment(Qt::AlignCenter);
	inside->addStretch(1);
	inside->addWidget(m_keys);
	inside->addWidget(help);
	inside->addStretch(1);
	layout->addWidget(m_area);

	m_info = new QLabel(tr("The left button only works together with Ctrl, Shift or Alt."), this);
	m_info->setObjectName("panelInfo");
	m_info->setWordWrap(true);
	m_info->setMinimumHeight(38);
	m_info->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	layout->addWidget(m_info);

	auto *buttons = new QHBoxLayout();
	auto *remove = new QPushButton(icon69("trash"), tr("Remove"), this);
	remove->setVisible(!old.isEmpty());
	auto *cancel = new QPushButton(tr("Cancel"), this);
	m_ok = new QPushButton(tr("OK"), this);
	m_ok->setObjectName("mainAction");
	m_ok->setEnabled(false);
	for (QPushButton *button : { remove, cancel, m_ok }) {
		button->setFocusPolicy(Qt::NoFocus);
		button->setAutoDefault(false);
	}
	buttons->addWidget(remove);
	buttons->addStretch(1);
	buttons->addWidget(cancel);
	buttons->addWidget(m_ok);
	layout->addLayout(buttons);
	connect(remove, &QPushButton::clicked, this, [this]() {
		m_binding.clear();
		accept();
	});
	connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
	connect(m_ok, &QPushButton::clicked, this, &QDialog::accept);

	Shortcuts::instance()->setCapturing(true);
	qApp->installEventFilter(this);
	setFocus();
}

ShortcutDialog::~ShortcutDialog()
{ Shortcuts::instance()->setCapturing(false); }

QString ShortcutDialog::binding() const
{ return m_binding; }
QStringList ShortcutDialog::conflicts() const
{ return conflicts(m_id, m_binding, m_bindings); }

QStringList ShortcutDialog::conflicts(const QString &id, const QString &binding, const Bindings &bindings)
{
	QStringList others;
	const Shortcuts::Action *own = Shortcuts::instance()->action(id);
	if (own == nullptr || binding.isEmpty()) {
		return others;
	}
	for (const auto &action : Shortcuts::instance()->actions()) {
		if (action.id != id && action.area == own->area && bindings(action.id).contains(binding)) {
			others.append(action.id);
		}
	}
	return others;
}

void ShortcutDialog::take(const QString &binding)
{
	if (binding.isEmpty()) {
		return;
	}
	m_binding = binding;
	m_taken = true;
	m_keys->setText(Shortcuts::label(binding));
	m_ok->setEnabled(true);

	const QStringList others = conflicts();
	QStringList names;
	for (const QString &other : others) {
		names.append(QStringLiteral("\"%1\"").arg(Shortcuts::instance()->action(other)->text));
	}
	m_info->setText((names.isEmpty() ? tr("This one is free.") : tr("Already used by %1. OK takes it away from there.").arg(names.join(", ")))
		+ "\n" + tr("Enter: OK   ·   Esc: cancel   ·   anything else: change it"));
}

bool ShortcutDialog::eventFilter(QObject *object, QEvent *event)
{
	auto *widget = object->isWidgetType() ? static_cast<QWidget*>(object) : nullptr;
	if (widget == nullptr || !isVisible() || widget->window() != this) {
		return false;
	}
	switch (event->type())
	{
		case QEvent::ShortcutOverride:
			event->accept();
			return true;

		case QEvent::KeyPress: {
			auto *key = static_cast<QKeyEvent*>(event);
			if (key->isAutoRepeat()) {
				return true;
			}
			// The first one is always taken, so Enter and Esc can be shortcuts too
			if (m_taken && key->modifiers() == Qt::NoModifier && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)) {
				accept();
			} else if (m_taken && key->modifiers() == Qt::NoModifier && key->key() == Qt::Key_Escape) {
				reject();
			} else {
				const QString plain = Shortcuts::fromKey(key, true);
				take(!plain.isEmpty() ? plain : Shortcuts::fromKey(key));
			}
			return true;
		}

		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonDblClick:
			if (widget == m_area || m_area->isAncestorOf(widget)) {
				take(Shortcuts::fromMouse(static_cast<QMouseEvent*>(event)));
				return true;
			}
			break;

		case QEvent::ContextMenu:
			return true;

		case QEvent::Wheel:
			if (widget == m_area || m_area->isAncestorOf(widget)) {
				take(Shortcuts::fromWheel(static_cast<QWheelEvent*>(event)));
				return true;
			}
			break;

		default:
			break;
	}
	return false;
}

void ShortcutDialog::change(const QString &id, QWidget *parent)
{
	Shortcuts *shortcuts = Shortcuts::instance();
	const QStringList now = shortcuts->bindings(id);
	const QString old = now.value(0);
	ShortcutDialog dialog(id, old, [shortcuts](const QString &other) { return shortcuts->bindings(other); }, parent);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	for (const QString &other : dialog.conflicts()) {
		QStringList bindings = shortcuts->bindings(other);
		bindings.removeAll(dialog.binding());
		shortcuts->setBindings(other, bindings);
	}
	QStringList bindings = now;
	bindings.removeAll(dialog.binding());
	const int index = bindings.indexOf(old);
	if (index >= 0) {
		bindings.removeAt(index);
	}
	if (!dialog.binding().isEmpty()) {
		bindings.insert(qMax(0, index), dialog.binding());
	}
	shortcuts->setBindings(id, bindings);
}
