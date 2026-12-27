#include "settings/mp4-group.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QtConcurrent>
#include "external/ffmpeg.h"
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

	auto *place = new QHBoxLayout;
	m_ffmpeg = new QLineEdit(settings->value("Save/ffmpegPath").toString(), this);
	m_ffmpeg->setPlaceholderText(tr("Found by itself. Else choose ffmpeg.exe"));
	auto *choose = new QPushButton(tr("Choose..."), this);
	place->addWidget(m_ffmpeg, 1);
	place->addWidget(choose);
	layout->addRow(tr("FFmpeg"), place);
	m_ffmpegState = new QLabel(this);
	m_ffmpegState->setWordWrap(true);
	layout->addRow(QString(), m_ffmpegState);
	connect(choose, &QPushButton::clicked, this, [this]() {
		#ifdef Q_OS_WIN
			const QString filter = tr("FFmpeg (ffmpeg.exe)");
		#else
			const QString filter = tr("FFmpeg (ffmpeg)");
		#endif
		const QString file = QFileDialog::getOpenFileName(this, tr("Where is ffmpeg.exe?"), m_ffmpeg->text(), filter);
		if (!file.isEmpty()) {
			m_ffmpeg->setText(QDir::toNativeSeparators(file));
			checkFFmpeg();
		}
	});
	connect(m_ffmpeg, &QLineEdit::editingFinished, this, &Mp4Group::checkFFmpeg);
	checkFFmpeg();

	m_codec = new QComboBox(this);
	m_codec->addItem(tr("AV1 (smallest files, needs a newer PC to play)"), "av1");
	m_codec->addItem(tr("H.265"), "h265");
	m_codec->addItem(tr("H.264 (plays everywhere)"), "h264");
	m_codec->setCurrentIndex(qMax(0, m_codec->findData(options.codec)));
	layout->addRow(tr("Codec"), m_codec);

	m_height = new QComboBox(this);
	for (int height : { 240, 360, 480, 720, 1080 }) {
		m_height->addItem(tr("%1p").arg(height), height);
	}
	m_height->addItem(tr("Keep the original size"), 0);
	if (m_height->findData(options.height) < 0) {
		m_height->insertItem(0, tr("%1p").arg(options.height), options.height);
	}
	m_height->setCurrentIndex(m_height->findData(options.height));
	m_height->setToolTip(tr("Bigger videos are made smaller, also MP4 files. Smaller ones stay as they are.\nThe number is the short side, so standing videos keep their quality too."));
	layout->addRow(tr("Size"), m_height);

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

	auto *thumbnail = new QHBoxLayout;
	m_thumbnail = new QCheckBox(tr("Put a thumbnail in the file, wide"), this);
	m_thumbnail->setToolTip(tr("Taken at 25 % of the video. File managers show it at once, also on a network drive."));
	m_thumbnail->setChecked(options.thumbnail);
	m_thumbnailWidth = new QSpinBox(this);
	m_thumbnailWidth->setRange(64, 1920);
	m_thumbnailWidth->setSingleStep(16);
	m_thumbnailWidth->setSuffix(tr(" px"));
	m_thumbnailWidth->setValue(options.thumbnailWidth);
	m_thumbnailWidth->setEnabled(options.thumbnail);
	connect(m_thumbnail, &QCheckBox::toggled, m_thumbnailWidth, &QWidget::setEnabled);
	thumbnail->addWidget(m_thumbnail);
	thumbnail->addWidget(m_thumbnailWidth);
	thumbnail->addStretch(1);
	layout->addRow(thumbnail);

	auto *info = new QLabel(tr("Works in the background, see the Downloads page. An MP4 file is only kept when it is smaller than the original and plays without an error. Only then the original is deleted.\nFiles you already have: Tools > Convert a folder to MP4."), this);
	info->setObjectName("panelInfo");
	info->setWordWrap(true);
	info->setMinimumHeight(info->fontMetrics().lineSpacing() * 5);
	info->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	layout->addRow(info);
	connect(m_enabled, &QCheckBox::toggled, this, &Mp4Group::changed);
}

bool Mp4Group::isOn() const
{ return m_enabled->isChecked(); }

// Shows at once whether the chosen place is right
void Mp4Group::checkFFmpeg()
{
	const QString path = m_ffmpeg->text().trimmed();
	const QString ffmpeg = FFmpeg::find(path, "ffmpeg"), ffprobe = FFmpeg::find(path, "ffprobe");
	if (!path.isEmpty() && ffmpeg.isEmpty()) {
		m_ffmpegState->setText(tr("There is no ffmpeg.exe at this place."));
		return;
	}
	m_ffmpegState->setText(tr("Looking for FFmpeg..."));
	auto *watcher = new QFutureWatcher<QStringList>(this);
	connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher, path]() {
		watcher->deleteLater();
		if (path != m_ffmpeg->text().trimmed()) {
			return;
		}
		const QStringList versions = watcher->result();
		if (versions[0].isEmpty()) {
			m_ffmpegState->setText(path.isEmpty() ? tr("FFmpeg was not found. Choose ffmpeg.exe.") : tr("This ffmpeg.exe does not start."));
		} else if (versions[1].isEmpty()) {
			m_ffmpegState->setText(tr("ffprobe.exe was not found. It has to be in the same folder as ffmpeg.exe."));
		} else {
			m_ffmpegState->setText(tr("Ready: FFmpeg %1").arg(versions[0]));
			emit ffmpegFound(versions[0]);
		}
	});
	watcher->setFuture(QtConcurrent::run([ffmpeg, ffprobe]() {
		return QStringList { FFmpeg::version(15000, ffmpeg.isEmpty() ? "ffmpeg" : ffmpeg), FFmpeg::version(15000, ffprobe.isEmpty() ? "ffprobe" : ffprobe) };
	}));
}

void Mp4Group::save()
{
	m_settings->setValue("Save/ffmpegPath", m_ffmpeg->text().trimmed());
	FFmpeg::setLocation(m_ffmpeg->text());
	m_settings->setValue("Save/Mp4/enabled", m_enabled->isChecked());
	m_settings->setValue("Save/Mp4/codec", m_codec->currentData().toString());
	m_settings->setValue("Save/Mp4/height", m_height->currentData().toInt());
	m_settings->setValue("Save/Mp4/thumbnail", m_thumbnail->isChecked());
	m_settings->setValue("Save/Mp4/thumbnailWidth", m_thumbnailWidth->value());
	m_settings->setValue("Save/Mp4/quality", m_quality->currentIndex());
	m_settings->setValue("Save/Mp4/graphicsCard", m_maker->currentIndex() == 1);
	m_settings->setValue("Save/Mp4/keepOriginal", m_keep->isChecked());
	m_settings->setValue("Save/Mp4/otherMp4", m_other->isChecked());
}
