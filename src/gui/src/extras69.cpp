#include "extras69.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QTimer>
#include "logger.h"
#include "models/image.h"
#include "models/profile.h"
#include "models/site.h"
#include "tags/tag.h"

static const int MAX_SEARCHES = 500;


Extras69 *Extras69::get(Profile *profile)
{
	static QHash<Profile*, Extras69*> instances;
	Extras69 *&instance = instances[profile];
	if (instance == nullptr) {
		instance = new Extras69(profile);
	}
	return instance;
}

Extras69::Extras69(Profile *profile)
	: QObject(profile), m_profile(profile)
{
	m_searchTimer = new QTimer(this);
	m_searchTimer->setSingleShot(true);
	m_searchTimer->setInterval(400);
	connect(m_searchTimer, &QTimer::timeout, this, &Extras69::saveSearches);
	reload();
}

void Extras69::reload()
{
	m_searchTimer->stop();
	m_searches.clear();
	m_liked.clear();
	m_likedKeys.clear();
	m_likedUnknown.clear();
	m_likedLoaded = false;

	QSettings *settings = m_profile->getSettings();
	m_marked = settings->value("Extras/markedTags").toString().split(' ', Qt::SkipEmptyParts);
	m_pinned = settings->value("Extras/pinnedTags").toString().split(' ', Qt::SkipEmptyParts);
	m_markedSet = QSet<QString>(m_marked.begin(), m_marked.end());

	QFile file(m_profile->getPath() + "/69-searches.json");
	if (file.open(QFile::ReadOnly)) {
		for (const auto &value : QJsonDocument::fromJson(file.readAll()).array()) {
			const QJsonObject object = value.toObject();
			Search search;
			search.tags = object["tags"].toString();
			for (const auto &site : object["sites"].toArray()) {
				search.sites.append(site.toString());
			}
			search.date = QDateTime::fromString(object["date"].toString(), Qt::ISODate);
			search.star = object["star"].toBool();
			if (!search.tags.isEmpty()) {
				m_searches.append(search);
			}
		}
	}
	m_downloaded.clear();
	QFile downloads(m_profile->getPath() + "/69-downloaded.txt");
	if (downloads.open(QFile::ReadOnly)) {
		while (!downloads.atEnd()) {
			const QString line = QString::fromUtf8(downloads.readLine()).trimmed();
			if (!line.isEmpty()) {
				m_downloaded.insert(line);
			}
		}
	}

	emit tagsChanged();
	emit searchesChanged();
	emit likedChanged({}, false);
}

bool Extras69::wasDownloaded(const QSharedPointer<Image> &img) const
{ return !img.isNull() && m_downloaded.contains(key(img.data())); }

void Extras69::addDownloaded(const QSharedPointer<Image> &img)
{
	if (img.isNull()) {
		return;
	}
	const QString line = key(img.data());
	if (!m_downloaded.contains(line)) {
		m_downloaded.insert(line);
		QFile file(m_profile->getPath() + "/69-downloaded.txt");
		if (file.open(QFile::WriteOnly | QFile::Append)) {
			file.write(line.toUtf8() + "\n");
		}
	}
	emit downloaded(img);
}


const QStringList &Extras69::markedTags() const
{ return m_marked; }
const QStringList &Extras69::pinnedTags() const
{ return m_pinned; }

void Extras69::setMarkedTags(const QStringList &tags)
{
	m_marked = tags;
	m_marked.removeDuplicates();
	m_markedSet = QSet<QString>(m_marked.begin(), m_marked.end());
	m_profile->getSettings()->setValue("Extras/markedTags", m_marked.join(' '));
	emit tagsChanged();
}

void Extras69::setMarked(const QString &tag, bool marked)
{
	QStringList tags = m_marked;
	tags.removeAll(tag);
	if (marked) {
		tags.append(tag);
	}
	setMarkedTags(tags);
}

void Extras69::setPinned(const QString &tag, bool pinned)
{
	m_pinned.removeAll(tag);
	if (pinned) {
		m_pinned.append(tag);
	}
	m_profile->getSettings()->setValue("Extras/pinnedTags", m_pinned.join(' '));
	emit tagsChanged();
}

QStringList Extras69::markedIn(const QList<Tag> &tags) const
{
	QStringList ret;
	if (!m_markedSet.isEmpty()) {
		for (const Tag &tag : tags) {
			if (m_markedSet.contains(tag.text())) {
				ret.append(tag.text());
			}
		}
	}
	return ret;
}

void Extras69::rememberTypes(const QList<Tag> &tags)
{
	for (const Tag &tag : tags) {
		if (!tag.type().isUnknown()) {
			m_types.insert(tag.text(), tag.type());
		}
	}
}
TagType Extras69::typeOf(const Tag &tag) const
{ return tag.type().isUnknown() ? m_types.value(tag.text()) : tag.type(); }

bool Extras69::isAi(const QList<Tag> &tags)
{
	static const QSet<QString> names { "ai_generated", "ai-generated", "ai_art", "ai-assisted", "ai_assisted", "ai_created", "stable_diffusion", "novelai", "nai_diffusion", "midjourney" };
	for (const Tag &tag : tags) {
		if (names.contains(QString(tag.text()).replace(' ', '_').toLower())) {
			return true;
		}
	}
	return false;
}


const QList<Extras69::Search> &Extras69::searches() const
{ return m_searches; }

