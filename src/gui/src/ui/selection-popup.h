#ifndef SELECTION_POPUP_H
#define SELECTION_POPUP_H

#include <QList>
#include <QPair>
#include <QPointer>
#include <QSharedPointer>
#include "ui/filter-popup.h"


class Image;
class QGridLayout;
class QLabel;
class SearchTab;
class WallTile;

// 69: every selected picture, also those of the other pages
class SelectionPopup : public PopupBox
{
	Q_OBJECT

	public:
		SelectionPopup(SearchTab *tab, QWidget *parent);
		void showOver(QWidget *area, int bottom);

	signals:
		void openImage(const QSharedPointer<Image> &img);

	private:
		void addTiles(int count);
		void refresh();

		QPointer<SearchTab> m_tab;
		QList<QSharedPointer<Image>> m_images; // also those which were unselected here, so they can come back
		QList<WallTile*> m_tiles;
		QWidget *m_content;
		QGridLayout *m_grid;
		QLabel *m_count;
		int m_columns = 5;
};

#endif // SELECTION_POPUP_H
