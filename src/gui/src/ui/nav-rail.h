#ifndef NAV_RAIL_H
#define NAV_RAIL_H

#include <QAbstractButton>
#include <QList>
#include <QString>
#include <QWidget>


class QVBoxLayout;

// 69: one entry of the icon bar on the left
class RailButton : public QAbstractButton
{
	Q_OBJECT

	public:
		RailButton(const QString &icon, const QString &text, QWidget *parent = nullptr);
		void clearHover();
		void setBadge(const QString &badge);
		QSize sizeHint() const override;

	protected:
		void paintEvent(QPaintEvent *event) override;
		void enterEvent(QEnterEvent *event) override;
		void leaveEvent(QEvent *event) override;

	private:
		QString m_icon;
		QString m_badge;
		bool m_hover = false;
};

class NavRail : public QWidget
{
	Q_OBJECT

	public:
		explicit NavRail(QWidget *parent = nullptr);
		RailButton *addButton(const QString &icon, const QString &text, bool page);
		void addStretch();
		void setCurrent(RailButton *button);

	protected:
		void paintEvent(QPaintEvent *event) override;

	private:
		QVBoxLayout *m_layout;
		QList<RailButton*> m_pages;
};

#endif // NAV_RAIL_H
