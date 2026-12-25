#include "site-extras.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <QUrl>
#include <QXmlStreamReader>
#include <algorithm>
#include "logger.h"
#include "models/image.h"
#include "models/site.h"
#include "network/network-reply.h"


SiteExtras::Kind SiteExtras::kind(const Site *site)
{
	const QString &type = site->type();
	if (type == QLatin1String("Danbooru (2.0)")) {
		return Danbooru2;
	}
	if (type == QLatin1String("Moebooru") || type == QLatin1String("Danbooru") || type == QLatin1String("Sankaku")) {
		return Moebooru;
	}
	if (type == QLatin1String("Gelbooru (0.2)")) {
		return Gelbooru;
	}
	if (type == QLatin1String("E621")) {
		return E621;
	}
	if (type == QLatin1String("Philomena")) {
		return Philomena;
	}
	return Other;
}

static QUrl apiUrl(Site *site, const QString &path)
{
	QString url = site->baseUrl() + path;
	if (site->url() == QLatin1String("rule34.xxx")) {
		url.replace("://rule34.xxx", "://api.rule34.xxx");
	}
	return QUrl(site->fixLoginUrl(url));
}

static NetworkReply *request(Site *site, const QString &path, QObject *context, const std::function<void(bool, const QByteArray &)> &callback)
{
	NetworkReply *reply = site->get(apiUrl(site, path), Site::QueryType::Details);
	QObject::connect(reply, &NetworkReply::finished, context, [reply, callback]() {
		reply->deleteLater();
		const bool ok = reply->error() == NetworkReply::NetworkError::NoError;
		callback(ok, ok ? reply->readAll() : QByteArray());
	});
	return reply;
}

// All the elements named "name" of an XML answer, as attributes
static QList<QMap<QString, QString>> xmlElements(const QByteArray &data, const QString &name)
{
	QList<QMap<QString, QString>> ret;
	QXmlStreamReader xml(data);
	while (!xml.atEnd()) {
		if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == name) {
			QMap<QString, QString> values;
			for (const auto &attribute : xml.attributes()) {
				values.insert(attribute.name().toString(), attribute.value().toString());
			}
			if (values.isEmpty()) {
				// <tag><name>...</name></tag>
				while (xml.readNextStartElement()) {
					const QString key = xml.name().toString();
					values.insert(key, xml.readElementText(QXmlStreamReader::SkipChildElements));
				}
			}
			ret.append(values);
		}
	}
	return ret;
}

static QString typeName(const QString &type, bool e621)
{
	static const QMap<QString, QString> names {
		{ "0", "general" }, { "1", "artist" }, { "3", "copyright" }, { "4", "character" }, { "5", "metadata" },
		{ "tag", "general" }, { "metadata", "meta" }
	};
	if (type == QLatin1String("5")) {
		return e621 ? "species" : "meta";
	}
	if (type == QLatin1String("7")) {
		return "meta";
	}
	return names.value(type, type.isEmpty() || type.at(0).isDigit() ? QStringLiteral("general") : type);
}


NetworkReply *SiteExtras::suggestions(Site *site, const QString &term, QObject *context, const std::function<void(const QList<Tag> &)> &callback)
{ return suggestions(site, term, context, callback, false); }

NetworkReply *SiteExtras::suggestions(Site *site, const QString &term, QObject *context, const std::function<void(const QList<Tag> &)> &callback, bool second)
{
	const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(term));
	const Kind type = kind(site);

	QString path;
	switch (type)
	{
		case Danbooru2:
			path = "/autocomplete.json?search[query]=" + encoded + "&search[type]=tag_query&limit=12";
			break;
		case Moebooru:
			path = (site->type() == QLatin1String("Sankaku") ? "/tag/index.json?limit=12&order=count&name=" : "/tag.json?limit=12&order=count&name=") + encoded + "*";
			break;
		case Gelbooru:
			path = second ? "/autocomplete.php?q=" + encoded : site->url().endsWith("gelbooru.com")
				? "/index.php?page=autocomplete2&type=tag_query&limit=12&term=" + encoded
				: "/index.php?page=dapi&s=tag&q=index&order=count&direction=desc&limit=12&name_pattern=" + encoded + "%25";
			break;
		case E621:
			path = "/tags.json?limit=12&search[order]=count&search[name_matches]=" + encoded + "*";
			break;
		case Philomena:
			path = "/api/v1/json/search/tags?per_page=12&q=" + encoded + "*";
			break;
		default:
			return nullptr;
	}

	return request(site, path, context, [=](bool ok, const QByteArray &data) {
		QList<Tag> tags;
		auto add = [&](const QString &name, const QString &category, int count) {
			if (!name.isEmpty()) {
				tags.append(Tag(name, typeName(category, type == E621), count));
			}
		};
		if (ok && data.trimmed().startsWith('<')) {
			for (const auto &values : xmlElements(data, "tag")) {
				add(values["name"], values["type"], values["count"].toInt());
			}
		} else if (ok) {
			const QJsonDocument document = QJsonDocument::fromJson(data);
			const QJsonArray array = document.isArray() ? document.array() : document.object()[document.object().contains("tag") ? "tag" : "tags"].toArray();
			for (const auto &value : array) {
				const QJsonObject object = value.toObject();
				auto number = [&](const QString &key) { return object[key].isString() ? object[key].toString().toInt() : object[key].toInt(); };
				auto text = [&](const QString &key) { return object[key].isDouble() ? QString::number(object[key].toInt()) : object[key].toString(); };
				const QString name = object.contains("value") ? text("value") : text("name");
				const QString category = object.contains("category") ? text("category") : text("type");
				int count = object.contains("post_count") ? number("post_count") : (object.contains("images") ? number("images") : number("count"));
				if (second && count == 0) { // { "label": "sky (1234)", "value": "sky" }
					static const QRegularExpression inLabel(R"(\((\d+)\)\s*$)");
					count = inLabel.match(object["label"].toString()).captured(1).toInt();
				}
				add(QString(name).replace(' ', '_'), category, count);
			}
		}

		// Some of these sites closed their tag list, but have this other page
		if (tags.isEmpty() && type == Gelbooru && !second && !site->url().endsWith("gelbooru.com")) {
			suggestions(site, term, context, callback, true);
			return;
		}
		callback(tags);
	});
}


