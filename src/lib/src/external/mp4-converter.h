#ifndef MP4_CONVERTER_H
#define MP4_CONVERTER_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QString>
#include <atomic>
#include <functional>


class Profile;
class QSettings;

/**
 * 69: turns everything that moves (GIF, animated WebP, PNG and AVIF, ugoira, WebM and other videos) into MP4 files.
 *
 * The work is done one file after the other in the background, so the program never waits for it.
 * The original file is only deleted when the new one is complete and in its place.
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
			static Options read(const QSettings *settings);
		};
		struct Job
		{
			QString path, md5;
			QList<QPair<QString, int>> frames; // only for ugoira: name and time (ms) of every picture
			std::function<void(const QString &path)> after; // with the new file
		};
		struct Result
		{
			bool ok = false; // there is a new file
			QString path; // the new file, or the original
			QString error, encoder;
		};

		static Mp4Converter *instance();
		static bool isEnabled(const QSettings *settings);
		static bool isMoving(const QString &path); // a video or an animated picture

		// Does it now and waits
		static Result convert(const Job &job, const Options &options, const std::function<void(int percent)> &progress = nullptr, const std::atomic<bool> *stop = nullptr);

		// Does it in the background, when the program can wait for it (not in the command line)
		void setBackground(Profile *profile); // also goes on with what was not finished the last time
		bool isBackground() const;
		void add(const Job &job);
		int count() const;
		bool isWaiting(const QString &path) const;
		void stop();

	signals:
		void added(const QString &path);
		void progress(const QString &path, int percent);
		void finished(const QString &path, const QString &newPath, const QString &error); // no error: newPath is the new file

	private:
		explicit Mp4Converter(QObject *parent = nullptr);
		void next();
		void done(const Job &job, const Result &result);
		void remember() const;

		QPointer<Profile> m_profile;
		QList<Job> m_jobs;
		bool m_running = false;
		std::atomic<bool> m_stop { false };
};

#endif // MP4_CONVERTER_H
