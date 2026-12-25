#ifndef TAB_SIDEBAR_H
#define TAB_SIDEBAR_H

#include <QWidget>


class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QTabWidget;
class QTimer;
class SearchTab;

// 69: the search tabs as a list, with a small picture for each
class TabSidebar : public QWidget
{
	Q_OBJECT

	public:
		explicit TabSidebar(QTabWidget *tabs, QWidget *parent = nullptr);
		void addTab(SearchTab *tab);

	public slots:
		void refresh();

	signals:
		void newTab();
		void contextMenu(SearchTab *tab);
		void moved();
		void manage();
		void sortTabs(int sort); // TabManager::Sort
		void closeDuplicates();
		void randomTab();

	protected:
		bool eventFilter(QObject *object, QEvent *event) override;
		void changeEvent(QEvent *event) override;

	private:
		void refreshNow();
		void updateItem(QListWidgetItem *item, SearchTab *tab);
		void applyFilter();
		void applyOrder();
		SearchTab *tabOf(const QListWidgetItem *item) const;

		QTabWidget *m_tabs;
		QLabel *m_count;
		QLineEdit *m_filter;
		QListWidget *m_list;
		QTimer *m_timer;
		QList<SearchTab*> m_known;
		bool m_updating = false;
};

#endif // TAB_SIDEBAR_H
