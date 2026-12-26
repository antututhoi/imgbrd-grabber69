#ifndef DOWNLOAD_ACTIVITY_H
#define DOWNLOAD_ACTIVITY_H

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QPixmap>
#include <QPointer>
#include <QSharedPointer>
#include <QStringList>
#include <QString>
#include <QWidget>
#include "downloader/image-save-result.h"
#include "models/image.h"


class DownloadQueue;
class ImageDownloader;
class Profile;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QTimer;

// 69: every file which is, was or will be downloaded, as cards with progress and speed
class DownloadActivity : public QWidget
{
	Q_OBJECT

	public:
		enum State { Waiting, Running, Done, Exists, Failed };
		DownloadActivity(Profile *profile, DownloadQueue *queue, QWidget *parent = nullptr);
		int activeCount() const;

	signals:
		void activeChanged(int count);
		void openImage(const QSharedPointer<Image> &img);

	protected:
		bool eventFilter(QObject *object, QEvent *event) override;

	private:
		struct Entry
		{
			QSharedPointer<Image> image;
			QPointer<ImageDownloader> downloader;
			QListWidgetItem *item = nullptr;
			State state = Waiting;
			int converting = -1; // to MP4, in percent; -1 = no
			QString note;
			bool missesDetails = false; // saved, but without the artist and the exact tags
			QString path, error;
			qint64 current = 0, total = 0, lastBytes = 0;
			double speed = 0;
			QElapsedTimer timer;
		};
		friend class ActivityDelegate;

		void added(ImageDownloader *downloader);
		void finished(int id, const QList<ImageSaveResult> &results);
		void conversion(const QString &path, int percent, const QString &newPath, const QString &error);
		void retry(int id);
		void retryAll();
		void clearFinished();
		void updateItem(int id);
		void updateSummary();
		void trim();

		Profile *m_profile;
		DownloadQueue *m_queue;
		QHash<int, Entry> m_entries;
		int m_nextId = 1;
		int m_converting = 0, m_converted = 0, m_notConverted = 0; // MP4: percent of the current file, files of this session
		QStringList m_conversionErrors;
		QListWidget *m_list;
		QLabel *m_summary, *m_empty;
		QPushButton *m_retry, *m_clear;
		QTimer *m_timer;
};

#endif // DOWNLOAD_ACTIVITY_H
