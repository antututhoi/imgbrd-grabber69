#ifndef BACKUP_H
#define BACKUP_H

#include <QString>


class Profile;

/**
 * Generates a backup archive for the given profile.
 *
 * @param profile The profile to generate a backup for.
 * @param filePath The path of the destination ZIP file.
 * @return Whether the backup could be generated correctly.
 */
bool saveBackup(Profile *profile, const QString &filePath);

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
 * @return Whether the backup is ready to be restored.
 */
bool prepareRestore(Profile *profile, const QString &filePath, QString *error = nullptr);

/**
 * Uses the backup put aside by prepareRestore(). Must be called before the profile is created.
 *
 * @param profilePath The folder of the profile.
 * @return Whether there was a backup, and all its files were restored.
 */
bool applyPendingRestore(const QString &profilePath);

QString restoreSafetyFile();

#endif // BACKUP_H
