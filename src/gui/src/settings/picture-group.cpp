#include "settings/picture-group.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include "external/picture-converter.h"


PictureGroup::PictureGroup(QSettings *settings, QWidget *parent)
	: QGroupBox(parent), m_settings(settings)
{
	setTitle(tr("WebP for still pictures"));
	const auto options = PictureConverter::Options::read(settings);
	auto *layout = new QFormLayout(this);

	m_enabled = new QCheckBox(tr("Convert what I download: JPG, PNG, BMP, TIFF..."), this);
	m_enabled->setChecked(PictureConverter::isEnabled(settings));
	layout->addRow(m_enabled);

	m_type = new QComboBox(this);
	m_type->addItem(tr("WebP (smallest files)"), "webp");
	m_type->addItem(tr("JPG (opens everywhere, see-through parts become black)"), "jpg");
	m_type->setCurrentIndex(qMax(0, m_type->findData(options.type)));
	layout->addRow(tr("Type"), m_type);

	auto *row = new QHBoxLayout;
	m_slider = new QSlider(Qt::Horizontal, this);
	m_slider->setRange(40, 100);
	m_quality = new QSpinBox(this);
	m_quality->setRange(40, 100);
	m_slider->setValue(options.quality);
	m_quality->setValue(options.quality);
	connect(m_slider, &QSlider::valueChanged, m_quality, &QSpinBox::setValue);
	connect(m_quality, qOverload<int>(&QSpinBox::valueChanged), m_slider, &QSlider::setValue);
	row->addWidget(m_slider, 1);
	row->addWidget(m_quality);
	layout->addRow(tr("Quality"), row);
	m_meaning = new QLabel(this);
	layout->addRow(QString(), m_meaning);
	connect(m_quality, qOverload<int>(&QSpinBox::valueChanged), this, &PictureGroup::explain);
	connect(m_type, qOverload<int>(&QComboBox::currentIndexChanged), this, &PictureGroup::explain);
	explain();

	m_keep = new QCheckBox(tr("Keep the original file too"), this);
	m_keep->setChecked(options.keepOriginal);
	layout->addRow(m_keep);

	auto *info = new QLabel(tr("No other program is needed. The new file is only kept when it is smaller and opens correctly. Only then the original is deleted.\nFiles you already have: Tools > Convert a folder of pictures."), this);
	info->setObjectName("panelInfo");
	info->setWordWrap(true);
	info->setMinimumHeight(info->fontMetrics().lineSpacing() * 4);
	info->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	layout->addRow(info);
	connect(m_enabled, &QCheckBox::toggled, this, &PictureGroup::changed);
}

bool PictureGroup::isOn() const
{ return m_enabled->isChecked(); }

void PictureGroup::explain()
{
	const int quality = m_quality->value();
	const bool webp = m_type->currentData().toString() == QLatin1String("webp");
	if (quality == PictureConverter::lossless && webp) {
		m_meaning->setText(tr("Lossless: exactly the same picture. Helps for PNG, a JPG mostly stays as it is."));
	} else if (quality >= 95) {
		m_meaning->setText(tr("Best: bigger files"));
	} else if (quality >= 85) {
		m_meaning->setText(tr("Very good: a difference is hard to see"));
	} else if (quality >= 70) {
		m_meaning->setText(tr("Good: small files, small differences"));
	} else {
		m_meaning->setText(tr("Very small files, the difference can be seen"));
	}
}

void PictureGroup::save()
{
	m_settings->setValue("Save/Picture/enabled", m_enabled->isChecked());
	m_settings->setValue("Save/Picture/type", m_type->currentData().toString());
	m_settings->setValue("Save/Picture/quality", m_quality->value());
	m_settings->setValue("Save/Picture/keepOriginal", m_keep->isChecked());
}
