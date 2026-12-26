#ifndef FILTER_POPUP_H
#define FILTER_POPUP_H

#include <QFrame>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>


class Profile;
class QCheckBox;
class QPushButton;
class QVBoxLayout;
class Site;

// Rounded box which closes when clicking outside of it
class PopupBox : public QFrame
{
	Q_OBJECT

	public:
		explicit PopupBox(QWidget *parent);
		void showUnder(QWidget *button);

	protected:
		void paintEvent(QPaintEvent *event) override;
		void showEvent(QShowEvent *event) override;
};

// 69: search codes (rating:, order:, score:...) as buttons
class FilterPopup : public PopupBox
{
	Q_OBJECT

	public:
		FilterPopup(Site *site, const QString &search, QWidget *parent);

	signals:
		void search(const QString &tags);
		void advanced();

	private:
		QVBoxLayout *addGroup(const QString &title);
		void addChoice(const QString &group, const QString &title, const QList<QPair<QString, QString>> &choices);
		QString result() const;

		Site *m_site;
		QStringList m_other; // the tags which are not filters
		QVBoxLayout *m_layout;
		QMap<QString, QList<QPushButton*>> m_groups;
		QStringList m_order;
};

// 69: what the wall hides
class HidePopup : public PopupBox
{
	Q_OBJECT

	public:
		HidePopup(Profile *profile, QWidget *parent);
		static const QList<QPair<QString, QString>> &choices();
		static bool anyActive(Profile *profile);

	signals:
		void changed();
};

#endif // FILTER_POPUP_H