bool SiteExtras::hasComments(const Site *site)
{
	const Kind type = kind(site);
	return type == Danbooru2 || type == Moebooru || type == Gelbooru || type == E621 || type == Philomena;
}

void SiteExtras::comments(const QSharedPointer<Image> &img, QObject *context, const std::function<void(bool, const QList<SiteComment> &)> &callback)
{
	Site *site = img->parentSite();
	const QString id = QString::number(img->id());
	QString path;
	switch (kind(site))
	{
		case Danbooru2:
			path = "/comments.json?group_by=comment&limit=100&only=id,created_at,creator,body,score,is_deleted&search[post_id]=" + id;
			break;
		case Moebooru:
			path = (site->type() == QLatin1String("Sankaku") ? "/comment/index.json?post_id=" : "/comment.json?post_id=") + id;
			break;
		case Gelbooru:
			path = "/index.php?page=dapi&s=comment&q=index&post_id=" + id;
			break;
		case E621:
			path = "/comments.json?group_by=comment&limit=100&search[post_id]=" + id;
			break;
		case Philomena:
			path = "/api/v1/json/search/comments?per_page=50&q=image_id:" + id;
			break;
		default:
			callback(false, {});
			return;
	}

	request(site, path, context, [callback](bool ok, const QByteArray &data) {
		QList<SiteComment> comments;
		if (ok && data.trimmed().startsWith('<')) {
			for (const auto &values : xmlElements(data, "comment")) {
				SiteComment comment;
				comment.author = values["creator"];
				comment.date = values["created_at"].left(16);
				comment.body = plainText(values["body"]);
				comments.append(comment);
			}
		} else if (ok) {
			const QJsonDocument document = QJsonDocument::fromJson(data);
			const QJsonArray array = document.isArray() ? document.array() : document.object()["comments"].toArray();
			for (const auto &value : array) {
				const QJsonObject object = value.toObject();
				if (object["is_deleted"].toBool() || object["is_hidden"].toBool()) {
					continue;
				}
				SiteComment comment;
				comment.author = object["creator"].isObject() ? object["creator"].toObject()["name"].toString()
					: (object.contains("creator_name") ? object["creator_name"].toString() : (object.contains("author") ? object["author"].toString() : object["creator"].toString()));
				comment.date = QString(object["created_at"].toString()).replace('T', ' ').left(16);
				comment.body = plainText(object["body"].toString());
				comment.score = object["score"].toInt();
				comments.append(comment);
			}
			// These sites give the newest first
			std::reverse(comments.begin(), comments.end());
		}
		callback(ok, comments);
	});
}


bool SiteExtras::hasNotes(const Site *site)
{
	const Kind type = kind(site);
	return type == Danbooru2 || type == Moebooru || type == Gelbooru || type == E621;
}

