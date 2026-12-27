#include "external/mp4-converter.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <utility>
#include "external/ffmpeg.h"
#include "external/picture-converter.h"
#include "functions.h"
#include "logger.h"
#include "models/profile.h"
#include "utils/zip.h"
#ifdef Q_OS_WIN
	#include <windows.h>
#endif


Mp4Converter::Options Mp4Converter::Options::read(const QSettings *settings)
{
	Options options;
	options.codec = settings->value("Save/Mp4/codec", "av1").toString();
	options.graphicsCard = settings->value("Save/Mp4/graphicsCard", false).toBool();
	options.quality = qBound(0, settings->value("Save/Mp4/quality", 1).toInt(), 2);
	options.keepOriginal = settings->value("Save/Mp4/keepOriginal", false).toBool();
	options.otherMp4 = settings->value("Save/Mp4/otherMp4", false).toBool();
	options.height = qMax(0, settings->value("Save/Mp4/height", 480).toInt());
	options.thumbnail = settings->value("Save/Mp4/thumbnail", true).toBool();
	options.thumbnailWidth = qBound(64, settings->value("Save/Mp4/thumbnailWidth", 320).toInt(), 1920);
	return options;
}

bool Mp4Converter::isEnabled(const QSettings *settings)
{ return settings->value("Save/Mp4/enabled", false).toBool(); }

Mp4Converter *Mp4Converter::instance()
{
	static auto *converter = new Mp4Converter(qApp);
	return converter;
}

Mp4Converter::Mp4Converter(QObject *parent)
	: QObject(parent)
{
	// Not for every single file of a big folder
	m_rememberTimer = new QTimer(this);
	m_rememberTimer->setSingleShot(true);
	m_rememberTimer->setInterval(700);
	connect(m_rememberTimer, &QTimer::timeout, this, &Mp4Converter::remember);
}

QString Mp4Converter::key(const QString &path)
{
	const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
	#ifdef Q_OS_WIN
		return clean.toLower();
	#else
		return clean;
	#endif
}


static bool isVideoFile(const QString &path)
{
	static const QStringList videos { "webm", "mkv", "avi", "mov", "m4v", "mp4", "flv", "wmv", "mpg", "mpeg", "ts", "3gp", "ogv" };
	return videos.contains(QFileInfo(path).suffix().toLower());
}

// The kind of animated picture ("gif", "webp", "apng", "avif"), whatever its name says
static QString animatedKind(const QString &path)
{
	QFile file(path);
	if (!file.open(QFile::ReadOnly)) {
		return {};
	}
	const QByteArray start = file.read(32);
	if (start.startsWith("GIF8")) {
		// Two pictures or more
		file.seek(0);
		const QByteArray all = file.readAll();
		const QByteArray sign = QByteArray::fromHex("0021f904");
		const qsizetype first = all.indexOf(sign);
		return first >= 0 && all.indexOf(sign, first + 4) >= 0 ? QStringLiteral("gif") : QString();
	}
	if (start.startsWith("RIFF") && start.mid(8, 8) == "WEBPVP8X") {
		return (start.at(20) & 0x02) != 0 ? QStringLiteral("webp") : QString();
	}
	if (start.startsWith("\x89PNG")) {
		file.seek(0);
		const QByteArray head = file.read(2 * 1024 * 1024);
		const qsizetype control = head.indexOf("acTL");
		const qsizetype data = head.indexOf("IDAT");
		return control >= 0 && (data < 0 || control < data) ? QStringLiteral("apng") : QString();
	}
	if (start.mid(4, 8) == "ftypavis") {
		return QStringLiteral("avif");
	}
	return {};
}

// Without opening it: these files are pictures, or GIF and others which are quickly done
static bool isStillName(const QString &path)
{
	static const QStringList names { "jpg", "jpeg", "jfif", "png", "bmp", "tif", "tiff", "tga" };
	return names.contains(QFileInfo(path).suffix().toLower());
}

bool Mp4Converter::isMoving(const QString &path)
{ return isVideoFile(path) || !animatedKind(path).isEmpty(); }


struct Output
{
	bool ok = false, started = false;
	QString text, error;
};

