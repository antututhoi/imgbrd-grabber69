#ifndef MP4_CONVERTER_H
#define MP4_CONVERTER_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>


class Profile;
class QSettings;
class QTimer;

/**
 * 69: turns everything that moves (GIF, animated WebP, PNG and AVIF, ugoira, WebM and other videos) into MP4 files.
 *
 * The work is done one file after the other in the background, so the program never waits for it.
 * The original file is only deleted when the new one is complete and in its place.
 * Still pictures are in the same list, see PictureConverter.
 */
class Mp4Converter : public QObject
{
	Q_OBJECT

	public:
		struct Options
		{
			QString codec = "av1"; // av1, h265 or h264
			bool graphicsCard = false; // faster, but bigger files for the same quality
			int quality = 1; // 0 = best, 1 = good, 2 = small
			bool keepOriginal = false;
			bool otherMp4 = false; // also MP4 files with another codec
			int height = 480; // videos are made smaller to this (their short side), never bigger; 0 = no
			bool thumbnail = true; // a picture of the video inside of the file, for file managers
			int thumbnailWidth = 320;
			static Options read(const QSettings *settings);
		};
		struct Job
		{
			QString path, md5;
			QList<QPair<QString, int>> frames; // only for ugoira: name and time (ms) of every picture
			std::function<void(const QString &path)> after; // with the new file
		};
		struct FileInfo
		{
			QString type, codec; // "webm", "vp9"
			int width = 0, height = 0;
			qint64 size = 0;
		};
		struct Result
		{
			bool ok = false; // there is a new file
			QString path; // the new file, or the original
			QString error, encoder;
			FileInfo before, after;
			bool picture = false; // a still picture
			bool converted = false, resized = false, thumbnail = false; // what was done
		};

		static Mp4Converter *instance();
		static QString key(const QString &path); // the same for every way to write a path, without asking the disk
		static bool isEnabled(const QSettings *settings);
		static bool isMoving(const QString &path); // a video or an animated picture
		static bool hasWork(const QString &path, const Options &options); // asks ffprobe for MP4 files, which can take a moment

		// Does it now and waits
		static Result convert(const Job &job, const Options &options, const std::function<void(int percent)> &progress = nullptr, const std::atomic<bool> *stop = nullptr);

		// Puts a finished file next to the original under a free name, and deletes the original then. Returns the new path.
		static QString putNextTo(const QString &made, const QString &original, const QString &extension, bool keepOriginal, QString *error);

		// Does it in the background, when the program can wait for it (not in the command line)
		void setBackground(Profile *profile); // also goes on with what was not finished the last time
		bool isBackground() const;
		void add(const Job &job);
		int count() const;
		static int pictureLanes(); // how many pictures are converted at the same time
		bool isWaiting(const QString &path) const;
		void stop();

	signals:
		void added(const QString &path);
		void progress(const QString &path, int percent);
		void finished(const QString &path, const Mp4Converter::Result &result);

	private:
		explicit Mp4Converter(QObject *parent = nullptr);
		void next();
		void done(const Job &job, const Result &result);
		void remember() const;

		QPointer<Profile> m_profile;
		QList<Job> m_jobs;
		QStringList m_running;
		QSet<QString> m_waiting; // see key()
		QTimer *m_rememberTimer;
		std::atomic<bool> m_stop { false };
};

#endif // MP4_CONVERTER_H
