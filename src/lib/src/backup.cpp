#include "backup.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <functional>
#include "functions.h"
#include "logger.h"
#include "models/favorite.h"
#include "models/profile.h"
#include "models/md5-database/md5-database-sqlite.h"
#include "utils/zip.h"
#include "reverse-search/reverse-search-engine.h"
#include "reverse-search/reverse-search-loader.h"


// Every file of the profile with something of the user in it, and what it belongs to
static const QList<QPair<QString, QString>> filesOfParts {
	{ "favorites.json", "favorites" }, { "viewitlater.txt", "favorites" },
	{ "69-liked.jsonl", "liked" }, { "69-downloaded.txt", "liked" }, { "md5s.txt", "liked" }, { "md5s.sqlite", "liked" },
	{ "ignore.txt", "blacklist" }, { "blacklist.txt", "blacklist" },
	{ "monitors.json", "monitors" }, { "restore.igl", "downloads" }, { "tabs.json", "tabs" },
	{ "history.json", "history" }, { "wordsc.txt", "history" }, { "filenamehistory.txt", "history" }, { "69-searches.json", "history" },
};
static const QString manifestFile = QStringLiteral("69-backup.json");

QStringList backupParts()
{ return { "options", "layout", "shortcuts", "tabs", "sites", "logins", "favorites", "liked", "blacklist", "monitors", "downloads", "history", "themes" }; }

static QStringList completeParts(const QStringList &parts)
{ return parts.isEmpty() ? backupParts() : parts; }

// Options, layout and shortcuts are in the same file
static QString partOfSetting(const QString &key)
{
	static const QStringList shortcuts { "Shortcuts69/", "Main/Shortcuts/", "Viewer/Shortcuts/" };
	static const QStringList layout { "state", "geometry", "Interface/downloadsHeader", "Interface/downloadsView", "Interface/folders69", "Interface/panels69", "Interface/workspace69", "Interface/detailsPicture", "Interface/wall" };
	for (const QString &start : shortcuts) {
		if (key.startsWith(start)) {
			return QStringLiteral("shortcuts");
		}
	}
	for (const QString &start : layout) {
		if (key.startsWith(start)) {
			return QStringLiteral("layout");
		}
	}
	return key.endsWith(QLatin1String("headerState")) || key.endsWith(QLatin1String("/geometry")) ? QStringLiteral("layout") : QStringLiteral("options");
}
static QString partOfSiteSetting(const QString &key)
{
	const bool login = key.startsWith(QLatin1String("auth/")) || key == QLatin1String("cookies") || key.startsWith(QLatin1String("cookies/"))
		|| key.compare(QLatin1String("Headers/Authorization"), Qt::CaseInsensitive) == 0 || key.compare(QLatin1String("Headers/Cookie"), Qt::CaseInsensitive) == 0;
	return login ? QStringLiteral("logins") : QStringLiteral("sites");
}

// Takes the wanted values of a settings file over, the others stay
static bool mergeSettings(const QString &from, const QString &to, const std::function<QString(const QString &key)> &partOf, const QStringList &parts)
{
	QDir().mkpath(QFileInfo(to).absolutePath());
	QSettings source(from, QSettings::IniFormat), target(to, QSettings::IniFormat);
	for (const QString &key : target.allKeys()) {
		if (parts.contains(partOf(key))) {
			target.remove(key);
		}
	}
	for (const QString &key : source.allKeys()) {
		if (parts.contains(partOf(key))) {
			target.setValue(key, source.value(key));
		}
	}
	target.sync();
	return target.status() == QSettings::NoError;
}

static QStringList partsInFolder(const QString &folder)
{
	QFile manifest(folder + "/" + manifestFile);
	if (manifest.open(QFile::ReadOnly)) {
		const QVariant parts = QJsonDocument::fromJson(manifest.readAll()).object()["parts"].toVariant();
		return parts.toStringList();
	}
	// Made before one could choose
	QStringList parts;
	if (QFile::exists(folder + "/settings.ini")) {
		parts << "options" << "layout" << "shortcuts";
	}
	for (const auto &file : filesOfParts) {
		if (QFile::exists(folder + "/" + file.first) && !parts.contains(file.second)) {
			parts.append(file.second);
		}
	}
	if (!parts.isEmpty() && QDir(folder + "/sites").exists()) {
		parts << "sites" << "logins";
	}
	if (!parts.isEmpty() && QDir(folder + "/themes").exists()) {
		parts << "themes";
	}
	return parts;
}

QStringList backupPartsOf(const QString &filePath)
{
	QTemporaryDir temp;
	return temp.isValid() && unzipFile(filePath, temp.path()) ? partsInFolder(temp.path()) : QStringList();
}

