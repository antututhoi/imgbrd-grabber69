#ifndef SITE_EXTRAS_H
#define SITE_EXTRAS_H

#include <QDate>
#include <QList>
#include <QRectF>
#include <QSharedPointer>
#include <QString>
#include <functional>
#include "tags/tag.h"


class Image;
class NetworkReply;
class QObject;
class Site;

struct SiteComment
{
	QString author, date, body;
	int score = 0;
};

struct SiteNote
{
	QRectF rect; // in pixels of the full size picture
	QString body;
};

// 69: things some sites can give in addition to the pictures. Every function is asynchronous;
// "context" is the object the callback belongs to (nothing is called after it is deleted).
class SiteExtras
{
	public:
		enum Kind { Danbooru2, Moebooru, Gelbooru, E621, Philomena, Other };
		static Kind kind(const Site *site);

		static NetworkReply *suggestions(Site *site, const QString &term, QObject *context, const std::function<void(const QList<Tag> &)> &callback);
	private:
		static NetworkReply *suggestions(Site *site, const QString &term, QObject *context, const std::function<void(const QList<Tag> &)> &callback, bool second);

	public:
		static bool hasComments(const Site *site);
		static void comments(const QSharedPointer<Image> &img, QObject *context, const std::function<void(bool, const QList<SiteComment> &)> &callback);
		static bool hasNotes(const Site *site);
		static void notes(const QSharedPointer<Image> &img, QObject *context, const std::function<void(bool, const QList<SiteNote> &)> &callback);

		// Search codes which mean the same thing on every site, but are written differently
		static QStringList ratings(const Site *site);
		static QString order(const Site *site, const QString &order); // score, favorites, random, oldest
		static QString kindOfFile(const Site *site, const QString &kind); // picture, gif, video
		static QString age(const Site *site, const QString &age); // day, week, month, year
		static QString shape(const Site *site, const QString &shape); // landscape, portrait
		static QString noAi(const Site *site);
		static bool hasNumbers(const Site *site); // score:>=, width:>=

		static QString plainText(QString text); // removes HTML and DText codes
};

#endif // SITE_EXTRAS_H
