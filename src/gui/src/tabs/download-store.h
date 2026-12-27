#ifndef DOWNLOAD_STORE_H
#define DOWNLOAD_STORE_H

#include <QAbstractTableModel>
#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QPixmap>
#include <QPointer>
#include <QSharedPointer>
#include <QStringList>
#include "downloader/image-save-result.h"
#include "external/mp4-converter.h"
#include "models/image.h"


class DownloadQueue;
class ImageDownloader;
class Profile;
class QTimer;

// 69: every file which is, was or will be downloaded, with what it was and what it became.
// There is one of it, the Downloads page and the Downloads panel both show it.
class DownloadStore : public QAbstractTableModel
{
	Q_OBJECT

	public:
		enum State { Waiting, Running, Done, Exists, Failed };
		enum Column { NameColumn, StatusColumn, BeforeColumn, AfterColumn, DoneColumn, SiteColumn, FolderColumn, TimeColumn, ColumnCount };
		enum Role { IdRole = Qt::UserRole, TitleRole, InfoRole, StateRole, RatioRole, ThumbRole, BusyRole, BeforeRole, AfterRole, FileRole, StatusRole, SortRole };

		static DownloadStore *of(Profile *profile, DownloadQueue *queue);

		int rowCount(const QModelIndex &parent = QModelIndex()) const override;
		int columnCount(const QModelIndex &parent = QModelIndex()) const override;
		QVariant data(const QModelIndex &index, int role) const override;
		QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

		QSharedPointer<Image> image(int id) const;
		QString path(int id) const;
		State state(int id) const;
		bool canConvert(int id) const;

		int activeCount() const; // downloads
		double totalRatio() const; // of everything since the list was idle the last time, -1 when nothing is to do
		QString summary() const;
		QString problems() const;
		int failedCount() const;
		bool hasFinished() const;

	public slots:
		void retry(int id);
		void retryAll();
		void convert(int id);
		void remove(int id); // only from the list
		void clearFinished();

	signals:
		void activeChanged(int count);
		void summaryChanged();
		void fileSaved(const QString &path);

	private:
		struct Entry
		{
			int id = 0;
			QSharedPointer<Image> image;
			QPointer<ImageDownloader> downloader;
			State state = Waiting;
			int converting = -1; // to MP4, in percent; -1 = no
			QString note;
			bool missesDetails = false; // saved, but without the artist and the exact tags
			QString path, error;
			qint64 current = 0, total = 0, lastBytes = 0;
			double speed = 0;
			QElapsedTimer timer;
			QDateTime time;
			QPixmap thumb;
			Mp4Converter::FileInfo before, after;
			QStringList steps;
			bool inBatch = true;
		};

		DownloadStore(Profile *profile, DownloadQueue *queue);
		void added(ImageDownloader *downloader);
		void finished(int id, const QList<ImageSaveResult> &results);
		void readFile(int id);
		void conversion(const QString &path, int percent, const Mp4Converter::Result &result);
		void changed(int id);
		void updateThumb(Entry &entry);
		void updateSummary();
		void trim();
		int rowOf(int id) const;
		Entry *entryOf(int id);
		const Entry *entryOf(int id) const;
		QString info(const Entry &entry) const;
		QString status(const Entry &entry) const;
		static QString text(const Mp4Converter::FileInfo &info);
		QString afterText(const Entry &entry) const;

		Profile *m_profile;
		DownloadQueue *m_queue;
		QList<Entry> m_entries; // the newest first
		int m_nextId = 1;
		int m_active = 0;
		int m_converting = 0, m_converted = 0, m_notConverted = 0, m_batchDone = 0; // MP4: percent of the current file, files of this session
		QStringList m_conversionErrors;
		QTimer *m_timer;
};

#endif // DOWNLOAD_STORE_H
