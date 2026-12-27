#include "external/picture-converter.h"
#include <QColorSpace>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <QSettings>
#include <QTemporaryDir>
#include "functions.h"


PictureConverter::Options PictureConverter::Options::read(const QSettings *settings)
{
	Options options;
	options.type = settings->value("Save/Picture/type", "webp").toString() == QLatin1String("jpg") ? QStringLiteral("jpg") : QStringLiteral("webp");
	options.quality = qBound(1, settings->value("Save/Picture/quality", 90).toInt(), lossless);
	options.keepOriginal = settings->value("Save/Picture/keepOriginal", false).toBool();
	return options;
}

bool PictureConverter::isEnabled(const QSettings *settings)
{ return settings->value("Save/Picture/enabled", true).toBool(); }

// The type of the content, whatever the name says
static QString typeOf(const QString &path)
{
	QImageReader reader(path);
	reader.setDecideFormatFromContent(true);
	const QString type = reader.canRead() ? QString::fromLatin1(reader.format()).toLower() : QString();
	return type == QLatin1String("jpeg") ? QStringLiteral("jpg") : type;
}

bool PictureConverter::isStill(const QString &path)
{
	static const QStringList names { "jpg", "jpeg", "jfif", "png", "bmp", "tif", "tiff", "tga", "gif", "webp" };
	return names.contains(QFileInfo(path).suffix().toLower()) && !Mp4Converter::isMoving(path) && !typeOf(path).isEmpty();
}

bool PictureConverter::hasWork(const QString &path, const Options &options)
{ return isStill(path) && typeOf(path) != options.type; }

// A download which stopped too early can still be opened, with a grey or missing part
static bool isComplete(const QString &path, const QString &type)
{
	const QByteArray end = type == QLatin1String("jpg") ? QByteArray::fromHex("ffd9") : (type == QLatin1String("png") ? QByteArray("IEND") : QByteArray());
	if (end.isEmpty()) {
		return true;
	}
	QFile file(path);
	if (!file.open(QFile::ReadOnly)) {
		return false;
	}
	file.seek(qMax<qint64>(0, file.size() - 256 * 1024)); // some programs write something behind the picture
	return file.readAll().contains(end);
}

static QImage readPicture(const QString &path, QString *error)
{
	QImageReader reader(path);
	reader.setDecideFormatFromContent(true);
	reader.setAutoTransform(true); // photos which are turned
	reader.setAllocationLimit(2048);
	const QImage image = reader.read();
	if (image.isNull()) {
		*error = reader.errorString();
	}
	return image;
}

// The colours are nearly the same everywhere
static bool looksTheSame(const QImage &first, const QImage &second)
{
	if (first.size() != second.size()) {
		return false;
	}
	auto small = [](const QImage &image) {
		return image.scaled(48, 48, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32_Premultiplied);
	};
	const QImage a = small(first), b = small(second);
	for (int y = 0; y < a.height(); ++y) {
		const auto *lineA = reinterpret_cast<const QRgb*>(a.constScanLine(y));
		const auto *lineB = reinterpret_cast<const QRgb*>(b.constScanLine(y));
		for (int x = 0; x < a.width(); ++x) {
			if (qAbs(qRed(lineA[x]) - qRed(lineB[x])) > 40 || qAbs(qGreen(lineA[x]) - qGreen(lineB[x])) > 40 || qAbs(qBlue(lineA[x]) - qBlue(lineB[x])) > 40 || qAbs(qAlpha(lineA[x]) - qAlpha(lineB[x])) > 40) {
				return false;
			}
		}
	}
	return true;
}

Mp4Converter::Result PictureConverter::convert(const QString &path, const Options &options)
{
	Mp4Converter::Result result;
	result.path = path;
	result.picture = true;
	const QFileInfo info(path);
	if (!info.exists()) {
		result.error = QStringLiteral("The file is not there anymore");
		return result;
	}
	if (!hasWork(path, options)) {
		return result;
	}
	const QString type = typeOf(path);
	const QString name = options.type == QLatin1String("jpg") ? QStringLiteral("JPG") : QStringLiteral("WebP");
	result.before.type = type;
	result.before.size = info.size();
	if (!isComplete(path, type)) {
		result.error = QStringLiteral("This picture is not complete");
		return result;
	}

	QImage image = readPicture(path, &result.error);
	if (image.isNull()) {
		return result;
	}
	result.before.width = image.width();
	result.before.height = image.height();
	const int limit = options.type == QLatin1String("webp") ? 16383 : 65500;
	if (image.width() > limit || image.height() > limit) {
		result.error = QStringLiteral("Too big for %1, which can have %2 pixels on a side").arg(name).arg(limit);
		return result;
	}

	// Colours for printing can't be in a WebP file
	if (image.format() == QImage::Format_CMYK8888) {
		image = image.colorSpace().isValid() ? image.convertedToColorSpace(QColorSpace::SRgb, QImage::Format_RGB32) : image.convertToFormat(QImage::Format_RGB32);
	}
	if (options.type == QLatin1String("jpg") && image.hasAlphaChannel()) {
		QImage black(image.size(), QImage::Format_RGB32);
		black.fill(Qt::black);
		black.setColorSpace(image.colorSpace());
		QPainter(&black).drawImage(0, 0, image);
		image = black;
	} else if (image.format() != QImage::Format_RGB32) {
		image = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
	}

	QTemporaryDir temp;
	const QString made = temp.filePath("out." + options.type);
	int quality = options.quality;
	auto write = [&]() {
		QImageWriter writer(made, options.type.toLatin1());
		writer.setQuality(quality); // Qt makes a lossless WebP file with 100
		writer.setOptimizedWrite(true);
		if (!temp.isValid() || !writer.write(image)) {
			result.error = QStringLiteral("The %1 file could not be made: %2").arg(name, writer.errorString());
			return false;
		}
		return true;
	};
	if (!write()) {
		return result;
	}
	if (QFileInfo(made).size() >= info.size() && options.type == QLatin1String("webp") && type != QLatin1String("jpg") && quality < lossless) {
		// Simple drawings and screenshots are smaller when nothing is lost
		quality = lossless;
		if (!write()) {
			return result;
		}
	}
	const qint64 size = QFileInfo(made).size();
	if (size >= info.size()) {
		result.error = QStringLiteral("The %1 file would not be smaller (%2 instead of %3)").arg(name, formatFilesize(size), formatFilesize(info.size()));
		return result;
	}

	// Open it once: only a correct file can take the place of the original
	QString error;
	const QImage again = readPicture(made, &error);
	if (again.isNull() || !looksTheSame(image, again)) {
		result.error = QStringLiteral("The %1 file is not correct: %2").arg(name, error);
		return result;
	}

	const QString target = Mp4Converter::putNextTo(made, path, options.type, options.keepOriginal, &result.error);
	if (target.isEmpty()) {
		return result;
	}
	result.after.type = options.type;
	result.after.width = again.width();
	result.after.height = again.height();
	result.after.size = size;
	result.encoder = quality == lossless && options.type == QLatin1String("webp") ? QStringLiteral("lossless") : QStringLiteral("quality %1").arg(quality);
	result.converted = true;
	result.ok = true;
	result.path = target;
	return result;
}
