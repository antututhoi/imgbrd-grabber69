#ifndef MP4_GROUP_H
#define MP4_GROUP_H

#include <QGroupBox>


class QCheckBox;
class QComboBox;
class QSettings;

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

	private:
		QSettings *m_settings;
		QCheckBox *m_enabled, *m_keep, *m_other;
		QComboBox *m_codec, *m_quality, *m_maker;
};

#endif // MP4_GROUP_H
