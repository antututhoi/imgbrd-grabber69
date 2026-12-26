#include "settings/shortcuts-page.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include "shortcuts/shortcut-dialog.h"
#include "shortcuts/shortcuts.h"
#include "ui/ui-colors.h"


ShortcutsPage::ShortcutsPage(QWidget *parent)
	: QWidget(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(8);

	auto *top = new QHBoxLayout();
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Find an action or a key (download, ctrl+s, middle...)"));
	m_filter->setClearButtonEnabled(true);
	connect(m_filter, &QLineEdit::textChanged, this, &ShortcutsPage::applyFilter);
	auto *resetAll = new QPushButton(icon69("undo"), tr("Reset all"), this);
	connect(resetAll, &QPushButton::clicked, this, [this]() {
		if (QMessageBox::question(this, tr("Reset all"), tr("Give every action its first shortcuts again?"), QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
			for (const auto &action : Shortcuts::instance()->actions()) {
				m_bindings[action.id] = action.defaults;
			}
			refreshAll();
		}
	});
	top->addWidget(m_filter, 1);
	top->addWidget(resetAll);
	outer->addLayout(top);

	auto *info = new QLabel(tr("Click a shortcut to change or remove it, + to add one. Letters work when you are not typing in a field. "
		"The middle and right button work on the pictures. More than 5 mouse buttons: give them F13 to F24 in the program of the mouse, then use them here."), this);
	info->setObjectName("panelInfo");
	info->setWordWrap(true);
	outer->addWidget(info);

	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *content = new QWidget(scroll);
	content->setObjectName("extrasContent");
	auto *column = new QVBoxLayout(content);
	column->setContentsMargins(0, 0, 8, 0);
	column->setSpacing(1);
	scroll->setWidget(content);
	outer->addWidget(scroll, 1);

	QString group;
	for (const auto &action : Shortcuts::instance()->actions()) {
		m_bindings.insert(action.id, Shortcuts::instance()->bindings(action.id));
		if (action.group != group) {
			group = action.group;
			auto *title = new QLabel(Shortcuts::groupName(group), content);
			title->setObjectName("shortcutGroup");
			column->addWidget(title);
			m_titles.insert(group, title);
		}
		auto *widget = new QWidget(content);
		widget->setObjectName("shortcutRow");
		widget->setAttribute(Qt::WA_StyledBackground);
		auto *line = new QHBoxLayout(widget);
		line->setContentsMargins(10, 3, 6, 3);
		line->setSpacing(6);
		auto *icon = new QLabel(widget);
		icon->setPixmap(icon69(action.icon, uiColors().dim).pixmap(QSize(17, 17), devicePixelRatioF()));
		line->addWidget(icon);
		auto *text = new QLabel(action.text, widget);
		text->setWordWrap(true);
		line->addWidget(text, 1);
		auto *chips = new QHBoxLayout();
		chips->setSpacing(4);
		line->addLayout(chips);
		auto *plus = new QPushButton(icon69("plus", uiColors().dim), QString(), widget);
		plus->setObjectName("folderButton");
		plus->setToolTip(tr("Add a shortcut"));
		const QString id = action.id;
		connect(plus, &QPushButton::clicked, this, [this, id]() { ask(id, QString()); });
		line->addWidget(plus);
		auto *reset = new QPushButton(icon69("undo", uiColors().dim), QString(), widget);
		reset->setObjectName("folderButton");
		reset->setToolTip(tr("Back to the first shortcuts"));
		QSizePolicy policy = reset->sizePolicy();
		policy.setRetainSizeWhenHidden(true);
		reset->setSizePolicy(policy);
		connect(reset, &QPushButton::clicked, this, [this, id]() {
			// The others give them back
			const QStringList wanted = Shortcuts::instance()->defaultBindings(id);
			for (const QString &binding : wanted) {
				for (const QString &other : ShortcutDialog::conflicts(id, binding, [this](const QString &o) { return m_bindings.value(o); })) {
					m_bindings[other].removeAll(binding);
				}
			}
			m_bindings[id] = wanted;
			refreshAll();
		});
		line->addWidget(reset);
		column->addWidget(widget);
		m_rows.append({ id, group, widget, chips, reset });
	}
	m_nothing = new QLabel(tr("Nothing found."), content);
	m_nothing->setObjectName("panelInfo");
	m_nothing->hide();
	column->addWidget(m_nothing);
	column->addStretch(1);
	refreshAll();
}

void ShortcutsPage::fillRow(const Row &row)
{
	while (row.chips->count() > 0) {
		QLayoutItem *item = row.chips->takeAt(0);
		if (item->widget() != nullptr) {
			item->widget()->hide();
			item->widget()->deleteLater();
		}
		delete item;
	}
	const QStringList bindings = m_bindings.value(row.id);
	const QString id = row.id;
	for (const QString &binding : bindings) {
		auto *chip = new QPushButton(Shortcuts::label(binding).replace('&', "&&"), row.widget);
		chip->setObjectName("shortcutChip");
		chip->setToolTip(tr("Change or remove this shortcut"));
		connect(chip, &QPushButton::clicked, this, [this, id, binding]() { ask(id, binding); });
		row.chips->addWidget(chip);
	}
	row.reset->setVisible(bindings != Shortcuts::instance()->defaultBindings(row.id));
}

void ShortcutsPage::refreshAll()
{
	for (const Row &row : qAsConst(m_rows)) {
		fillRow(row);
	}
	applyFilter();
}

void ShortcutsPage::ask(const QString &id, const QString &old)
{
	ShortcutDialog dialog(id, old, [this](const QString &other) { return m_bindings.value(other); }, this);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	for (const QString &other : dialog.conflicts()) {
		m_bindings[other].removeAll(dialog.binding());
	}
	QStringList &bindings = m_bindings[id];
	const int index = old.isEmpty() ? bindings.count() : bindings.indexOf(old);
	if (!old.isEmpty()) {
		bindings.removeAll(old);
	}
	if (!dialog.binding().isEmpty() && !bindings.contains(dialog.binding())) {
		bindings.insert(qBound(0, index, bindings.count()), dialog.binding());
	}
	// After the click is finished: the button which was clicked is replaced
	QMetaObject::invokeMethod(this, &ShortcutsPage::refreshAll, Qt::QueuedConnection);
}

void ShortcutsPage::applyFilter()
{
	const QStringList words = m_filter->text().toLower().split(' ', Qt::SkipEmptyParts);
	QHash<QString, bool> used;
	bool any = false;
	for (const Row &row : qAsConst(m_rows)) {
		const Shortcuts::Action *action = Shortcuts::instance()->action(row.id);
		QString text = action->text + " " + Shortcuts::groupName(row.group);
		for (const QString &binding : m_bindings.value(row.id)) {
			text += " " + binding + " " + Shortcuts::label(binding);
		}
		text = text.toLower();
		bool ok = true;
		for (const QString &word : words) {
			ok = ok && text.contains(word);
		}
		row.widget->setVisible(ok);
		used[row.group] = used.value(row.group) || ok;
		any = any || ok;
	}
	for (auto it = m_titles.constBegin(); it != m_titles.constEnd(); ++it) {
		it.value()->setVisible(used.value(it.key()));
	}
	m_nothing->setVisible(!any);
}

void ShortcutsPage::save()
{
	for (auto it = m_bindings.constBegin(); it != m_bindings.constEnd(); ++it) {
		if (it.value() != Shortcuts::instance()->bindings(it.key())) {
			Shortcuts::instance()->setBindings(it.key(), it.value());
		}
	}
}
