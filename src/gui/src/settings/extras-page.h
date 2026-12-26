#ifndef EXTRAS_PAGE_H
#define EXTRAS_PAGE_H

#include <QColor>
#include <QHash>
#include <QList>
#include <QPair>
#include <QString>
#include <QWidget>


class Profile;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

// 69: options of the new features
class ExtrasPage : public QWidget
{
	Q_OBJECT

	public:
		explicit ExtrasPage(Profile *profile, QWidget *parent = nullptr);
		void save();

	private:
		QWidget *addGroup(const QString &title);
		void addSwitch(QWidget *group, const QString &key, bool def, const QString &text, const QString &tooltip = QString());
		void refreshLock();
		void addTileButtons(QWidget *group);
		void addMarks(QWidget *group);

		Profile *m_profile;
		QList<QPair<QString, QCheckBox*>> m_switches;
		QListWidget *m_tileButtons;
		QComboBox *m_markStyle;
		QHash<QString, QColor> m_markColors;
		QLineEdit *m_marked;
		QSpinBox *m_lockMinutes;
		QLabel *m_lockLabel;
		QPushButton *m_lockButton, *m_unlockButton;
};

#endif // EXTRAS_PAGE_H
