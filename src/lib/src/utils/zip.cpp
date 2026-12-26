#include "zip.h"
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <vendor/miniz.h>
#include "logger.h"


// The files are read and written by Qt and not by miniz: on Windows it only knows simple characters in the paths
bool createZip(const QString &filePath, const QHash<QString, QString> &files)
{
	// C-style initialization
	mz_zip_archive zip_archive;
	memset(&zip_archive, 0, sizeof(zip_archive));

	// Open archive
	log(QStringLiteral("Write zip to `%1`").arg(filePath), Logger::Info);
	if (!mz_zip_writer_init_heap(&zip_archive, 0, 0)) {
		log(QStringLiteral("mz_zip_writer_init_heap failed"), Logger::Error);
		return false;
	}

	// Add all files to the archive
	for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
		QFile file(it.key());
		if (!file.open(QFile::ReadOnly)) {
			log(QStringLiteral("Could not read `%1` for the ZIP file").arg(it.key()), Logger::Error);
			mz_zip_writer_end(&zip_archive);
			return false;
		}
		const QByteArray data = file.readAll();
		if (!mz_zip_writer_add_mem(&zip_archive, it.value().toUtf8().constData(), data.constData(), static_cast<size_t>(data.size()), MZ_BEST_COMPRESSION)) {
			log(QStringLiteral("mz_zip_writer_add_mem failed for `%1` in '%2'").arg(it.key(), it.value()), Logger::Error);
			mz_zip_writer_end(&zip_archive);
			return false;
		}
	}

	// Finalize and close the archive
	void *buffer = nullptr;
	size_t size = 0;
	bool ok = mz_zip_writer_finalize_heap_archive(&zip_archive, &buffer, &size);
	if (ok) {
		// Never leaves half a file
		QSaveFile target(filePath);
		ok = target.open(QFile::WriteOnly) && target.write(static_cast<const char*>(buffer), static_cast<qint64>(size)) == static_cast<qint64>(size) && target.commit();
	}
	if (!ok) {
		log(QStringLiteral("Could not write the ZIP file `%1`").arg(filePath), Logger::Error);
	}
	mz_free(buffer);
	mz_zip_writer_end(&zip_archive);

	return ok;
}

bool unzipFile(const QString &filePath, const QString &destinationDir)
{
	QDir dir(destinationDir);
	if (!dir.exists() && !QDir().mkpath(destinationDir)) {
		log(QStringLiteral("Could not create ZIP extraction directory"), Logger::Error);
		return false;
	}

	// Open archive
	log(QStringLiteral("Extracting zip `%1` to `%2`").arg(filePath, destinationDir), Logger::Info);
	QFile file(filePath);
	if (!file.open(QFile::ReadOnly)) {
		log(QStringLiteral("Could not open the ZIP file"), Logger::Error);
		return false;
	}
	const QByteArray data = file.readAll();
	mz_zip_archive zip_archive;
	memset(&zip_archive, 0, sizeof(zip_archive));
	if (!mz_zip_reader_init_mem(&zip_archive, data.constData(), static_cast<size_t>(data.size()), 0)) {
		log(QStringLiteral("mz_zip_reader_init_mem failed"), Logger::Error);
		return false;
	}

	// Extract each file in the archive
	bool ok = true;
	for (mz_uint i = 0; ok && i < mz_zip_reader_get_num_files(&zip_archive); i++) {
		// Read file information
		mz_zip_archive_file_stat file_stat;
		if (!mz_zip_reader_file_stat(&zip_archive, i, &file_stat)) {
			log(QStringLiteral("mz_zip_reader_file_stat failed"), Logger::Error);
			ok = false;
			break;
		}

		// Stay inside the destination
		const QString name = QDir::cleanPath(QString::fromUtf8(file_stat.m_filename).replace('\\', '/'));
		if (name.isEmpty() || name == QLatin1String("..") || name.startsWith("../") || QDir::isAbsolutePath(name) || name.contains(':')) {
			log(QStringLiteral("Skipped a file outside of the ZIP folder: `%1`").arg(name), Logger::Warning);
			continue;
		}

		// Extract the file
		if (mz_zip_reader_is_file_a_directory(&zip_archive, i)) {
			ok = dir.mkpath(name);
			continue;
		}
		const int slash = name.lastIndexOf('/');
		if (slash > 0) {
			dir.mkpath(name.left(slash));
		}
		size_t size = 0;
		void *content = mz_zip_reader_extract_to_heap(&zip_archive, i, &size, 0);
		QFile target(dir.filePath(name));
		ok = (content != nullptr || file_stat.m_uncomp_size == 0) && target.open(QFile::WriteOnly)
			&& target.write(static_cast<const char*>(content), static_cast<qint64>(size)) == static_cast<qint64>(size);
		mz_free(content);
		if (!ok) {
			log(QStringLiteral("Could not extract `%1`").arg(name), Logger::Error);
		}
	}

	// Close the archive
	mz_zip_reader_end(&zip_archive);
	return ok;
}
