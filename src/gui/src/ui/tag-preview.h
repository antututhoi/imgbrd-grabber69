#ifndef TAG_PREVIEW_H
#define TAG_PREVIEW_H

#include <QList>
#include <QPointer>
#include <QSharedPointer>
#include <QString>
#include "tags/tag.h"
#include "ui/filter-popup.h"


class Image;
class Page;
class Profile;
class QGridLayout;
class QLabel;
class SearchTab;
class Site;

// 69: small window with a few pictures of a tag, and what can be done with it
class TagPreview : public PopupBox
{
	Q_OBJECT

	public:
		TagPreview(Profile *profile, const Tag &tag, Site *site, SearchTab *tab, const QList<SearchTab*> &tabs, QWidget *parent);
		void showAt(const QPoint &pos);

	signals:
		void open(const QString &tag);
		void openInNewTab(const QString &tag);
		void changeSearch(const QString &tag, const QString &prefix);
		void goToTab(SearchTab *tab);

	private:
		void loaded(Page *page);

		Profile *m_profile;
		QGridLayout *m_grid;
		QLabel *m_status;
		QSharedPointer<Page> m_page;
};

#endif // TAG_PREVIEW_H