void SiteExtras::notes(const QSharedPointer<Image> &img, QObject *context, const std::function<void(bool, const QList<SiteNote> &)> &callback)
{
	Site *site = img->parentSite();
	const QString id = QString::number(img->id());
	QString path;
	switch (kind(site))
	{
		case Danbooru2:
		case E621:
			path = "/notes.json?limit=200&search[is_active]=true&search[post_id]=" + id;
			break;
		case Moebooru:
			path = (site->type() == QLatin1String("Sankaku") ? "/note/index.json?post_id=" : "/note.json?post_id=") + id;
			break;
		case Gelbooru:
			path = "/index.php?page=dapi&s=note&q=index&post_id=" + id;
			break;
		default:
			callback(false, {});
			return;
	}

	request(site, path, context, [callback](bool ok, const QByteArray &data) {
		QList<SiteNote> notes;
		if (ok && data.trimmed().startsWith('<')) {
			for (const auto &values : xmlElements(data, "note")) {
				if (values["is_active"] != QLatin1String("false")) {
					notes.append({ QRectF(values["x"].toDouble(), values["y"].toDouble(), values["width"].toDouble(), values["height"].toDouble()), plainText(values["body"]) });
				}
			}
		} else if (ok) {
			const QJsonDocument document = QJsonDocument::fromJson(data);
			const QJsonArray array = document.isArray() ? document.array() : document.object()["notes"].toArray();
			for (const auto &value : array) {
				const QJsonObject object = value.toObject();
				if (!object.contains("is_active") || object["is_active"].toBool()) {
					notes.append({ QRectF(object["x"].toDouble(), object["y"].toDouble(), object["width"].toDouble(), object["height"].toDouble()), plainText(object["body"].toString()) });
				}
			}
		}
		callback(ok, notes);
	});
}


QString SiteExtras::plainText(QString text)
{
	static const QRegularExpression quote(R"(\[quote\](.*?)\[/quote\])", QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression link(R"re("([^"]+)":\[?(https?://[^\s\]]+|/[^\s\]]+)\]?)re");
	static const QRegularExpression wiki(R"(\[\[(?:[^\]|]*\|)?([^\]]+)\]\])");
	static const QRegularExpression codes(R"(\[/?(b|i|u|s|tn|spoiler|spoilers|expand|section|code|nodtext|sup|sub|color)(=[^\]]*)?\])", QRegularExpression::CaseInsensitiveOption);
	text.replace(quote, "« \\1 »\n");
	text.replace(link, "\\1");
	text.replace(wiki, "\\1");
	text.remove(codes);
	if (text.contains('<') || text.contains('&')) {
		text.replace("\r\n", "\n");
		text.replace("\n", "<br/>");
		text = QTextDocumentFragment::fromHtml(text).toPlainText();
	}
	return text.trimmed();
}


QStringList SiteExtras::ratings(const Site *site)
{
	switch (kind(site))
	{
		case Danbooru2: return { "general", "sensitive", "questionable", "explicit" };
		case Gelbooru: return site->url().endsWith("gelbooru.com") ? QStringList { "general", "sensitive", "questionable", "explicit" } : QStringList { "safe", "questionable", "explicit" };
		case Moebooru:
		case E621: return { "safe", "questionable", "explicit" };
		default: return {};
	}
}

QString SiteExtras::order(const Site *site, const QString &order)
{
	const Kind type = kind(site);
	if (type == Gelbooru) {
		return order == "score" ? "sort:score" : (order == "random" ? "sort:random" : (order == "oldest" ? "sort:id:asc" : QString()));
	}
	if (type == Danbooru2 || type == Moebooru || type == E621) {
		if (order == "favorites") {
			return type == Moebooru ? QString() : QStringLiteral("order:favcount");
		}
		return order == "oldest" ? "order:id" : "order:" + order;
	}
	return {};
}

QString SiteExtras::kindOfFile(const Site *site, const QString &kind)
{
	switch (SiteExtras::kind(site))
	{
		case Danbooru2: return kind == "picture" ? "-animated" : (kind == "gif" ? "filetype:gif" : "video");
		case Gelbooru: return kind == "picture" ? "-animated" : (kind == "gif" ? "animated -video" : "video");
		case E621: return kind == "picture" ? "-animated" : (kind == "gif" ? "type:gif" : "type:webm");
		default: return {};
	}
}

QString SiteExtras::age(const Site *site, const QString &age)
{
	switch (kind(site))
	{
		case Danbooru2: {
			static const QMap<QString, QString> ages { { "day", "1d" }, { "week", "1w" }, { "month", "1mo" }, { "year", "1y" } };
			return "age:<" + ages.value(age);
		}
		case E621: return "date:" + age;
		case Moebooru: {
			const QDate today = QDate::currentDate();
			const QDate from = age == "day" ? today.addDays(-1) : (age == "week" ? today.addDays(-7) : (age == "month" ? today.addMonths(-1) : today.addYears(-1)));
			return "date:>=" + from.toString(Qt::ISODate);
		}
		default: return {};
	}
}

QString SiteExtras::shape(const Site *site, const QString &shape)
{
	const Kind type = kind(site);
	if (type == Danbooru2 || type == E621) {
		return shape == "landscape" ? "ratio:>=1.2" : "ratio:<=0.9";
	}
	return {};
}

QString SiteExtras::noAi(const Site *site)
{
	switch (kind(site))
	{
		case Danbooru2: return "-ai-generated";
		case Gelbooru: return site->url().endsWith("gelbooru.com") || site->url().endsWith("safebooru.org") ? "-ai-generated" : "-ai_generated";
		case E621: return "-ai_generated";
		default: return {};
	}
}

bool SiteExtras::hasNumbers(const Site *site)
{
	const Kind type = kind(site);
	return type == Danbooru2 || type == Moebooru || type == Gelbooru || type == E621;
}
