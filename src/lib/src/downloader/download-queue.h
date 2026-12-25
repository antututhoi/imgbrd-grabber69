#ifndef DOWNLOAD_QUEUE_H
#define DOWNLOAD_QUEUE_H

#include <QObject>


class ConcurrentMultiQueue;
class ImageDownloader;

class DownloadQueue : public QObject
{
	Q_OBJECT

	public:
		enum Queue
		{
			Manual = 0,
			Batch = 1,
			Background = 2,
		};

		explicit DownloadQueue(int maxConcurrency, QObject *parent = nullptr);
		void add(Queue queue, ImageDownloader *downloader);

	signals:
		void added(ImageDownloader *downloader); // 69: for the list of downloads
		void started(ImageDownloader *downloader);
		void finished();

	protected slots:
		void dequeued(const QVariant &item);

	private:
		ConcurrentMultiQueue *m_queue;
};

#endif // DOWNLOAD_QUEUE_H