// Everything in a folder and its sub-folders, with the path it has in the backup
static void addFolder(QHash<QString, QString> &files, const QString &folder, const QString &name)
{
	QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString path = it.next();
		files.insert(path, name + "/" + QDir(folder).relativeFilePath(path));
	}
}

bool saveBackup(Profile *profile, const QString &filePath, const QStringList &chosen)
{
	QHash<QString, QString> files;
	const QStringList parts = completeParts(chosen);
	QTemporaryDir temp; // files with only a part of their values
	if (!temp.isValid()) {
		return false;
	}

	// Save any pending changes
	profile->sync();

	// Common files
	for (const auto &file : filesOfParts) {
		if (parts.contains(file.second)) {
			files.insert(profile->getPath() + "/" + file.first, file.first);
		}
	}
	const QString settings = profile->getPath() + "/settings.ini";
	const bool options = parts.contains("options"), layout = parts.contains("layout"), shortcuts = parts.contains("shortcuts");
	if (options && layout && shortcuts) {
		files.insert(settings, "settings.ini");
	} else if (options || layout || shortcuts) {
		mergeSettings(settings, temp.filePath("settings.ini"), partOfSetting, parts);
		files.insert(temp.filePath("settings.ini"), "settings.ini");
	}

	// Favorite thumbnails
	if (parts.contains("favorites")) {
		for (const Favorite &fav : profile->getFavorites()) {
			const QString relPath = "thumbs/" + fav.getName(true) + ".png";
			const QString favPath = savePath(relPath);
			files.insert(favPath, relPath);
		}
	}

	// Web services icons
	if (options) {
		ReverseSearchLoader loader(profile->getSettings());
		for (const auto &rse : loader.getAllReverseSearchEngines()) {
			const QString file = "webservices/" + QString::number(rse.id()) + ".ico";
			files.insert(profile->getPath() + "/" + file, file);
		}
	}

	// Sources: the list of sites, their options and logins, and the sources added by hand
	const bool sites = parts.contains("sites"), logins = parts.contains("logins");
	if (sites || logins) {
		QHash<QString, QString> all;
		const QString defaultSites = savePath("sites", true, false);
		const QString customSites = profile->getPath() + "/sites";
		addFolder(all, defaultSites, "sites");
		if (QDir(customSites).exists() && QDir(customSites).absolutePath() != QDir(defaultSites).absolutePath()) {
			// The files of the profile are the ones which are used
			QHash<QString, QString> custom;
			addFolder(custom, customSites, "sites");
			const QStringList names = custom.values();
			for (auto it = all.begin(); it != all.end();) {
				it = names.contains(it.value()) ? all.erase(it) : ++it;
			}
			all.insert(custom);
		}
		for (auto it = all.constBegin(); it != all.constEnd(); ++it) {
			const QString &name = it.value();
			if (name.endsWith(QLatin1String("/cookies.txt"))) {
				if (logins) {
					files.insert(it.key(), name);
				}
			} else if (name.endsWith(QLatin1String("/settings.ini")) && !(sites && logins)) {
				const QString reduced = temp.filePath(name);
				mergeSettings(it.key(), reduced, partOfSiteSetting, parts);
				files.insert(reduced, name);
			} else if (sites) {
				files.insert(it.key(), name);
			}
		}
	}

	// Themes
	if (parts.contains("themes")) {
		addFolder(files, savePath("themes", true, false), "themes");
	}

	// What is in it
	{
		QFile manifest(temp.filePath(manifestFile));
		if (!manifest.open(QFile::WriteOnly)) {
			return false;
		}
		manifest.write(QJsonDocument(QJsonObject { { "parts", QJsonArray::fromStringList(parts) } }).toJson(QJsonDocument::Compact));
		manifest.close();
		files.insert(temp.filePath(manifestFile), manifestFile);
	}

	// Filter non-existing files
	QHash<QString, QString> zipFiles;
	for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
		if (QFile::exists(it.key())) {
			zipFiles.insert(it.key(), it.value());
		}
	}

	// Close SQLite connections while copying files
	auto *md5Database = qobject_cast<Md5DatabaseSqlite*>(profile->md5Database());
	if (md5Database != nullptr) {
		md5Database->close();
	}

	// Create the backup ZIP
	const bool ok = createZip(filePath, zipFiles);
	if (!ok) {
		log("Failed to create backup ZIP file", Logger::Error);
	}

	// Re-open SQLite connections once we're done
	if (md5Database != nullptr) {
		md5Database->load();
	}

	return ok;
}

