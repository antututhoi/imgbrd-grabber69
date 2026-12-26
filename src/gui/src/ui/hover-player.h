#ifndef HOVER_PLAYER_H
#define HOVER_PLAYER_H

#include <QObject>
#include <QPointer>
#include <QSharedPointer>
#include <QTemporaryFile>


class Image;
class NetworkReply;
class QMediaPlayer;
class QMovie;
class QTimer;
class QVideoSink;
class WallTile;

// 69: plays the GIF or the video of the tile under the mouse. Only one at a time.
class HoverPlayer : public QObject
{
	Q_OBJECT

	public:
		static HoverPlayer *instance();
		static bool canPlay(const QSharedPointer<Image> &img);
		void hover(WallTile *tile, const QSharedPointer<Image> &img);
		void leave(WallTile *tile);
		static void forget(WallTile *tile); // it is being deleted

	private:
		explicit HoverPlayer(QObject *parent);
		void start();
		void play();
		void stop();

		QTimer *m_timer;
		QPointer<WallTile> m_tile;
		QSharedPointer<Image> m_image;
		QPointer<NetworkReply> m_reply;
		QString m_file;
		QMovie *m_movie = nullptr;
		QMediaPlayer *m_player = nullptr;
		QVideoSink *m_sink = nullptr;
};

#endif // HOVER_PLAYER_H
