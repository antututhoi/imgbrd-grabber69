#ifndef GROUP_CARD_DELEGATE_H
#define GROUP_CARD_DELEGATE_H

#include <QList>
#include <QStyledItemDelegate>
#include "downloader/download-query-group.h"
#include "downloader/download-query-image.h"


// 69: the rows of the download lists as cards; the same model and selection as the tables
class GroupCardDelegate : public QStyledItemDelegate
{
	Q_OBJECT

	public:
		GroupCardDelegate(QList<DownloadQueryGroup> *groups, QObject *parent);
		GroupCardDelegate(QList<DownloadQueryImage> *images, QObject *parent);
		QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
		void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
		QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

	private:
		QList<DownloadQueryGroup> *m_groups = nullptr;
		QList<DownloadQueryImage> *m_images = nullptr;
};

#endif // GROUP_CARD_DELEGATE_H