bool loadBackup(Profile *profile, const QString &filePath)
{
	// Create a temporary directory to store the extracted backup
	QTemporaryDir tmpDir;
	if (!tmpDir.isValid()) {
		log("Failed to create temporary directory to extract backup file", Logger::Error);
		return false;
	}

	// Unzip file
	if (!unzipFile(filePath, tmpDir.path())) {
		log("Failed to extract backup ZIP file", Logger::Error);
		return false;
	}

	// Save any pending settings changes
	profile->getSettings()->sync();

	// Close SQLite connections while copying files
	auto *md5Database = qobject_cast<Md5DatabaseSqlite*>(profile->md5Database());
	if (md5Database != nullptr) {
		md5Database->close();
	}

	// Common files
	static const QStringList backupFiles { "settings.ini", "favorites.json", "viewitlater.txt", "ignore.txt", "wordsc.txt", "blacklist.txt", "monitors.json", "history.json", "md5s.txt", "md5s.sqlite", "filenamehistory.txt", "69-liked.jsonl", "69-searches.json" };
	for (const QString &file : backupFiles) {
		const QString source = tmpDir.filePath(file);
		const QString target = profile->getPath() + "/" + file;

		if (QFile::exists(source)) {
			if (QFile::exists(target) && !QFile::remove(target)) {
				log("Could not remove existing " + file, Logger::Error);
				return false;
			}
			if (!QFile::copy(source, target)) {
				log("Could not restore " + file, Logger::Error);
				return false;
			}
		}
	}

	// Directories
	static const QMap<QString, QString> backupDirs {
		{"thumbs/", savePath("thumbs")},
		{"webservices/", profile->getPath() + "/webservices/"},
	};
	for (auto it = backupDirs.constBegin(); it != backupDirs.constEnd(); ++it) {
		const QString source = tmpDir.filePath(it.key());
		const QString &target = it.value();

		if (QFile::exists(source) && !copyRecursively(source, target, true)) {
			log("Could not restore " + it.key(), Logger::Error);
			return false;
		}
	}

	// Re-open SQLite connections once we're done
	if (md5Database != nullptr) {
		md5Database->load();
	}

	// Reload the profile
	profile->reload();

	// TODO(Bionus): restore.igl, tabs.json

	return true;
}


static const QString pendingFolder = QStringLiteral("restore-pending");

QString restoreSafetyFile()
{ return QStringLiteral("backup-before-restore.zip"); }

bool prepareRestore(Profile *profile, const QString &filePath, QString *error, const QStringList &parts)
{
	auto fail = [error](const QString &message) {
		log(message, Logger::Error);
		if (error != nullptr) {
			*error = message;
		}
		return false;
	};

	const QString target = profile->getPath() + "/" + pendingFolder;
	const QString temp = target + ".tmp";
	QDir(temp).removeRecursively();
	QDir(target).removeRecursively();
	if (!QDir().mkpath(temp)) {
		return fail(QCoreApplication::translate("Backup", "The folder of the program can't be written."));
	}
	if (!unzipFile(filePath, temp)) {
		QDir(temp).removeRecursively();
		return fail(QCoreApplication::translate("Backup", "The file could not be opened as a backup."));
	}

	// Any other ZIP file would "work" and do nothing
	const QStringList inside = partsInFolder(temp);
	if (inside.isEmpty()) {
		QDir(temp).removeRecursively();
		return fail(QCoreApplication::translate("Backup", "This ZIP file is not a Grabber backup."));
	}

	const QString safety = profile->getPath() + "/" + restoreSafetyFile();
	QFile::remove(safety);
	if (!saveBackup(profile, safety)) {
		QDir(temp).removeRecursively();
		return fail(QCoreApplication::translate("Backup", "The data you have now could not be saved first."));
	}

	// Remember what was chosen
	{
		QStringList wanted;
		for (const QString &part : completeParts(parts)) {
			if (inside.contains(part)) {
				wanted.append(part);
			}
		}
		QFile manifest(temp + "/" + manifestFile);
		if (!manifest.open(QFile::WriteOnly | QFile::Truncate)) {
			QDir(temp).removeRecursively();
			return fail(QCoreApplication::translate("Backup", "The folder of the program can't be written."));
		}
		manifest.write(QJsonDocument(QJsonObject { { "parts", QJsonArray::fromStringList(wanted) } }).toJson(QJsonDocument::Compact));
	}

	// Only complete folders have the final name
	if (!QDir().rename(temp, target)) {
		QDir(temp).removeRecursively();
		return fail(QCoreApplication::translate("Backup", "The folder of the program can't be written."));
	}
	return true;
}

