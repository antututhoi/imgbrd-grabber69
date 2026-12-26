#include "settings/mp4-group.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QSettings>
#include "external/mp4-converter.h"


Mp4Group::Mp4Group(QSettings *settings, QWidget *parent)
	: QGroupBox(parent), m_settings(settings)
{
	setTitle(tr("MP4 for everything that moves"));
	const auto options = Mp4Converter::Options::read(settings);
	auto *layout = new QFormLayout(this);

	m_enabled = new QCheckBox(tr("Convert what I download: GIF, animated WebP, PNG and AVIF, ugoira, WebM, MKV, AVI, MOV..."), this);
	m_enabled->setChecked(Mp4Converter::isEnabled(settings));
	layout->addRow(m_enabled);

	m_codec = new QComboBox(this);
	m_codec->addItem(tr("AV1 (smallest files, needs a newer PC to play)"), "av1");
	m_codec->addItem(tr("H.265"), "h265");
	m_codec->addItem(tr("H.264 (plays everywhere)"), "h264");
	m_codec->setCurrentIndex(qMax(0, m_codec->findData(options.codec)));
	layout->addRow(tr("Codec"), m_codec);

	m_quality = new QComboBox(this);
	m_quality->addItems({ tr("Best"), tr("Good"), tr("Small files") });
	m_quality->setCurrentIndex(options.quality);
	layout->addRow(tr("Quality"), m_quality);

	m_maker = new QComboBox(this);
	m_maker->addItems({ tr("Processor (better files)"), tr("Graphics card when it can (faster)") });
	m_maker->setCurrentIndex(options.graphicsCard ? 1 : 0);
	layout->addRow(tr("Made by"), m_maker);

	m_keep = new QCheckBox(tr("Keep the original file too"), this);
	m_keep->setChecked(options.keepOriginal);
	layout->addRow(m_keep);
	m_other = new QCheckBox(tr("Also MP4 files with another codec"), this);
	m_other->setToolTip(tr("They are made again with the codec above: smaller, but a bit of quality is lost."));
	m_other->setChecked(options.otherMp4);
	layout->addRow(m_other);

	auto *info = new QLabel(tr("Works in the background, see the Downloads page. The original is only deleted when the MP4 file is ready.\nFiles you already have: Tools > Convert a folder to MP4.\nNeeds ffmpeg.exe and ffprobe.exe, in the PATH of Windows or next to Grabber.exe."), this);
	info->setObjectName("panelInfo");
	info->setWordWrap(true);
	info->setMinimumHeight(info->fontMetrics().lineSpacing() * 5);
	info->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	layout->addRow(info);
	connect(m_enabled, &QCheckBox::toggled, this, &Mp4Group::changed);
}

bool Mp4Group::isOn() const
{ return m_enabled->isChecked(); }

void Mp4Group::save()
{
	m_settings->setValue("Save/Mp4/enabled", m_enabled->isChecked());
	m_settings->setValue("Save/Mp4/codec", m_codec->currentData().toString());
	m_settings->setValue("Save/Mp4/quality", m_quality->currentIndex());
	m_settings->setValue("Save/Mp4/graphicsCard", m_maker->currentIndex() == 1);
	m_settings->setValue("Save/Mp4/keepOriginal", m_keep->isChecked());
	m_settings->setValue("Save/Mp4/otherMp4", m_other->isChecked());
}
