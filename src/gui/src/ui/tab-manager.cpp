#include "ui/tab-manager.h"
#include <QComboBox>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSet>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>
#include "tabs/search-tab.h"
#include "ui/ui-colors.h"


static QString tabKey(const SearchTab *tab)
{
	QStringList tags = tab->tags().toLower().split(' ', Qt::SkipEmptyParts);
	tags.sort();
	return tab->sitesLabel() + "|" + tags.join(' ');
}

QList<SearchTab*> TabManager::sorted(QList<SearchTab*> tabs, Sort sort)
{
	switch (sort)
	{
		case ByName:
			std::stable_sort(tabs.begin(), tabs.end(), [](SearchTab *a, SearchTab *b) { return QString::localeAwareCompare(a->tags().toLower(), b->tags().toLower()) < 0; });
			break;
		case BySite:
			std::stable_sort(tabs.begin(), tabs.end(), [](SearchTab *a, SearchTab *b) { return a->sitesLabel().compare(b->sitesLabel(), Qt::CaseInsensitive) < 0; });
			break;
		case ByCount:
			std::stable_sort(tabs.begin(), tabs.end(), [](SearchTab *a, SearchTab *b) { return a->resultsTotal() > b->resultsTotal(); });
			break;
		case Shuffle:
			std::shuffle(tabs.begin(), tabs.end(), *QRandomGenerator::global());
			break;
		case Reverse:
			std::reverse(tabs.begin(), tabs.end());
			break;
	}
	return tabs;
}

// The second and next tabs with the same tags on the same sites; never the locked ones or the one on the screen
QList<SearchTab*> TabManager::duplicates(const QList<SearchTab*> &tabs, SearchTab *keep)
{
	QSet<QString> seen;
	for (SearchTab *tab : tabs) {
		if (tab == keep || tab->isLocked()) {
			seen.insert(tabKey(tab));
		}
	}
	QList<SearchTab*> ret;
	for (SearchTab *tab : tabs) {
		if (tab == keep || tab->isLocked()) {
			continue;
		}
		const QString key = tabKey(tab);
		if (seen.contains(key)) {
			ret.append(tab);
		}
		seen.insert(key);
	}
	return ret;
}


TabManager::TabManager(const QList<SearchTab*> &tabs, SearchTab *current, QWidget *parent)
	: QDialog(parent), m_tabs(tabs), m_current(current)
{
	setAttribute(Qt::WA_DeleteOnClose);
	setWindowTitle(tr("Tab manager"));
	setModal(true);
	resize(720, 620);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(16, 14, 16, 14);
	layout->setSpacing(10);

	auto *filters = new QHBoxLayout();
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Find by tags"));
	m_filter->setClearButtonEnabled(true);
	m_site = new QComboBox(this);
	m_site->addItem(tr("Every site"));
	QStringList sites;
	for (const SearchTab *tab : tabs) {
		sites.append(tab->sitesLabel());
	}
	sites.removeDuplicates();
	sites.sort(Qt::CaseInsensitive);
	m_site->addItems(sites);
	m_show = new QComboBox(this);
	m_show->addItems({ tr("All tabs"), tr("Duplicates"), tr("Empty searches"), tr("Not loaded yet"), tr("Locked") });
	filters->addWidget(m_filter, 1);
	filters->addWidget(m_site);
	filters->addWidget(m_show);
	layout->addLayout(filters);

	m_list = new QTreeWidget(this);
	m_list->setRootIsDecorated(false);
	m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_list->setHeaderLabels({ tr("Tags"), tr("Site"), tr("Pictures") });
	m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	m_list->header()->setStretchLastSection(false);
	m_list->setUniformRowHeights(true);
	layout->addWidget(m_list, 1);

	auto *buttons = new QHBoxLayout();
	auto *sort = new QPushButton(icon69("sort"), tr("Sort"), this);
	auto *menu = new QMenu(sort);
	const QList<QPair<QString, Sort>> sorts { { tr("A to Z"), ByName }, { tr("By site"), BySite }, { tr("Most pictures first"), ByCount }, { tr("Reverse"), Reverse }, { tr("Shuffle"), Shuffle } };
	for (const auto &pair : sorts) {
		menu->addAction(pair.first, this, [this, pair]() {
			m_tabs = sorted(m_tabs, pair.second);
			emit orderChanged(m_tabs);
			fill();
		});
	}
	sort->setMenu(menu);
	m_info = new QLabel(this);
	m_info->setObjectName("panelInfo");
	auto *all = new QPushButton(tr("Select all"), this);
	connect(all, &QPushButton::clicked, m_list, &QTreeWidget::selectAll);
	m_close = new QPushButton(icon69("close"), tr("Close selected"), this);
	connect(m_close, &QPushButton::clicked, this, [this]() {
		const QList<SearchTab*> list = selected();
		for (SearchTab *tab : list) {
			m_tabs.removeAll(tab);
		}
		emit closeTabs(list);
		fill();
	});
	buttons->addWidget(sort);
	buttons->addWidget(m_info, 1);
	buttons->addWidget(all);
	buttons->addWidget(m_close);
	layout->addLayout(buttons);

	for (QPushButton *button : { sort, all, m_close }) {
		button->setAutoDefault(false);
	}

	connect(m_filter, &QLineEdit::textChanged, this, &TabManager::fill);
	connect(m_site, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &TabManager::fill);
	connect(m_show, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &TabManager::fill);
	connect(m_list, &QTreeWidget::itemSelectionChanged, this, &TabManager::updateButtons);
	connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		emit goToTab(m_tabs[item->data(0, Qt::UserRole).toInt()]);
		close();
	});
	fill();
}