// ffmpeg itself, or ffprobe. The time which is done comes in "out_time_us" lines
static Output run(const QString &program, const QStringList &params, const std::function<void(qint64 us)> &progress = nullptr, const std::atomic<bool> *stop = nullptr)
{
	Output output;
	QProcess process;
	#ifdef Q_OS_WIN
		// The computer stays usable
		process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) { args->flags |= BELOW_NORMAL_PRIORITY_CLASS; });
	#endif
	log(QStringLiteral("[MP4] %1 %2").arg(program, params.join(' ')), Logger::Debug);
	process.start(FFmpeg::program(program), params, QIODevice::ReadOnly);
	if (!process.waitForStarted(15000)) {
		output.error = QStringLiteral("%1 was not found").arg(program);
		return output;
	}
	output.started = true;

	QByteArray text;
	QElapsedTimer silence;
	silence.start();
	while (process.state() != QProcess::NotRunning) {
		process.waitForReadyRead(300);
		const QByteArray more = process.readAllStandardOutput();
		if (!more.isEmpty()) {
			silence.restart();
			text += more;
			if (progress != nullptr) {
				const qsizetype last = text.lastIndexOf("out_time_us=");
				const qsizetype end = text.indexOf('\n', last);
				if (last >= 0 && end > last) {
					progress(text.mid(last + 12, end - last - 12).trimmed().toLongLong());
					text = text.mid(end);
				}
			}
		}
		const bool stopped = stop != nullptr && stop->load();
		if (stopped || silence.elapsed() > 10 * 60 * 1000) {
			process.kill();
			process.waitForFinished(5000);
			output.error = stopped ? QStringLiteral("Stopped") : QStringLiteral("FFmpeg did not answer anymore");
			return output;
		}
	}
	text += process.readAllStandardOutput();
	output.text = QString::fromUtf8(text).trimmed();
	output.error = QString::fromUtf8(process.readAllStandardError()).trimmed();
	output.ok = process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
	return output;
}

// What FFmpeg says about parts it could not read; the encoders also write there
static QString damage(const QString &messages)
{
	for (const QString &line : messages.split('\n', Qt::SkipEmptyParts)) {
		if (!line.contains("Svt[") && !line.contains("x265 [") && !line.contains("[libx264")) {
			return line.trimmed();
		}
	}
	return QString();
}

static qint64 durationOf(const QString &path)
{ return static_cast<qint64>(run("ffprobe", { "-v", "error", "-show_entries", "format=duration", "-of", "default=nw=1:nk=1", path }).text.toDouble() * 1000000); }

// Network drives don't always tell that something went wrong
static bool sameContent(const QString &first, const QString &second)
{
	QFile a(first), b(second);
	if (!a.open(QFile::ReadOnly) || !b.open(QFile::ReadOnly) || a.size() != b.size()) {
		return false;
	}
	while (!a.atEnd()) {
		const QByteArray part = a.read(1024 * 1024);
		if (part.isEmpty() || part != b.read(part.size())) {
			return false;
		}
	}
	return true;
}

struct Probe
{
	QString codec, audio;
	int width = 0, height = 0;
	qint64 duration = 0; // microseconds
	bool thumbnail = false;
};
static Probe probeFile(const QString &path)
{
	Probe probe;
	const Output output = run("ffprobe", { "-v", "error", "-show_entries", "stream=codec_type,codec_name,width,height:stream_disposition=attached_pic:stream_side_data=rotation:format=duration", "-of", "json", path });
	const QJsonObject json = QJsonDocument::fromJson(output.text.toUtf8()).object();
	for (const auto &value : json["streams"].toArray()) {
		const QJsonObject stream = value.toObject();
		const QString type = stream["codec_type"].toString();
		if (type == QLatin1String("audio") && probe.audio.isEmpty()) {
			probe.audio = stream["codec_name"].toString();
		} else if (type == QLatin1String("video") && stream["disposition"].toObject()["attached_pic"].toInt() == 1) {
			probe.thumbnail = true;
		} else if (type == QLatin1String("video") && probe.codec.isEmpty()) {
			probe.codec = stream["codec_name"].toString();
			probe.width = stream["width"].toInt();
			probe.height = stream["height"].toInt();
			for (const auto &side : stream["side_data_list"].toArray()) {
				if (qAbs(side.toObject()["rotation"].toInt()) % 180 == 90) {
					std::swap(probe.width, probe.height); // filmed with a phone
				}
			}
		}
	}
	probe.duration = static_cast<qint64>(json["format"].toObject()["duration"].toString().toDouble() * 1000000);
	return probe;
}

