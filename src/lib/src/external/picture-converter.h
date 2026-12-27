#ifndef PICTURE_CONVERTER_H
#define PICTURE_CONVERTER_H

#include <QString>
#include "external/mp4-converter.h"


class QSettings;

/**
 * 69: turns still pictures (JPG, PNG, BMP, TIFF, GIF with one picture...) into WebP or JPG files.
 *
 * No other program is needed. The work is given to Mp4Converter::add(), which has the list of everything to convert.
 * The original is only deleted when the new file is smaller, opens correctly and shows the same picture.
 */
class PictureConverter
{
	public:
		static constexpr int lossless = 100;
		struct Options
		{
			QString type = "webp"; // webp or jpg
			int quality = 90; // 100 = lossless (WebP)
			bool keepOriginal = false;
			static Options read(const QSettings *settings);
		};

		static bool isEnabled(const QSettings *settings);
		static bool isStill(const QString &path); // a picture which does not move
		static bool hasWork(const QString &path, const Options &options);
		static Mp4Converter::Result convert(const QString &path, const Options &options);
};

#endif // PICTURE_CONVERTER_H