void Extras69::addSearch(const QString &tags, const QStringList &sites)
{
	const QString clean = tags.simplified();
	if (clean.isEmpty() || !m_profile->getSettings()->value("Extras/searchHistory", true).toBool()) {
		return;
	}

	Search search;
	search.tags = clean;
	search.sites = sites;
	search.date = QDateTime::currentDateTime();
	for (int i = 0; i < m_searches.count(); ++i) {
		if (m_searches[i].tags == clean) {
			search.star = m_searches[i].star;
			m_searches.removeAt(i);
			break;
		}
	}
	m_searches.prepend(search);

	// The oldest go first, but never the ones with a star
	for (int i = m_searches.count() - 1; i > 0 && m_searches.count() > MAX_SEARCHES; --i) {
		if (!m_searches[i].star) {
			m_searches.removeAt(i);
		}
	}
	m_searchTimer->start();
	emit searchesChanged();
}

void Extras69::setStar(const QString &tags, bool star)
{
	for (Search &search : m_searches) {
		if (search.tags == tags) {
			search.star = star;
		}
	}
	m_searchTimer->start();
	emit searchesChanged();
}

void Extras69::removeSearch(const QString &tags)
{
	for (int i = m_searches.count() - 1; i >= 0; --i) {
		if (m_searches[i].tags == tags) {
			m_searches.removeAt(i);
		}
	}
	m_searchTimer->start();
	emit searchesChanged();
}

void Extras69::clearSearches()
{
	for (int i = m_searches.count() - 1; i >= 0; --i) {
		if (!m_searches[i].star) {
			m_searches.removeAt(i);
		}
	}
	saveSearches();
	emit searchesChanged();
}

void Extras69::saveSearches()
{
	QJsonArray array;
	for (const Search &search : qAsConst(m_searches)) {
		QJsonObject object;
		object["tags"] = search.tags;
		object["sites"] = QJsonArray::fromStringList(search.sites);
		object["date"] = search.date.toString(Qt::ISODate);
		if (search.star) {
			object["star"] = true;
		}
		array.append(object);
	}
	QSaveFile file(m_profile->getPath() + "/69-searches.json");
	if (file.open(QFile::WriteOnly)) {
		file.write(QJsonDocument(array).toJson(QJsonDocument::Compact));
		file.commit();
	}
}


QString Extras69::key(const Image *img)
{
	if (!img->md5().isEmpty()) {
		return img->md5();
	}
	return (img->parentSite() != nullptr ? img->parentSite()->url() : QString()) + "/" + QString::number(img->id());
}

// One picture per line, so adding one does not write the whole file again
void Extras69::loadLiked()
{
	if (m_likedLoaded) {
		return;
	}
	m_likedLoaded = true;

	QFile file(m_profile->getPath() + "/69-liked.jsonl");
	if (!file.open(QFile::ReadOnly)) {
		return;
	}
	const auto &sites = m_profile->getSites();
	while (!file.atEnd()) {
		const QByteArray line = file.readLine().trimmed();
		if (line.isEmpty()) {
			continue;
		}
		QSharedPointer<Image> img(new Image(m_profile));
		if (!img->read(QJsonDocument::fromJson(line).object(), sites)) {
			m_likedUnknown.append(line);
			continue;
		}
		const QString id = key(img.data());
		if (!m_likedKeys.contains(id)) {
			m_likedKeys.insert(id);
			m_liked.prepend(img);
		}
	}
}

QByteArray Extras69::toLine(const Image *img) const
{
	QJsonObject object;
	img->write(object);
	QJsonArray tags;
	for (Tag tag : img->tags()) {
		tag.setType(typeOf(tag));
		QJsonObject json;
		tag.write(json);
		tags.append(json);
	}
	object["tags"] = tags;
	return QJsonDocument(object).toJson(QJsonDocument::Compact) + "\n";
}

bool Extras69::writeLiked()
{
	QSaveFile file(m_profile->getPath() + "/69-liked.jsonl");
	if (!file.open(QFile::WriteOnly)) {
		log(QStringLiteral("Could not save the liked pictures: %1").arg(file.errorString()), Logger::Error);
		return false;
	}
	for (const QByteArray &line : qAsConst(m_likedUnknown)) {
		file.write(line + "\n");
	}
	for (int i = m_liked.count() - 1; i >= 0; --i) {
		file.write(toLine(m_liked[i].data()));
	}
	return file.commit();
}

QList<QSharedPointer<Image>> Extras69::liked()
{
	loadLiked();
	return m_liked;
}
int Extras69::likedCount()
{
	loadLiked();
	return m_liked.count();
}

bool Extras69::isLiked(const QSharedPointer<Image> &img)
{
	loadLiked();
	return !img.isNull() && m_likedKeys.contains(key(img.data()));
}

void Extras69::setLiked(const QSharedPointer<Image> &img, bool liked)
{
	if (img.isNull() || isLiked(img) == liked) {
		return;
	}

	const QString id = key(img.data());
	if (liked) {
		m_likedKeys.insert(id);
		m_liked.prepend(img);
		QFile file(m_profile->getPath() + "/69-liked.jsonl");
		if (file.open(QFile::Append)) {
			file.write(toLine(img.data()));
		} else {
			log(QStringLiteral("Could not save the liked picture: %1").arg(file.errorString()), Logger::Error);
		}
	} else {
		m_likedKeys.remove(id);
		for (int i = m_liked.count() - 1; i >= 0; --i) {
			if (key(m_liked[i].data()) == id) {
				m_liked.removeAt(i);
			}
		}
		writeLiked();
	}
	emit likedChanged(img, liked);
}
