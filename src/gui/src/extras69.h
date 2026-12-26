#ifndef EXTRAS69_H
#define EXTRAS69_H

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QSharedPointer>
#include <QString>
#include <QStringList>
#include "tags/tag-type.h"


class Image;
class Profile;
class QTimer;
class Tag;

// 69: everything the new features remember (liked pictures, marked and pinned tags, search history)
class Extras69 : public QObject
{
	Q_OBJECT

	public:
		struct Search
		{
			QString tags;
			QStringList sites;
			QDateTime date;
			bool star = false;
		};

		static Extras69 *get(Profile *profile);
		void reload(); // after a backup was restored

		// Tags
		const QStringList &markedTags() const;
		const QStringList &pinnedTags() const;
		void setMarked(const QString &tag, bool marked);
		void setPinned(const QString &tag, bool pinned);
		void setMarkedTags(const QStringList &tags);
		QStringList markedIn(const QList<Tag> &tags) const;
		static bool isAi(const QList<Tag> &tags);
		void rememberTypes(const QList<Tag> &tags); // artist, character... many sites only give them for a whole page
		TagType typeOf(const Tag &tag) const;

		// Pictures which were downloaded, also when the file was moved or deleted later
		bool wasDownloaded(const QSharedPointer<Image> &img) const;
		void addDownloaded(const QSharedPointer<Image> &img);

		// Searches
		const QList<Search> &searches() const;
		void addSearch(const QString &tags, const QStringList &sites);
		void setStar(const QString &tags, bool star);
		void removeSearch(const QString &tags);
		void clearSearches();

		// Liked pictures (newest first)
		QList<QSharedPointer<Image>> liked();
		int likedCount();
		bool isLiked(const QSharedPointer<Image> &img);
		void setLiked(const QSharedPointer<Image> &img, bool liked);

	signals:
		void tagsChanged();
		void searchesChanged();
		void downloaded(const QSharedPointer<Image> &img);
		void likedChanged(const QSharedPointer<Image> &img, bool liked);

	private:
		explicit Extras69(Profile *profile);
		void loadLiked();
		bool writeLiked();
		QByteArray toLine(const Image *img) const;
		void saveSearches();
		static QString key(const Image *img);

		Profile *m_profile;
		QStringList m_marked, m_pinned;
		QSet<QString> m_markedSet;
		QHash<QString, TagType> m_types;
		QList<Search> m_searches;
		QTimer *m_searchTimer;
		bool m_likedLoaded = false;
		QList<QSharedPointer<Image>> m_liked;
		QList<QByteArray> m_likedUnknown; // pictures of sites which are not installed now: kept as they are
		QSet<QString> m_likedKeys;
		QSet<QString> m_downloaded;
};

#endif // EXTRAS69_H
