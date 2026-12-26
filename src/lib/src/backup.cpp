#include "backup.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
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


bool saveBackup(Profile *profile, const QString &filePath)
{
	QHash<QString, QString> files;

	// Save any pending changes
	profile->sync();

	// Common files
	static const QStringList backupFiles { "settings.ini", "favorites.json", "viewitlater.txt", "ignore.txt", "wordsc.txt", "blacklist.txt", "monitors.json", "restore.igl", "tabs.json", "history.json", "md5s.txt", "md5s.sqlite", "filenamehistory.txt", "69-liked.jsonl", "69-searches.json" };
	for (const QString &file : backupFiles) {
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


static const QStringList restoredFiles { "settings.ini", "favorites.json", "viewitlater.txt", "ignore.txt", "wordsc.txt", "blacklist.txt", "monitors.json", "restore.igl", "tabs.json", "history.json", "md5s.txt", "md5s.sqlite", "filenamehistory.txt", "69-liked.jsonl", "69-searches.json" };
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
	for (const QString &file : restoredFiles) {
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

bool applyPendingRestore(const QString &profilePath)
{
	const QString source = profilePath + "/" + pendingFolder;
	if (!QDir(source).exists()) {
		return false;
	}

	bool ok = true;
	for (const QString &file : restoredFiles) {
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
