#include "ui/hover-player.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMediaPlayer>
#include <QMovie>
#include <QTimer>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoSink>
#include "functions.h"
#include "models/image.h"
#include "models/profile.h"
#include "models/site.h"
#include "network/network-reply.h"
#include "ui/wall-tile.h"

static const qint64 MAX_SIZE = 40 * 1024 * 1024;


static QPointer<HoverPlayer> s_player;

HoverPlayer *HoverPlayer::instance()
{
	if (s_player == nullptr) {
		s_player = new HoverPlayer(qApp);
	}
	return s_player;
}

// A QPointer to a widget still points to it while Qt takes the widget apart. At that moment the next picture can be
// under the mouse already, and stop() would write into the pixmap of the old one after it is gone.
void HoverPlayer::forget(WallTile *tile)
{
	if (s_player != nullptr) {
		s_player->leave(tile);
	}
}

HoverPlayer::HoverPlayer(QObject *parent)
	: QObject(parent)
{
	// Moving over the wall must not download anything
	m_timer = new QTimer(this);
	m_timer->setSingleShot(true);
	m_timer->setInterval(450);
	connect(m_timer, &QTimer::timeout, this, &HoverPlayer::start);
}

bool HoverPlayer::canPlay(const QSharedPointer<Image> &img)
{
	return !img->isGallery() && (img->isVideo() || img->isAnimated() == QLatin1String("gif")) && img->fileSize() <= MAX_SIZE;
}

void HoverPlayer::hover(WallTile *tile, const QSharedPointer<Image> &img)
{
	stop();
	if (canPlay(img)) {
		m_tile = tile;
		m_image = img;
		m_timer->start();
	}
}

void HoverPlayer::leave(WallTile *tile)
{
	if (tile == m_tile) {
		stop();
	}
}

void HoverPlayer::start()
{
	if (m_tile == nullptr || m_image.isNull()) {
		return;
	}

	// Already on the disk?
	const QString saved = m_image->savePath();
	if (!saved.isEmpty() && QFile::exists(saved)) {
		m_file = saved;
		play();
		return;
	}
	m_file = QDir(m_image->getProfile()->tempPath()).absoluteFilePath("hover-" + QString::number(m_image->id()) + "-" + m_image->md5().left(8) + "." + getExtension(m_image->fileUrl()));
	if (QFile::exists(m_file)) {
		play();
		return;
	}

	Site *site = m_image->parentSite();
	NetworkReply *reply = site->get(site->fixUrl(m_image->fileUrl().toString()), Site::QueryType::Img, m_image->parentUrl(), "image", m_image.data());
	m_reply = reply;
	connect(reply, &NetworkReply::downloadProgress, this, [this, reply](qint64 current, qint64 total) {
		if (reply != m_reply || m_tile == nullptr) {
			return;
		}
		if (total > MAX_SIZE || current > MAX_SIZE) {
			stop();
			return;
		}
		m_tile->setProgress(current, total);
	});
	connect(reply, &NetworkReply::finished, this, [this, reply]() {
		reply->deleteLater();
		if (reply != m_reply) {
			return;
		}
		m_reply = nullptr;
		if (m_tile == nullptr || reply->error() != NetworkReply::NetworkError::NoError) {
			return;
		}
		m_tile->setProgress(0, 0);
		QFile file(m_file);
		if (file.open(QFile::WriteOnly)) {
			file.write(reply->readAll());
			file.close();
			play();
		}
	});
}

void HoverPlayer::play()
{
	if (m_tile == nullptr || m_image.isNull()) {
		return;
	}

	if (!m_image->isVideo()) {
		m_movie = new QMovie(m_file, QByteArray(), this);
		connect(m_movie, &QMovie::frameChanged, this, [this]() {
			if (m_tile != nullptr && m_movie != nullptr) {
				m_tile->setFrame(m_movie->currentPixmap());
			}
		});
		m_movie->start();
		return;
	}

	if (m_player == nullptr) {
		m_player = new QMediaPlayer(this); // no audio output: always silent
		m_sink = new QVideoSink(this);
		m_player->setVideoSink(m_sink);
		m_player->setLoops(QMediaPlayer::Infinite);
		connect(m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
			if (m_tile != nullptr && frame.isValid()) {
				QImage image = frame.toImage();
				if (image.width() > 900) {
					image = image.scaledToWidth(900, Qt::FastTransformation);
				}
				m_tile->setFrame(QPixmap::fromImage(image));
			}
		});
	}
	m_player->setSource(QUrl::fromLocalFile(m_file));
	m_player->play();
}

void HoverPlayer::stop()
{
	m_timer->stop();
	if (m_reply != nullptr) {
		NetworkReply *reply = m_reply;
		m_reply = nullptr;
		if (reply->isRunning()) {
			reply->abort();
		}
		reply->deleteLater();
	}
	if (m_movie != nullptr) {
		m_movie->stop();
		m_movie->deleteLater();
		m_movie = nullptr;
	}
	if (m_player != nullptr) {
		m_player->stop();
		m_player->setSource(QUrl());
	}
	if (m_tile != nullptr) {
		m_tile->setProgress(0, 0);
		m_tile->setFrame(QPixmap());
	}
	m_tile = nullptr;
	m_image.clear();
}
