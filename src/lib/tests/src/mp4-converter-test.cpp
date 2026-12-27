#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include "catch.h"
#include "external/ffmpeg.h"
#include "external/mp4-converter.h"
#include "utils/zip.h"


static bool ffmpeg(const QStringList &params)
{
	QProcess process;
	process.start("ffmpeg", QStringList { "-v", "error", "-y", "-f", "lavfi", "-i" } + params);
	return process.waitForStarted(5000) && process.waitForFinished(60000) && process.exitCode() == 0;
}

static QString probe(const QString &path, const QString &what)
{
	QProcess process;
	process.start("ffprobe", { "-v", "error", "-show_entries", what, "-of", "default=nw=1:nk=1", path });
	process.waitForFinished(30000);
	return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
}

TEST_CASE("Mp4Converter")
{
	QTemporaryDir temp;
	const QString dir = temp.path() + QString::fromUtf8("/Ti\xe1\xba\xbfng \xe7\x8c\xab");
	REQUIRE(QDir().mkpath(dir));

	SECTION("What moves")
	{
		QImage(10, 10, QImage::Format_RGB32).save(dir + "/still.png");
		REQUIRE(!Mp4Converter::isMoving(dir + "/still.png"));
		REQUIRE(!Mp4Converter::isMoving(dir + "/missing.gif"));
		REQUIRE(Mp4Converter::isMoving(dir + "/film.webm"));
	}

	if (!ffmpeg({ "testsrc2=s=201x151:r=10:d=1", dir + "/a.gif" })) {
		WARN("FFmpeg is not installed, the conversions are not tested");
		return;
	}
	Mp4Converter::Options options;
	options.height = 0;
	options.thumbnail = false;

	SECTION("GIF")
	{
		REQUIRE(Mp4Converter::isMoving(dir + "/a.gif"));
		const auto result = Mp4Converter::convert({ dir + "/a.gif", "", {}, nullptr }, options);
		REQUIRE(result.error == QString());
		REQUIRE(result.ok);
		REQUIRE(QFileInfo(result.path).fileName() == "a.mp4");
		REQUIRE(!QFile::exists(dir + "/a.gif"));
		REQUIRE(probe(result.path, "stream=codec_name,width,height") == "av1\n200\n150");
	}

	SECTION("Keep the original")
	{
		options.keepOriginal = true;
		options.codec = "h264";
		const auto result = Mp4Converter::convert({ dir + "/a.gif", "", {}, nullptr }, options);
		REQUIRE(result.ok);
		REQUIRE(QFile::exists(dir + "/a.gif"));
		REQUIRE(probe(result.path, "stream=codec_name") == "h264");
	}

	SECTION("Damaged files are never deleted")
	{
		QFile file(dir + "/a.gif");
		REQUIRE(file.resize(file.size() / 2));
		const auto result = Mp4Converter::convert({ dir + "/a.gif", "", {}, nullptr }, options);
		REQUIRE(!result.ok);
		REQUIRE(!result.error.isEmpty());
		REQUIRE(QFile::exists(dir + "/a.gif"));
		REQUIRE(!QFile::exists(dir + "/a.mp4"));
	}

	SECTION("Only smaller files are kept")
	{
		REQUIRE(ffmpeg({ "color=red:s=64x64:r=2:d=1", dir + "/tiny.gif" }));
		const auto result = Mp4Converter::convert({ dir + "/tiny.gif", "", {}, nullptr }, options);
		REQUIRE(!result.ok);
		REQUIRE(result.error.contains("smaller"));
		REQUIRE(result.path == dir + "/tiny.gif");
		REQUIRE(QFile::exists(dir + "/tiny.gif"));
		REQUIRE(!QFile::exists(dir + "/tiny.mp4"));
	}

	SECTION("FFmpeg at another place")
	{
		const QString real = QStandardPaths::findExecutable("ffmpeg");
		REQUIRE(QDir().mkpath(dir + "/tools/bin"));
		REQUIRE(FFmpeg::find(dir + "/tools", "ffmpeg").isEmpty());
		REQUIRE(QFile::copy(real, dir + "/tools/bin/" + QFileInfo(real).fileName()));
		const QString found = FFmpeg::find(dir + "/tools", "ffmpeg");
		REQUIRE(!found.isEmpty());
		REQUIRE(FFmpeg::find(found, "ffmpeg") == found);
		FFmpeg::setLocation(dir + "/tools");
		const QString used = FFmpeg::program("ffmpeg"), other = FFmpeg::program("ffprobe");
		const auto result = Mp4Converter::convert({ dir + "/a.gif", "", {}, nullptr }, options);
		FFmpeg::setLocation(QString());
		REQUIRE(used == found);
		REQUIRE(other == "ffprobe");
		REQUIRE(result.error == QString());
		REQUIRE(result.ok);
	}

	SECTION("Another file with the same name is not replaced")
	{
		QFile other(dir + "/a.mp4");
		REQUIRE(other.open(QFile::WriteOnly));
		REQUIRE(other.write("something else") == 14);
		other.close();
		const auto result = Mp4Converter::convert({ dir + "/a.gif", "", {}, nullptr }, options);
		REQUIRE(result.ok);
		REQUIRE(QFileInfo(result.path).fileName() == "a (2).mp4");
		REQUIRE(QFileInfo(dir + "/a.mp4").size() == 14);
	}

	SECTION("Animated PNG")
	{
		REQUIRE(ffmpeg({ "testsrc2=s=200x150:r=10:d=1", "-plays", "0", "-f", "apng", dir + "/b.png" }));
		REQUIRE(Mp4Converter::isMoving(dir + "/b.png"));
		const auto result = Mp4Converter::convert({ dir + "/b.png", "", {}, nullptr }, options);
		REQUIRE(result.error == QString());
		REQUIRE(probe(result.path, "stream=codec_name") == "av1");
	}

	SECTION("Animated WebP")
	{
		REQUIRE(ffmpeg({ "testsrc2=s=200x150:r=10:d=1", "-c:v", "libwebp_anim", "-loop", "0", dir + "/w.webp" }));
		REQUIRE(Mp4Converter::isMoving(dir + "/w.webp"));
		const auto result = Mp4Converter::convert({ dir + "/w.webp", "", {}, nullptr }, options);
		REQUIRE(result.error == QString());
		REQUIRE(probe(result.path, "stream=codec_name") == "av1");
		REQUIRE(qAbs(probe(result.path, "format=duration").toDouble() - 1.0) < 0.3);
	}

	SECTION("Video with sound")
	{
		REQUIRE(ffmpeg({ "testsrc2=s=320x240:r=25:d=1", "-f", "lavfi", "-i", "sine=d=1", "-c:v", "libvpx-vp9", "-lossless", "1", "-c:a", "libopus", dir + "/c.webm" }));
		int last = -1;
		const auto result = Mp4Converter::convert({ dir + "/c.webm", "", {}, nullptr }, options, [&last](int percent) { last = percent; });
		REQUIRE(result.error == QString());
		REQUIRE(last > 50);
		REQUIRE(probe(result.path, "stream=codec_name") == "av1\naac");

		// It is a MP4 file now: nothing more to do
		const auto again = Mp4Converter::convert({ result.path, "", {}, nullptr }, options);
		REQUIRE(!again.ok);
		REQUIRE(again.error == QString());
		REQUIRE(again.path == result.path);

		// Another codec, and the original has the same name
		options.codec = "h265";
		REQUIRE(!Mp4Converter::convert({ result.path, "", {}, nullptr }, options).ok);
		options.otherMp4 = true;
		const auto other = Mp4Converter::convert({ result.path, "", {}, nullptr }, options);
		REQUIRE(other.error == QString());
		REQUIRE(QFileInfo(other.path).fileName() == "c.mp4");
		REQUIRE(probe(other.path, "stream=codec_name") == "hevc\naac");
	}

	SECTION("Ugoira")
	{
		REQUIRE(ffmpeg({ "testsrc2=s=160x121:r=4:d=1", dir + "/%06d.jpg" }));
		QHash<QString, QString> files;
		QList<QPair<QString, int>> frames;
		for (const QString &name : QDir(dir).entryList({ "*.jpg" })) {
			files.insert(dir + "/" + name, name);
			frames.append({ QString(), 250 });
		}
		REQUIRE(createZip(dir + "/u.zip", files));
		const auto unknown = Mp4Converter::convert({ dir + "/u.zip", "", {}, nullptr }, options);
		REQUIRE(!unknown.ok);
		REQUIRE(QFile::exists(dir + "/u.zip"));
		const auto result = Mp4Converter::convert({ dir + "/u.zip", "", frames, nullptr }, options);
		REQUIRE(result.error == QString());
		REQUIRE(probe(result.path, "stream=codec_name,width,height") == "av1\n160\n120");
		REQUIRE(qAbs(probe(result.path, "format=duration").toDouble() - 1.0) < 0.3);
	}

	SECTION("Very small picture")
	{
		// Too small for some AV1 encoders
		REQUIRE(ffmpeg({ "testsrc2=s=48x40:r=25:d=4", dir + "/s.gif" }));
		const auto result = Mp4Converter::convert({ dir + "/s.gif", "", {}, nullptr }, options);
		REQUIRE(result.error == QString());
		REQUIRE(result.ok);
	}

	SECTION("Smaller videos with a thumbnail")
	{
		options.height = 480;
		options.thumbnail = true;
		REQUIRE(ffmpeg({ "testsrc2=s=1280x720:r=10:d=4", "-f", "lavfi", "-i", "sine=d=4", "-c:v", "libvpx-vp9", "-lossless", "1", "-c:a", "libopus", dir + "/big.webm" }));
		const auto result = Mp4Converter::convert({ dir + "/big.webm", "", {}, nullptr }, options);
		REQUIRE(result.error == QString());
		REQUIRE(result.ok);
		REQUIRE(result.converted);
		REQUIRE(result.resized);
		REQUIRE(result.thumbnail);
		REQUIRE(result.before.type == "webm");
		REQUIRE(result.before.codec == "vp9");
		REQUIRE(result.before.height == 720);
		REQUIRE(result.after.width == 854);
		REQUIRE(result.after.height == 480);
		REQUIRE(result.after.codec == "av1");
		REQUIRE(result.after.size == QFileInfo(result.path).size());
		REQUIRE(probe(result.path, "stream_disposition=attached_pic") == "0\n0\n1");
		REQUIRE(probe(result.path, "stream=codec_name") == "av1\naac\nmjpeg");

		// Nothing is left to do the second time
		REQUIRE(!Mp4Converter::hasWork(result.path, options));
		REQUIRE(!Mp4Converter::convert({ result.path, "", {}, nullptr }, options).ok);
	}

	SECTION("Standing videos")
	{
		options.height = 480;
		options.codec = "h264";
		REQUIRE(ffmpeg({ "testsrc2=s=720x1280:r=10:d=2", "-c:v", "libvpx-vp9", "-lossless", "1", dir + "/tall.webm" }));
		const auto result = Mp4Converter::convert({ dir + "/tall.webm", "", {}, nullptr }, options);
		REQUIRE(result.error == QString());
		REQUIRE(result.after.width == 480);
		REQUIRE(result.after.height == 854);
	}

	SECTION("MP4 files")
	{
		options.height = 480;
		options.thumbnail = true;
		REQUIRE(ffmpeg({ "testsrc2=s=640x360:r=10:d=3", "-c:v", "libx264", dir + "/small.mp4" }));
		REQUIRE(Mp4Converter::hasWork(dir + "/small.mp4", options));
		const auto small = Mp4Converter::convert({ dir + "/small.mp4", "", {}, nullptr }, options);
		REQUIRE(small.ok);
		REQUIRE(!small.converted);
		REQUIRE(!small.resized);
		REQUIRE(small.thumbnail);
		REQUIRE(small.after.codec == "h264");
		REQUIRE(small.after.height == 360);

		REQUIRE(ffmpeg({ "testsrc2=s=1920x1080:r=10:d=2", "-c:v", "libx264", "-crf", "5", dir + "/large.mp4" }));
		const auto large = Mp4Converter::convert({ dir + "/large.mp4", "", {}, nullptr }, options);
		REQUIRE(large.ok);
		REQUIRE(large.resized);
		REQUIRE(large.thumbnail);
		REQUIRE(large.after.height == 480);
		REQUIRE(QDir(dir).entryList({ "large*" }).count() == 1);

		// Not smaller: the video stays as it is, but gets its thumbnail
		REQUIRE(ffmpeg({ "color=red:s=1920x1080:r=1:d=2", "-c:v", "libx264", "-crf", "51", dir + "/plain.mp4" }));
		options.quality = 0;
		options.height = 1000;
		const auto plain = Mp4Converter::convert({ dir + "/plain.mp4", "", {}, nullptr }, options);
		REQUIRE(plain.ok);
		REQUIRE(plain.thumbnail);
		REQUIRE((plain.converted || plain.after.height == 1080));
	}

	SECTION("Broken file")
	{
		QFile file(dir + "/broken.webm");
		REQUIRE(file.open(QFile::WriteOnly));
		file.write("this is not a video");
		file.close();
		const auto result = Mp4Converter::convert({ dir + "/broken.webm", "", {}, nullptr }, options);
		REQUIRE(!result.ok);
		REQUIRE(!result.error.isEmpty());
		REQUIRE(result.path == dir + "/broken.webm");
		REQUIRE(QFile::exists(dir + "/broken.webm"));
		REQUIRE(!QFile::exists(dir + "/broken.mp4"));
	}
}
