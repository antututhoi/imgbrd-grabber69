#ifndef SHORTCUTS_PAGE_H
#define SHORTCUTS_PAGE_H

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>


class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;

// 69: options page with every action and its keys, mouse buttons and wheel
class ShortcutsPage : public QWidget
{
	Q_OBJECT

	public:
		explicit ShortcutsPage(QWidget *parent = nullptr);
		void save();

	private:
		struct Row
		{
			QString id, group;
			QWidget *widget;
			QHBoxLayout *chips;
			QPushButton *reset;
		};

		void fillRow(const Row &row);
		void ask(const QString &id, const QString &old);
		void applyFilter();
		void refreshAll();

		QList<Row> m_rows;
		QHash<QString, QWidget*> m_titles;
		QHash<QString, QStringList> m_bindings; // saved with the other options
		QLineEdit *m_filter;
		QLabel *m_nothing;
};

#endif // SHORTCUTS_PAGE_H