static bool isTooBig(const Probe &probe, const Mp4Converter::Options &options)
{ return options.height > 0 && qMin(probe.width, probe.height) > options.height; }

static const QHash<QString, QString> &codecNames()
{
	static const QHash<QString, QString> names { { "av1", "av1" }, { "h265", "hevc" }, { "h264", "h264" } };
	return names;
}

// A picture of the video inside of its own file: at 25 % of the length, else after 5 seconds, else the first one.
// The video itself is only copied. Returns the new file, or nothing.
static QString withThumbnail(const QString &video, const QString &folder, qint64 duration, int width, const std::atomic<bool> *stop)
{
	const QString picture = folder + "/thumbnail.jpg", target = folder + "/with-thumbnail.mp4";
	const double seconds = duration / 1000000.0;
	QStringList places;
	if (seconds > 0) {
		places.append(QString::number(seconds * 0.25, 'f', 3));
	}
	if (seconds > 5 || seconds <= 0) {
		places.append("5");
	}
	places.append("0");
	for (const QString &place : qAsConst(places)) {
		QFile::remove(picture);
		const Output output = run("ffmpeg", { "-y", "-hide_banner", "-loglevel", "error", "-ss", place, "-i", video, "-map", "0:V:0", "-frames:v", "1", "-vf", QStringLiteral("scale='min(%1,iw)':-2,format=yuvj420p").arg(width), "-q:v", "3", picture }, nullptr, stop);
		if (output.ok && QFileInfo(picture).size() > 100) {
			break;
		}
	}
	if (QFileInfo(picture).size() <= 100) {
		return QString();
	}
	QFile::remove(target);
	const Output output = run("ffmpeg", { "-y", "-hide_banner", "-loglevel", "error", "-i", video, "-i", picture, "-map", "0:V:0", "-map", "0:a?", "-map", "0:s?", "-map", "1:v:0", "-c", "copy", "-disposition:v:1", "attached_pic", "-map_metadata", "0", "-movflags", "+faststart", target }, nullptr, stop);
	if (!output.ok || !probeFile(target).thumbnail) {
		log(QStringLiteral("[MP4] No thumbnail for `%1`: %2").arg(video, output.error), Logger::Warning);
		return QString();
	}
	return target;
}

// A name which no other file has
static QString freeName(const QString &base, const QString &extension = QStringLiteral("mp4"))
{
	QString path = base + "." + extension;
	for (int i = 2; QFile::exists(path); ++i) {
		path = QStringLiteral("%1 (%2).").arg(base).arg(i) + extension;
	}
	return path;
}

// Encoders from the best to the last possibility. Having one in FFmpeg does not mean that the graphics card can do it.
static QStringList encodersFor(const QString &codec, bool graphicsCard)
{
	static QMutex mutex;
	static QHash<QString, QString> lists; // every FFmpeg has its own list, and its place can be changed
	QMutexLocker locker(&mutex);
	const QString program = FFmpeg::program("ffmpeg");
	if (lists.value(program).isEmpty()) {
		lists[program] = run("ffmpeg", { "-hide_banner", "-encoders" }).text;
	}
	const QString known = lists.value(program);
	locker.unlock();
	QStringList wanted;
	if (codec == QLatin1String("h264")) {
		wanted = graphicsCard ? QStringList { "h264_nvenc", "h264_amf", "h264_qsv" } : QStringList();
		wanted << "libx264";
	} else if (codec == QLatin1String("h265")) {
		wanted = graphicsCard ? QStringList { "hevc_nvenc", "hevc_amf", "hevc_qsv" } : QStringList();
		wanted << "libx265";
	} else {
		wanted = graphicsCard ? QStringList { "av1_nvenc", "av1_amf", "av1_qsv" } : QStringList();
		wanted << "libsvtav1" << "libaom-av1" << "librav1e";
	}
	if (!wanted.contains("libx264")) {
		wanted << "libx264"; // better than nothing, for example for very small pictures
	}
	QStringList found;
	for (const QString &encoder : qAsConst(wanted)) {
		if (known.contains(" " + encoder + " ")) {
			found.append(encoder);
		}
	}
	return found;
}

