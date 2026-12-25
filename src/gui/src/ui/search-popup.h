#ifndef SEARCH_POPUP_H
#define SEARCH_POPUP_H

#include <QFrame>
#include <QList>
#include <QPointer>
#include <QStringList>
#include <functional>
#include "tags/tag.h"


class NetworkReply;
class Profile;
class QListWidget;
class QListWidgetItem;
class QTimer;
class Site;
class TextEdit;

// 69: list under the search field: history, pinned tags, and tag suggestions of the site while typing
class SearchPopup : public QFrame
{
	Q_OBJECT

	public:
		SearchPopup(TextEdit *edit, Profile *profile, std::function<QList<Site*>()> sites, std::function<QStringList()> words);

	signals:
		void search(const QString &tags);

	protected:
		bool eventFilter(QObject *object, QEvent *event) override;

	private:
		enum Kind { Header, History, Pinned, Suggestion };
		void refresh(bool browse = false); // browse: the history, whatever is written
		void showList();
		void hideList();
		void addHeader(const QString &text);
		QListWidgetItem *addRow(Kind kind, const QString &text, const QString &info, const QColor &color, bool star = false);
		void addTags(const QList<Tag> &tags);
		void accept(QListWidgetItem *item);
		void move(int step);
		void moreMenu(QListWidgetItem *item);
		QString word() const;
		void replaceWord(const QString &tag);

		TextEdit *m_edit;
		Profile *m_profile;
		std::function<QList<Site*>()> m_sites;
		std::function<QStringList()> m_words;
		QListWidget *m_list;
		QTimer *m_timer;
		QPointer<NetworkReply> m_reply;
		QString m_word;
		bool m_changing = false;
};

#endif // SEARCH_POPUP_H
