#ifndef TAG_CLOUD_H
#define TAG_CLOUD_H

#include <QColor>
#include <QList>
#include <QString>
#include <QWidget>
#include "tags/tag.h"


class Profile;

// 69: tags as coloured chips, grouped by type. One widget paints them all, so hundreds of tags stay fast.
class TagCloud : public QWidget
{
	Q_OBJECT

	public:
		explicit TagCloud(Profile *profile, QWidget *parent = nullptr);
		void setTags(const QList<Tag> &tags, const QList<Tag> &knownTypes = QList<Tag>());
		void setActive(const QStringList &active);
		bool hasHeightForWidth() const override;
		int heightForWidth(int width) const override;
		QSize sizeHint() const override;
		QSize minimumSizeHint() const override;
		QList<QRect> chipRects() const; // for the keyboard

	signals:
		void tagClicked(const QString &tag);
		void tagNewTab(const QString &tag);
		void tagMenu(const QString &tag);

	protected:
		bool event(QEvent *event) override;
		void paintEvent(QPaintEvent *event) override;
		void resizeEvent(QResizeEvent *event) override;
		void mouseMoveEvent(QMouseEvent *event) override;
		void leaveEvent(QEvent *event) override;
		void mousePressEvent(QMouseEvent *event) override;
		void mouseReleaseEvent(QMouseEvent *event) override;

	private:
		struct Chip
		{
			QString tag, label, count;
			QColor color;
			QRect rect;
			bool marked = false;
		};
		struct Group
		{
			QString title;
			QColor color;
			QRect rect;
			QList<Chip> chips;
		};

		int layoutChips(int width, QList<Group> &groups) const;
		const Chip *chipAt(const QPoint &pos) const;

		Profile *m_profile;
		QList<Group> m_groups;
		QStringList m_active;
		QString m_hover;
		QString m_pressed;
};

#endif // TAG_CLOUD_H