static QStringList encoderParams(const QString &encoder, int quality)
{
	auto number = [quality](int best, int good, int little) { return QString::number(quality == 0 ? best : (quality == 1 ? good : little)); };
	QStringList params { "-c:v", encoder };
	if (encoder == QLatin1String("libsvtav1")) {
		params << "-preset" << "6" << "-crf" << number(22, 29, 38);
	} else if (encoder == QLatin1String("libaom-av1")) {
		params << "-crf" << number(20, 28, 38) << "-b:v" << "0" << "-cpu-used" << "6" << "-row-mt" << "1";
	} else if (encoder == QLatin1String("librav1e")) {
		params << "-qp" << number(70, 95, 130) << "-speed" << "7";
	} else if (encoder == QLatin1String("libx265")) {
		params << "-preset" << "medium" << "-crf" << number(18, 23, 28) << "-x265-params" << "log-level=error";
	} else if (encoder == QLatin1String("libx264")) {
		params << "-preset" << "slow" << "-crf" << number(16, 20, 25);
	} else if (encoder.endsWith(QLatin1String("_nvenc"))) {
		params << "-preset" << "p6" << "-rc" << "vbr" << "-cq" << (encoder.startsWith("av1") ? number(24, 31, 39) : number(19, 24, 29)) << "-b:v" << "0";
	} else if (encoder.endsWith(QLatin1String("_amf"))) {
		const QString qp = encoder.startsWith("av1") ? number(70, 100, 140) : number(18, 23, 28);
		params << "-quality" << "quality" << "-rc" << "cqp" << "-qp_i" << qp << "-qp_p" << qp;
	} else if (encoder.endsWith(QLatin1String("_qsv"))) {
		params << "-preset" << "slow" << "-global_quality" << number(20, 25, 31);
	}
	if (encoder.contains("hevc") || encoder.contains("265")) {
		params << "-tag:v" << "hvc1"; // Apple programs want it
	}
	return params;
}

// Pictures one after the other, each with its own time
static bool writeList(const QString &path, const QList<QPair<QString, int>> &frames)
{
	QFile file(path);
	if (frames.isEmpty() || !file.open(QFile::WriteOnly)) {
		return false;
	}
	QString list = "ffconcat version 1.0\n";
	for (const auto &frame : frames) {
		list += "file '" + frame.first + "'\nduration " + QString::number(qMax(10, frame.second) / 1000.0, 'f', 3) + '\n';
	}
	list += "file '" + frames.last().first + "'\n"; // else the last one has no time
	return file.write(list.toUtf8()) > 0;
}

bool Mp4Converter::hasWork(const QString &path, const Options &options)
{
	if (!isMoving(path)) {
		return false;
	}
	if (QFileInfo(path).suffix().toLower() != QLatin1String("mp4") || !animatedKind(path).isEmpty()) {
		return true;
	}
	const Probe probe = probeFile(path);
	return !probe.codec.isEmpty() && (isTooBig(probe, options) || (options.thumbnail && !probe.thumbnail) || (options.otherMp4 && probe.codec != codecNames().value(options.codec)));
}

