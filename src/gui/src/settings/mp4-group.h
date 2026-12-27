#ifndef MP4_GROUP_H
#define MP4_GROUP_H

#include <QGroupBox>


class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSettings;
class QSpinBox;

// 69: options of the conversion to MP4
class Mp4Group : public QGroupBox
{
	Q_OBJECT

	public:
		explicit Mp4Group(QSettings *settings, QWidget *parent = nullptr);
		void save();
		bool isOn() const;

	signals:
		void changed();
		void ffmpegFound(const QString &version); // at the place which was just chosen

	private:
		void checkFFmpeg();

		QSettings *m_settings;
		QCheckBox *m_enabled, *m_keep, *m_other, *m_thumbnail;
		QSpinBox *m_thumbnailWidth;
		QComboBox *m_codec, *m_quality, *m_maker, *m_height;
		QLineEdit *m_ffmpeg;
		QLabel *m_ffmpegState;
};

#endif // MP4_GROUP_H