void TabManager::fill()
{
	m_list->clear();
	const QString filter = m_filter->text().trimmed().toLower();
	const QList<SearchTab*> doubles = m_show->currentIndex() == 1 ? duplicates(m_tabs, m_current) : QList<SearchTab*>();
	for (int i = 0; i < m_tabs.count(); ++i) {
		SearchTab *tab = m_tabs[i];
		const QString tags = tab->tags().trimmed();
		if (!filter.isEmpty() && !tags.toLower().contains(filter)) {
			continue;
		}
		if (m_site->currentIndex() > 0 && tab->sitesLabel() != m_site->currentText()) {
			continue;
		}
		const int show = m_show->currentIndex();
		if ((show == 1 && !doubles.contains(tab)) || (show == 2 && !tags.isEmpty()) || (show == 3 && tab->resultsTotal() >= 0) || (show == 4 && !tab->isLocked())) {
			continue;
		}
		auto *item = new QTreeWidgetItem(m_list);
		item->setText(0, tags.isEmpty() ? tr("(empty search)") : QString(tags).replace('_', ' '));
		item->setText(1, tab->sitesLabel());
		item->setText(2, tab->resultsTotal() >= 0 ? QLocale().toString(tab->resultsTotal()) : QStringLiteral("-"));
		item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
		item->setData(0, Qt::UserRole, i);
		if (tab->isLocked()) {
			item->setIcon(0, icon69("lock", uiColors().dim, 14));
		} else if (tab == m_current) {
			item->setIcon(0, icon69("right", uiColors().accent, 14));
		}
	}
	updateButtons();
}

QList<SearchTab*> TabManager::selected() const
{
	QList<SearchTab*> ret;
	for (const QTreeWidgetItem *item : m_list->selectedItems()) {
		SearchTab *tab = m_tabs[item->data(0, Qt::UserRole).toInt()];
		if (!tab->isLocked()) {
			ret.append(tab);
		}
	}
	return ret;
}

void TabManager::updateButtons()
{
	const int count = selected().count();
	m_close->setEnabled(count > 0);
	m_info->setText(count > 0 ? tr("%n tab(s) selected", "", count) : tr("%n tab(s). Double click opens one.", "", m_list->topLevelItemCount()));
}