Mp4Converter::Result Mp4Converter::convert(const Job &job, const Options &options, const std::function<void(int)> &progress, const std::atomic<bool> *stop)
{
	Result result;
	result.path = job.path;
	const QFileInfo info(job.path);
	if (!info.exists()) {
		result.error = QStringLiteral("The file is not there anymore");
		return result;
	}
	const bool ugoira = info.suffix().toLower() == QLatin1String("zip");
	const QString kind = ugoira ? QString() : animatedKind(job.path);
	const bool video = !ugoira && kind.isEmpty();
	const bool mp4 = video && info.suffix().toLower() == QLatin1String("mp4");
	if (video && !isVideoFile(job.path)) {
		return result; // a normal picture
	}

	// What is inside
	Probe source;
	if (!ugoira && kind != QLatin1String("webp")) {
		source = probeFile(job.path);
	}
	const QString codec = video ? source.codec : QString(), audio = video ? source.audio : QString();
	qint64 duration = video ? source.duration : 0;
	const bool sameCodec = !codec.isEmpty() && codec == codecNames().value(options.codec);
	// The picture itself of a MP4 file can stay as it is, when only the thumbnail is missing
	bool onlyThumbnail = mp4 && !codec.isEmpty() && !isTooBig(source, options) && (sameCodec || !options.otherMp4);
	const bool wantsThumbnail = options.thumbnail && !source.thumbnail;
	if (onlyThumbnail && !wantsThumbnail) {
		return result; // nothing to do
	}

	// Everything is made in the folder for temporary files: network drives don't like the way FFmpeg finishes a MP4 file
	QTemporaryDir temp;
	if (!temp.isValid()) {
		result.error = QStringLiteral("No temporary folder");
		return result;
	}

	QString damaged; // the new file would not have everything
	QStringList input;
	if (ugoira) {
		if (job.frames.isEmpty() || !unzipFile(job.path, temp.path())) {
			result.error = QStringLiteral("The site did not say how fast this ugoira moves");
			return result;
		}
		QStringList files = QDir(temp.path()).entryList(QDir::Files, QDir::Name);
		files.removeIf([](const QString &name) { return name.endsWith(QLatin1String(".json")); });
		QList<QPair<QString, int>> frames = job.frames;
		for (int i = 0; i < frames.count(); ++i) {
			if (frames[i].first.isEmpty() || !files.contains(frames[i].first)) {
				frames[i].first = files.value(i);
			}
			duration += frames[i].second * 1000;
		}
		if (files.count() < frames.count() || !writeList(temp.filePath("list.txt"), frames)) {
			result.error = QStringLiteral("This ugoira is not complete");
			return result;
		}
		const QSize size = QImageReader(temp.filePath(frames.first().first)).size();
		source.width = size.width();
		source.height = size.height();
		input = QStringList { "-f", "concat", "-safe", "0", "-i", temp.filePath("list.txt") };
	} else if (kind == QLatin1String("webp")) {
		// FFmpeg can't read animated WebP files, Qt can
		QImageReader reader(job.path);
		reader.setDecideFormatFromContent(true);
		QList<QPair<QString, int>> frames;
		for (QImage image = reader.read(); !image.isNull(); image = reader.read()) {
			const QString name = QStringLiteral("f%1.png").arg(frames.count(), 6, 10, QChar('0'));
			if ((stop != nullptr && stop->load()) || !image.save(temp.filePath(name), "PNG", 90)) {
				result.error = QStringLiteral("Stopped");
				return result;
			}
			source.width = image.width();
			source.height = image.height();
			frames.append({ name, reader.nextImageDelay() > 0 ? reader.nextImageDelay() : 100 });
			duration += frames.last().second * 1000;
		}
		if (frames.count() < reader.imageCount()) {
			damaged = QStringLiteral("only %1 of %2 pictures could be read").arg(frames.count()).arg(reader.imageCount());
		}
		if (frames.count() < 2 || !writeList(temp.filePath("list.txt"), frames)) {
			result.error = QStringLiteral("This WebP file could not be read");
			return result;
		}
		input = QStringList { "-f", "concat", "-safe", "0", "-i", temp.filePath("list.txt") };
	} else if (kind == QLatin1String("apng")) {
		input = QStringList { "-f", "apng", "-i", job.path };
	} else {
		input = QStringList { "-i", job.path };
	}

	if (duration == 0) {
		duration = source.duration; // GIF
	}
	result.before.type = ugoira ? QStringLiteral("ugoira") : (kind.isEmpty() ? info.suffix().toLower() : kind);
	result.before.codec = codec;
	result.before.width = source.width;
	result.before.height = source.height;
	result.before.size = info.size();
	const bool resize = isTooBig(source, options);

	QString made = temp.filePath("out.mp4");
	QStringList common { "-y", "-hide_banner", "-loglevel", "error", "-nostats", "-progress", "pipe:1" };
	QStringList sound { "-an" };
	if (!audio.isEmpty()) {
		static const QStringList fine { "aac", "mp3", "ac3" };
		sound = fine.contains(audio) ? QStringList { "-c:a", "copy" } : QStringList { "-c:a", "aac", "-b:a", "192k" };
	}
	// Even sizes are needed, and see-through parts become black
	const QString even = "crop=trunc(iw/2)*2:trunc(ih/2)*2";
	const QString size = resize ? QStringLiteral("scale=w='if(gt(iw,ih),-2,%1)':h='if(gt(iw,ih),%1,-2)':flags=lanczos,").arg(options.height / 2 * 2) : QString();
	const QString filter = (video ? QString() : QStringLiteral("format=gbrap,premultiply=inplace=1,")) + size + even + ",format=yuv420p";

	QStringList attempts = sameCodec && !resize ? QStringList { "copy" } : QStringList();
	const QStringList encoders = encodersFor(options.codec, options.graphicsCard);
	attempts += encoders;
	if (encoders.isEmpty()) {
		result.error = QStringLiteral("FFmpeg was not found: choose where it is in Options > Save > Format conversion");
		return result;
	}
	int last = -1;
	auto follow = [&progress, &last, duration](qint64 us) {
		const int percent = duration > 0 ? static_cast<int>(qBound(qint64(0), us * 100 / duration, qint64(100))) : 0;
		if (progress != nullptr && percent != last) {
			last = percent;
			progress(percent);
		}
	};
	QString problem; // why the new file is not good enough
	for (const QString &encoder : onlyThumbnail ? QStringList() : attempts) {
		QStringList params = common + input;
		params << "-map" << "0:V:0" << "-map" << "0:a:0?";
		if (encoder == QLatin1String("copy")) {
			params << "-c:v" << "copy";
		} else {
			params << "-vf" << filter << encoderParams(encoder, options.quality) << "-fps_mode" << "vfr";
		}
		params << sound << "-map_metadata" << "0" << "-movflags" << "+faststart" << made;
		QFile::remove(made);
		const Output output = run("ffmpeg", params, follow, stop);
		if (output.ok && QFileInfo(made).size() > 200) {
			result.encoder = encoder;
			if (damaged.isEmpty()) {
				damaged = damage(output.error);
			}
			break;
		}
		result.error = output.error.section('\n', -1);
		log(QStringLiteral("[MP4] %1 did not work for `%2`: %3").arg(encoder, job.path, output.error), Logger::Warning);
		if (stop != nullptr && stop->load()) {
			return result;
		}
	}
	if (!onlyThumbnail) {
		const qint64 newSize = QFileInfo(made).size();
		if (result.encoder.isEmpty()) {
			problem = result.error.isEmpty() ? QStringLiteral("FFmpeg could not convert this file") : result.error;
		} else if (!damaged.isEmpty()) {
			problem = QStringLiteral("The MP4 file would not be complete (%1)").arg(damaged);
		} else if (duration > 0 && durationOf(made) < duration - qMax<qint64>(1000000, duration / 20)) {
			problem = QStringLiteral("The MP4 file would not be complete (%1 s became %2 s)").arg(duration / 1000000.0, 0, 'f', 1).arg(durationOf(made) / 1000000.0, 0, 'f', 1);
		} else if (newSize >= info.size()) {
			problem = QStringLiteral("The MP4 file would not be smaller (%1 instead of %2)").arg(formatFilesize(newSize), formatFilesize(info.size()));
		}
		result.error = problem;
		if (!problem.isEmpty()) {
			// A MP4 file which stays as it is can still get its thumbnail
			if (!mp4 || !wantsThumbnail || !damaged.isEmpty()) {
				return result;
			}
			onlyThumbnail = true;
		}
	}
	if (stop != nullptr && stop->load()) {
		result.error = QStringLiteral("Stopped");
		return result;
	}

	// The thumbnail
	if (options.thumbnail) {
		const QString withPicture = withThumbnail(onlyThumbnail ? job.path : made, temp.path(), duration, options.thumbnailWidth, stop);
		if (!withPicture.isEmpty() && (onlyThumbnail || QFileInfo(withPicture).size() < info.size())) {
			result.thumbnail = true;
			made = withPicture;
		}
	}
	if (onlyThumbnail) {
		if (!result.thumbnail) {
			result.error = problem.isEmpty() ? QStringLiteral("The thumbnail could not be added") : problem;
			return result;
		}
		const qint64 newDuration = durationOf(made);
		if (QFileInfo(made).size() < info.size() * 9 / 10 || (duration > 0 && qAbs(newDuration - duration) > qMax<qint64>(1000000, duration / 20))) {
			result.thumbnail = false;
			result.error = QStringLiteral("The file with the thumbnail would not be complete");
			return result;
		}
	}

	// Play it completely once: only a file without any error can take the place of the original
	const Output check = run("ffmpeg", { "-hide_banner", "-loglevel", "error", "-nostats", "-progress", "pipe:1", "-xerror", "-i", made, "-map", "0", "-f", "null", "-" }, nullptr, stop);
	if (!check.ok || !damage(check.error).isEmpty()) {
		result.error = QStringLiteral("The MP4 file does not play correctly: %1").arg(check.error.section('\n', -1));
		return result;
	}

	// The new file is complete next to the old one before anything is deleted, and it never takes the place of another file
	const QString base = info.path() + "/" + info.completeBaseName();
	const bool samePlace = QFileInfo(base + ".mp4") == info;
	const bool keep = options.keepOriginal && !onlyThumbnail; // the video inside is the same
	const QString target = samePlace ? base + ".mp4" : freeName(base);
	const QString part = target + ".part";
	QFile::remove(part);
	if (!QFile::copy(made, part) || !sameContent(made, part)) {
		QFile::remove(part);
		result.error = QStringLiteral("The new file could not be written in %1").arg(QDir::toNativeSeparators(info.path()));
		return result;
	}
	const QDateTime date = info.lastModified();
	if (samePlace) {
		if (keep) {
			QFile::rename(job.path, base + ".original.mp4");
		} else {
			QFile::remove(target);
		}
	}
	if (!QFile::rename(part, target)) {
		result.error = QStringLiteral("The new file could not take its place: %1").arg(QDir::toNativeSeparators(part));
		return result;
	}
	setFileCreationDate(target, date);
	if (!samePlace && !keep) {
		QFile::remove(job.path);
	}
	const Probe now = probeFile(target);
	result.after.type = QStringLiteral("mp4");
	result.after.codec = now.codec;
	result.after.width = now.width;
	result.after.height = now.height;
	result.after.size = QFileInfo(target).size();
	result.converted = !onlyThumbnail;
	result.resized = !onlyThumbnail && resize;
	result.ok = true;
	result.error = onlyThumbnail ? problem : QString();
	result.path = QDir::toNativeSeparators(target);
	return result;
}


