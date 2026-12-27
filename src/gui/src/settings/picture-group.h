#ifndef PICTURE_GROUP_H
#define PICTURE_GROUP_H

#include <QGroupBox>


class QCheckBox;
class QComboBox;
class QLabel;
class QSettings;
class QSlider;
class QSpinBox;

// 69: options of the conversion of still pictures
class PictureGroup : public QGroupBox
{
	Q_OBJECT

	public:
		explicit PictureGroup(QSettings *settings, QWidget *parent = nullptr);
		void save();
		bool isOn() const;

	signals:
		void changed();

	private:
		void explain();

		QSettings *m_settings;
		QCheckBox *m_enabled, *m_keep;
		QComboBox *m_type;
		QSlider *m_slider;
		QSpinBox *m_quality;
		QLabel *m_meaning;
};

#endif // PICTURE_GROUP_H
