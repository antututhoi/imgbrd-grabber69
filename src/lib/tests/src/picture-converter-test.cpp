#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QTemporaryDir>
#include "catch.h"
#include "external/picture-converter.h"


static QImage drawing(bool seeThrough = false)
{
	QImage image(700, 500, seeThrough ? QImage::Format_ARGB32 : QImage::Format_RGB32);
	image.fill(seeThrough ? QColor(0, 0, 0, 0) : QColor(40, 90, 160));
	QPainter painter(&image);
	painter.setRenderHint(QPainter::Antialiasing);
	for (int i = 0; i < 160; ++i) {
		painter.setBrush(QColor::fromHsv((i * 37) % 360, 160, 220));
		painter.drawEllipse((i * 97) % 650, (i * 61) % 450, 30 + i % 40, 30 + i % 30);
	}
	return image;
}

TEST_CASE("PictureConverter")
{
	QTemporaryDir temp;
	const QString dir = temp.path() + QString::fromUtf8("/Ti\xe1\xba\xbfng \xe7\x8c\xab");
	REQUIRE(QDir().mkpath(dir));
	PictureConverter::Options options;

	SECTION("Every type becomes WebP")
	{
		for (const QString &type : { "png", "jpg", "bmp", "tiff" }) {
			const QString file = dir + "/a." + type;
			REQUIRE(drawing().save(file, nullptr, 100));
			REQUIRE(PictureConverter::isStill(file));
			const auto result = PictureConverter::convert(file, options);
			REQUIRE(result.error == QString());
			REQUIRE(result.ok);
			REQUIRE(QFileInfo(result.path).fileName() == "a.webp");
			REQUIRE(!QFile::exists(file));
			REQUIRE(QImage(result.path).size() == QSize(700, 500));
			REQUIRE(result.before.type == type);
			REQUIRE(result.after.size < result.before.size);
			REQUIRE(!PictureConverter::convert(result.path, options).ok); // only once
			REQUIRE(QFile::exists(result.path));
			QFile::remove(result.path);
		}
	}

	SECTION("Lossless and see-through")
	{
		const QImage image = drawing(true);
		REQUIRE(image.save(dir + "/a.png"));
		options.quality = 100;
		options.keepOriginal = true;
		const auto result = PictureConverter::convert(dir + "/a.png", options);
		REQUIRE(result.ok);
		REQUIRE(QFile::exists(dir + "/a.png"));
		const QImage after = QImage(result.path).convertToFormat(QImage::Format_ARGB32);
		REQUIRE(after.pixel(350, 499) == image.pixel(350, 499));
		REQUIRE(after.pixel(100, 100) == image.pixel(100, 100));
		options.type = "jpg";
		options.quality = 80;
		const auto jpg = PictureConverter::convert(dir + "/a.png", options);
		REQUIRE(jpg.ok);
		REQUIRE(QFileInfo(jpg.path).suffix() == "jpg");
	}

	SECTION("Only smaller files are kept")
	{
		REQUIRE(drawing().save(dir + "/a.jpg", nullptr, 15));
		options.quality = 98;
		const auto result = PictureConverter::convert(dir + "/a.jpg", options);
		REQUIRE(!result.ok);
		REQUIRE(result.error.contains("smaller"));
		REQUIRE(QFile::exists(dir + "/a.jpg"));
		REQUIRE(!QFile::exists(dir + "/a.webp"));
	}

	SECTION("Simple drawings become lossless instead of staying PNG")
	{
		QImage image(900, 700, QImage::Format_RGB32);
		image.fill(Qt::white);
		QPainter painter(&image);
		for (int i = 0; i < 60; ++i) {
			painter.fillRect((i * 97) % 850, (i * 61) % 650, 50, 40, QColor::fromHsv((i * 37) % 360, 255, 200));
		}
		painter.end();
		REQUIRE(image.save(dir + "/a.png"));
		const auto result = PictureConverter::convert(dir + "/a.png", options);
		REQUIRE(result.ok);
		REQUIRE(result.encoder == "lossless");
		REQUIRE(QImage(result.path).convertToFormat(QImage::Format_RGB32) == image);
	}

	SECTION("Damaged files are never deleted")
	{
		for (const QString &type : { "png", "jpg" }) {
			const QString name = dir + "/b." + type;
			REQUIRE(drawing().save(name, nullptr, 95));
			QFile file(name);
			REQUIRE(file.resize(file.size() / 2));
			const auto result = PictureConverter::convert(name, options);
			REQUIRE(!result.ok);
			REQUIRE(!result.error.isEmpty());
			REQUIRE(QFile::exists(name));
			REQUIRE(!QFile::exists(dir + "/b.webp"));
		}
	}

	SECTION("Too long for WebP, and other files with the same name")
	{
		REQUIRE(QImage(20, 17000, QImage::Format_RGB32).save(dir + "/long.png"));
		REQUIRE(!PictureConverter::convert(dir + "/long.png", options).ok);
		REQUIRE(QFile::exists(dir + "/long.png"));

		QFile other(dir + "/c.webp");
		REQUIRE(other.open(QFile::WriteOnly));
		other.write("something else");
		other.close();
		REQUIRE(drawing().save(dir + "/c.png"));
		const auto result = PictureConverter::convert(dir + "/c.png", options);
		REQUIRE(result.ok);
		REQUIRE(QFileInfo(result.path).fileName() == "c (2).webp");
		REQUIRE(other.size() == 14);
	}
}