QString Mp4Converter::putNextTo(const QString &made, const QString &original, const QString &extension, bool keepOriginal, QString *error)
{
	static QMutex mutex; // two pictures can want the same name
	QMutexLocker locker(&mutex);
	const QFileInfo info(original);
	const QDateTime date = info.lastModified();
	const QString target = freeName(info.path() + "/" + info.completeBaseName(), extension), part = target + ".part";
	QFile::remove(part);
	if (!QFile::copy(made, part) || !sameContent(made, part)) {
		QFile::remove(part);
		*error = QStringLiteral("The new file could not be written in %1").arg(QDir::toNativeSeparators(info.path()));
		return QString();
	}
	if (!QFile::rename(part, target)) {
		QFile::remove(part);
		*error = QStringLiteral("The new file could not take its place: %1").arg(QDir::toNativeSeparators(target));
		return QString();
	}
	setFileCreationDate(target, date);
	if (!keepOriginal) {
		QFile::remove(original);
	}
	return QDir::toNativeSeparators(target);
}


void Mp4Converter::setBackground(Profile *profile)
{
	m_profile = profile;
	QFile file(profile->getPath() + "/69-mp4.json");
	if (!file.open(QFile::ReadOnly)) {
		return;
	}
	for (const auto &value : QJsonDocument::fromJson(file.readAll()).array()) {
		const QJsonObject object = value.toObject();
		Job job;
		job.path = object["path"].toString();
		job.md5 = object["md5"].toString();
		for (const auto &frame : object["frames"].toArray()) {
			job.frames.append({ frame.toArray()[0].toString(), frame.toArray()[1].toInt() });
		}
		if (!job.path.isEmpty()) {
			m_waiting.insert(key(job.path));
			m_jobs.append(job);
		}
	}
	file.close();
	next();
}

