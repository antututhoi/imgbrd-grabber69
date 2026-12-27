#ifndef BACKUP_H
#define BACKUP_H

#include <QString>
#include <QStringList>


class Profile;

/**
 * 69: what can be chosen for a backup or a restore: "options", "layout", "shortcuts", "tabs", "sites", "logins", "favorites",
 * "liked", "blacklist", "monitors", "downloads", "history" and "themes".
 */
QStringList backupParts();

/**
 * What a backup file has inside. Empty if it is not a backup.
 */
QStringList backupPartsOf(const QString &filePath);

/**
 * Generates a backup archive for the given profile.
 *
 * @param profile The profile to generate a backup for.
 * @param filePath The path of the destination ZIP file.
 * @param parts What to put in it, see backupParts(). Everything if empty.
 * @return Whether the backup could be generated correctly.
 */
bool saveBackup(Profile *profile, const QString &filePath, const QStringList &parts = QStringList());

/**
 * Restore settings and data from the given backup archive.
 *
 * @param profile The profile in which the backup should be loaded.
 * @param filePath The path of the backup ZIP file.
 * @return Whether the backup could be restored correctly.
 */
bool loadBackup(Profile *profile, const QString &filePath);

/**
 * Checks a backup and puts it aside: its files are used the next time the program starts, when nothing can overwrite them.
 * The current data is first saved in "restoreSafetyFile()".
 *
 * @param profile The profile in which the backup should be loaded.
 * @param filePath The path of the backup ZIP file.
 * @param error Filled in with the reason if it is not possible.
 * @param parts What to take from it, see backupParts(). Everything if empty.
 * @return Whether the backup is ready to be restored.
 */
bool prepareRestore(Profile *profile, const QString &filePath, QString *error = nullptr, const QStringList &parts = QStringList());

/**
 * Uses the backup put aside by prepareRestore(). Must be called before the profile is created.
 *
 * @param profilePath The folder of the profile.
 * @return Whether there was a backup, and all its files were restored.
 */
bool applyPendingRestore(const QString &profilePath);

QString restoreSafetyFile();

#endif // BACKUP_H
