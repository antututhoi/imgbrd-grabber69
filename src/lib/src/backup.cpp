#include "backup.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSettings>
#include <QTemporaryDir>
#include "functions.h"
#include "logger.h"
#include "models/favorite.h"
#include "models/profile.h"
#include "models/md5-database/md5-database-sqlite.h"
#include "utils/zip.h"
#include "reverse-search/reverse-search-engine.h"
#include "reverse-search/reverse-search-loader.h"


// Every file of the profile with something of the user in it
static const QStringList profileFiles { "settings.ini", "favorites.json", "viewitlater.txt", "ignore.txt", "wordsc.txt", "blacklist.txt", "monitors.json", "restore.igl", "tabs.json", "history.json", "md5s.txt", "md5s.sqlite", "filenamehistory.txt", "69-liked.jsonl", "69-downloaded.txt", "69-searches.json" };

// Everything in a folder and its sub-folders, with the path it has in the backup
static void addFolder(QHash<QString, QString> &files, const QString &folder, const QString &name)
{
	QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString path = it.next();
		files.insert(path, name + "/" + QDir(folder).relativeFilePath(path));
	}
}

bool saveBackup(Profile *profile, const QString &filePath)
{
	QHash<QString, QString> files;

	// Save any pending changes
	profile->sync();

	// Common files
	for (const QString &file : profileFiles) {
		files.insert(profile->getPath() + "/" + file, file);
	}

	// Favorite thumbnails
	for (const Favorite &fav : profile->getFavorites()) {
		const QString relPath = "thumbs/" + fav.getName(true) + ".png";
		const QString favPath = savePath(relPath);
		files.insert(favPath, relPath);
	}

	// Web services icons
	ReverseSearchLoader loader(profile->getSettings());
	for (const auto &rse : loader.getAllReverseSearchEngines()) {
		const QString file = "webservices/" + QString::number(rse.id()) + ".ico";
		files.insert(profile->getPath() + "/" + file, file);
	}

	// Sources: the list of sites, their options and logins, and the sources added by hand
	const QString defaultSites = savePath("sites", true, false);
	const QString customSites = profile->getPath() + "/sites";
	addFolder(files, defaultSites, "sites");
	if (QDir(customSites).exists() && QDir(customSites).absolutePath() != QDir(defaultSites).absolutePath()) {
		// The files of the profile are the ones which are used
		QHash<QString, QString> custom;
		addFolder(custom, customSites, "sites");
		const QStringList names = custom.values();
		for (auto it = files.begin(); it != files.end();) {
			it = names.contains(it.value()) ? files.erase(it) : ++it;
		}
		files.insert(custom);
	}

	// Themes
	addFolder(files, savePath("themes", true, false), "themes");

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

bool prepareRestore(Profile *profile, const QString &filePath, QString *error)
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
	bool known = false;
	for (const QString &file : profileFiles) {
		known = known || QFile::exists(temp + "/" + file);
	}
	if (!known) {
		QDir(temp).removeRecursively();
		return fail(QCoreApplication::translate("Backup", "This ZIP file is not a Grabber backup."));
	}

	const QString safety = profile->getPath() + "/" + restoreSafetyFile();
	QFile::remove(safety);
	if (!saveBackup(profile, safety)) {
		QDir(temp).removeRecursively();
		return fail(QCoreApplication::translate("Backup", "The data you have now could not be saved first."));
	}

	// Only complete folders have the final name
	if (!QDir().rename(temp, target)) {
		QDir(temp).removeRecursively();
		return fail(QCoreApplication::translate("Backup", "The folder of the program can't be written."));
	}
	return true;
}

// Source files are part of the program: a backup of an older version must not replace them, only what the user can change
static bool restoreSites(const QString &source, const QString &target)
{
	bool ok = true;
	QDirIterator it(source, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString from = it.next();
		const QString name = QDir(source).relativeFilePath(from);
		const QString to = target + "/" + name;
		const bool personal = name.endsWith(QLatin1String("/settings.ini")) || name.endsWith(QLatin1String("/sites.txt"));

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
	for (const QString &file : profileFiles) {
		const QString from = source + "/" + file;
		const QString to = profilePath + "/" + file;
		if (!QFile::exists(from)) {
			continue;
		}
		if ((QFile::exists(to) && !QFile::remove(to)) || !QFile::copy(from, to)) {
			log("Could not restore " + file, Logger::Error);
			ok = false;
		}
	}
	const QMap<QString, QString> folders { { "thumbs", savePath("thumbs") }, { "webservices", profilePath + "/webservices" } };
	for (auto it = folders.constBegin(); it != folders.constEnd(); ++it) {
		if (QDir(source + "/" + it.key()).exists() && !copyRecursively(source + "/" + it.key(), it.value(), true)) {
			log("Could not restore " + it.key(), Logger::Error);
			ok = false;
		}
	}

	if (QDir(source + "/sites").exists() && !restoreSites(source + "/sites", profilePath + "/sites")) {
		log("Could not restore every source", Logger::Error);
		ok = false;
	}
	if (QDir(source + "/themes").exists() && !copyMissing(source + "/themes", savePath("themes", true, false))) {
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