bool Mp4Converter::isBackground() const
{ return m_profile != nullptr; }
int Mp4Converter::count() const
{ return m_jobs.count(); }

bool Mp4Converter::isWaiting(const QString &path) const
{
	return m_waiting.contains(key(path));
}

void Mp4Converter::remember() const
{
	const QString path = m_profile->getPath() + "/69-mp4.json";
	if (m_jobs.isEmpty()) {
		QFile::remove(path);
		return;
	}
	QJsonArray list;
	for (const Job &job : m_jobs) {
		QJsonArray frames;
		for (const auto &frame : job.frames) {
			frames.append(QJsonArray { frame.first, frame.second });
		}
		list.append(QJsonObject { { "path", job.path }, { "md5", job.md5 }, { "frames", frames } });
	}
	QSaveFile file(path);
	if (file.open(QFile::WriteOnly)) {
		file.write(QJsonDocument(list).toJson(QJsonDocument::Compact));
		file.commit();
	}
}

void Mp4Converter::add(const Job &job)
{
	if (isWaiting(job.path)) {
		return;
	}
	m_waiting.insert(key(job.path));
	m_jobs.append(job);
	if (!m_rememberTimer->isActive()) {
		m_rememberTimer->start();
	}
	emit added(job.path);
	next();
}

int Mp4Converter::pictureLanes()
{ return qBound(1, QThread::idealThreadCount() / 2, 4); }