// Source files are part of the program: a backup of an older version must not replace them, only what the user can change
static bool restoreSites(const QString &source, const QString &target, bool sites, bool logins)
{
	bool ok = true;
	QDirIterator it(source, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString from = it.next();
		const QString name = QDir(source).relativeFilePath(from);
		const QString to = target + "/" + name;
		const bool cookies = name.endsWith(QLatin1String("/cookies.txt"));
		const bool personal = cookies || name.endsWith(QLatin1String("/settings.ini")) || name.endsWith(QLatin1String("/sites.txt"));

		if (cookies ? !logins : (!sites && !name.endsWith(QLatin1String("/settings.ini")))) {
			continue;
		}
		if (name.endsWith(QLatin1String("/settings.ini")) && !(sites && logins)) {
			ok = mergeSettings(from, to, partOfSiteSetting, sites ? QStringList { "sites" } : QStringList { "logins" }) && ok;
			continue;
		}
		if (!QFile::exists(to)) {
			QDir().mkpath(QFileInfo(to).absolutePath());
			ok = QFile::copy(from, to) && ok;
		} else if (personal) {
			ok = QFile::remove(to) && QFile::copy(from, to) && ok;
		} else if (name.endsWith(QLatin1String("/sites-default.txt")) && !QFile::exists(QFileInfo(from).absolutePath() + "/sites.txt")) {
			QFile::remove(QFileInfo(to).absolutePath() + "/sites.txt"); // no site was added or removed at that time
		}
	}
	return ok;
}

// Adds what is missing
static bool copyMissing(const QString &source, const QString &target)
{
	bool ok = true;
	QDirIterator it(source, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString from = it.next();
		const QString to = target + "/" + QDir(source).relativeFilePath(from);
		if (!QFile::exists(to)) {
			QDir().mkpath(QFileInfo(to).absolutePath());
			ok = QFile::copy(from, to) && ok;
		}
	}
	return ok;
}

bool applyPendingRestore(const QString &profilePath)
{
	const QString source = profilePath + "/" + pendingFolder;
	if (!QDir(source).exists()) {
		return false;
	}

	bool ok = true;
	const QStringList parts = partsInFolder(source);
	auto replace = [&ok](const QString &from, const QString &to) {
		if (QFile::exists(from) && ((QFile::exists(to) && !QFile::remove(to)) || !QFile::copy(from, to))) {
			log("Could not restore " + to, Logger::Error);
			ok = false;
		}
	};
	for (const auto &file : filesOfParts) {
		if (parts.contains(file.second)) {
			replace(source + "/" + file.first, profilePath + "/" + file.first);
		}
	}
	const bool options = parts.contains("options"), layout = parts.contains("layout"), shortcuts = parts.contains("shortcuts");
	if (options && layout && shortcuts) {
		replace(source + "/settings.ini", profilePath + "/settings.ini");
	} else if ((options || layout || shortcuts) && QFile::exists(source + "/settings.ini")) {
		ok = mergeSettings(source + "/settings.ini", profilePath + "/settings.ini", partOfSetting, parts) && ok;
	}

	QMap<QString, QString> folders;
	if (parts.contains("favorites")) {
		folders.insert("thumbs", savePath("thumbs"));
	}
	if (options) {
		folders.insert("webservices", profilePath + "/webservices");
	}
	for (auto it = folders.constBegin(); it != folders.constEnd(); ++it) {
		if (QDir(source + "/" + it.key()).exists() && !copyRecursively(source + "/" + it.key(), it.value(), true)) {
			log("Could not restore " + it.key(), Logger::Error);
			ok = false;
		}
	}

	const bool sites = parts.contains("sites"), logins = parts.contains("logins");
	if ((sites || logins) && QDir(source + "/sites").exists() && !restoreSites(source + "/sites", profilePath + "/sites", sites, logins)) {
		log("Could not restore every source", Logger::Error);
		ok = false;
	}
	if (parts.contains("themes") && QDir(source + "/themes").exists() && !copyMissing(source + "/themes", savePath("themes", true, false))) {
		log("Could not restore every theme", Logger::Error); // not important enough to call it a failure
	}

	// The backup was made while the program was open, this is not a crash
	{
		QSettings settings(profilePath + "/settings.ini", QSettings::IniFormat);
		settings.setValue("crashed", false);
	}

	// Never try again and again; the files stay there if something went wrong
	if (ok) {
		QDir(source).removeRecursively();
	} else {
		QDir(source + "-failed").removeRecursively();
		QDir().rename(source, source + "-failed");
	}
	return ok;
}
