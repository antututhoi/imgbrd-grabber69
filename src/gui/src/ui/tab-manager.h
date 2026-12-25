#ifndef TAB_MANAGER_H
#define TAB_MANAGER_H

#include <QDialog>
#include <QList>


class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class SearchTab;

// 69: all the tabs in one list, to sort, filter and close many at once
class TabManager : public QDialog
{
	Q_OBJECT

	public:
		enum Sort { ByName, BySite, ByCount, Shuffle, Reverse };
		TabManager(const QList<SearchTab*> &tabs, SearchTab *current, QWidget *parent);
		static QList<SearchTab*> sorted(QList<SearchTab*> tabs, Sort sort);
		static QList<SearchTab*> duplicates(const QList<SearchTab*> &tabs, SearchTab *keep);

	signals:
		void goToTab(SearchTab *tab);
		void closeTabs(const QList<SearchTab*> &tabs);
		void orderChanged(const QList<SearchTab*> &tabs);

	private:
		void fill();
		void updateButtons();
		QList<SearchTab*> selected() const;

		QList<SearchTab*> m_tabs;
		SearchTab *m_current;
		QLineEdit *m_filter;
		QComboBox *m_site, *m_show;
		QTreeWidget *m_list;
		QLabel *m_info;
		QPushButton *m_close;
};

#endif // TAB_MANAGER_H