// One video at a time, FFmpeg already uses the whole processor for it. Pictures don't wait for videos.
void Mp4Converter::next()
{
	if (m_profile == nullptr || m_stop) {
		return;
	}
	const QSettings *settings = m_profile->getSettings();
	int videos = 0, pictures = 0;
	for (const Job &job : qAsConst(m_jobs)) {
		if (m_running.contains(job.path)) {
			(isStillName(job.path) ? pictures : videos)++;
		}
	}
	const QList<Job> jobs = m_jobs;
	for (const Job &job : jobs) {
		const bool picture = isStillName(job.path);
		if (m_running.contains(job.path) || (picture ? pictures >= pictureLanes() : videos >= 1)) {
			if (videos >= 1 && pictures >= pictureLanes()) {
				break;
			}
			continue;
		}
		(picture ? pictures : videos)++;
		m_running.append(job.path);
		emit progress(job.path, 0);
		const Options options = Options::read(settings);
		const auto pictureOptions = PictureConverter::Options::read(settings);
		QThreadPool::globalInstance()->start([this, job, options, pictureOptions]() {
			const Result result = PictureConverter::isStill(job.path) ? PictureConverter::convert(job.path, pictureOptions) : convert(job, options, [this, job](int percent) {
				QMetaObject::invokeMethod(this, [this, job, percent]() { emit progress(job.path, percent); }, Qt::QueuedConnection);
			}, &m_stop);
			QMetaObject::invokeMethod(this, [this, job, result]() { done(job, result); }, Qt::QueuedConnection);
		});
	}
}

void Mp4Converter::done(const Job &job, const Result &result)
{
	m_running.removeAll(job.path);
	if (m_profile == nullptr || (m_stop && !result.ok)) {
		return; // goes on the next time
	}
	m_jobs.removeIf([&job](const Job &other) { return other.path == job.path; });
	m_waiting.remove(key(job.path));
	if (m_stop) {
		remember();
	} else if (!m_rememberTimer->isActive()) {
		m_rememberTimer->start();
	}

	if (result.ok) {
		log(QStringLiteral("[Convert] `%1` is now `%2` (%3)").arg(job.path, result.path, result.encoder), Logger::Info);
		if (!job.md5.isEmpty()) {
			if (!QFile::exists(job.path)) {
				m_profile->removeMd5(job.md5, job.path);
			}
			m_profile->addMd5(job.md5, result.path);
		}
	} else if (!result.error.isEmpty()) {
		log(QStringLiteral("[Convert] `%1` stays as it is: %2").arg(job.path, result.error), result.picture ? Logger::Info : Logger::Error);
	}
	if (job.after != nullptr && QFile::exists(result.path)) {
		job.after(result.path); // also when it is still the original
	}
	emit finished(job.path, result);
	next();
}

// When the program is closed
void Mp4Converter::stop()
{
	m_stop = true;
	QThreadPool::globalInstance()->waitForDone(8000);
	QCoreApplication::sendPostedEvents(this, QEvent::MetaCall); // what was just finished
	m_rememberTimer->stop();
	if (m_profile != nullptr) {
		remember();
	}
}
