#include "docks/settings-dock.h"
#include <QCompleter>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QSettings>
#include <QString>
#include <QTimer>
#include <ui_settings-dock.h>
#include "filename/filename.h"
#include "functions.h"
#include "models/profile.h"
#include "ui/ui-colors.h"


SettingsDock::SettingsDock(Profile *profile, QWidget *parent)
	: Dock(parent), ui(new Ui::SettingsDock), m_profile(profile), m_settings(profile->getSettings())
{
	ui->setupUi(this);
	refreshIcons();

	reset();

	m_lineFolder_completer = QStringList(m_settings->value("Save/path").toString());
	ui->lineFolder->setCompleter(new QCompleter(m_lineFolder_completer, ui->lineFolder));
	// m_lineFilename_completer = QStringList(m_settings->value("Save/filename").toString());
	// ui->lineFilename->setCompleter(new QCompleter(m_lineFilename_completer));
	ui->comboFilename->completer()->setCaseSensitivity(Qt::CaseSensitive);
}

SettingsDock::~SettingsDock()
{
	close();
	delete ui;
}

// 69: the "..." did not fit in the button
void SettingsDock::refreshIcons()
{
	ui->buttonFolder->setText(QString());
	ui->buttonFolder->setIcon(icon69("folder"));
	ui->buttonFolder->setIconSize(QSize(18, 18));
	ui->buttonFolder->setMinimumWidth(34);
	ui->buttonFolder->setMaximumWidth(34);
	ui->buttonFolder->setToolTip(tr("Choose a save folder"));
}

void SettingsDock::changeEvent(QEvent *event)
{
	if (event->type() == QEvent::LanguageChange) {
		ui->retranslateUi(this);
	}
	if (event->type() == QEvent::LanguageChange || event->type() == QEvent::StyleChange) {
		QTimer::singleShot(0, this, &SettingsDock::refreshIcons);
	}

	QWidget::changeEvent(event);
}

void SettingsDock::chooseFolder()
{
	setFolder(QFileDialog::getExistingDirectory(this, tr("Choose a save folder"), ui->lineFolder->text()));
}

void SettingsDock::setFolder(const QString &folder)
{
	if (!folder.isEmpty()) {
		ui->lineFolder->setText(folder);
		updateCompleters();
		saveSettings();
	}
}

void SettingsDock::focusFolder()
{
	ui->lineFolder->setFocus(Qt::ShortcutFocusReason);
	ui->lineFolder->selectAll();
}

void SettingsDock::reset()
{
	// Reload filename history
	QFile f(m_profile->getPath() + "/filenamehistory.txt");
	QSet<QString> filenames;
	if (f.open(QFile::ReadOnly | QFile::Text)) {
		QString line;
		while (!(line = f.readLine()).isEmpty()) {
			QString l = line.trimmed();
			if (!l.isEmpty() && !filenames.contains(l)) {
				filenames.insert(l);
				ui->comboFilename->addItem(l);
			}
		}
		f.close();
	}

	// Update quick settings dock
	ui->lineFolder->setText(m_settings->value("Save/path_real").toString());
	ui->comboFilename->setCurrentText(m_settings->value("Save/filename_real").toString());

	// Save settings
	saveSettings();
}

void SettingsDock::save()
{
	QString folder = fixFilename("", ui->lineFolder->text());
	if (!QDir(folder).exists()) {
		QDir::root().mkpath(folder);
	}

	m_settings->setValue("Save/path_real", folder);
	m_settings->setValue("Save/filename_real", ui->comboFilename->currentText());
	saveSettings();
}

void SettingsDock::updateCompleters()
{
	if (ui->lineFolder->text() != m_settings->value("Save/path").toString()) {
		m_lineFolder_completer.append(ui->lineFolder->text());
		ui->lineFolder->setCompleter(new QCompleter(m_lineFolder_completer));
	}
	/*if (ui->labelFilename->text() != m_settings->value("Save/filename").toString()) {
		m_lineFilename_completer.append(ui->lineFilename->text());
		ui->lineFilename->setCompleter(new QCompleter(m_lineFilename_completer));
	}*/
}

void SettingsDock::saveSettings()
{
	// Filename combobox
	QString txt = ui->comboFilename->currentText();
	for (int i = ui->comboFilename->count() - 1; i >= 0; --i) {
		if (ui->comboFilename->itemText(i) == txt) {
			ui->comboFilename->removeItem(i);
		}
	}
	ui->comboFilename->insertItem(0, txt);
	ui->comboFilename->setCurrentIndex(0);
	QString message;
	Filename fn(ui->comboFilename->currentText());
	fn.isValid(m_profile, &message);
	ui->labelFilename->setText(message);

	// Save filename history
	QFile f(m_profile->getPath() + "/filenamehistory.txt");
	if (f.open(QFile::WriteOnly | QFile::Text | QFile::Truncate)) {
		for (int i = qMax(0, ui->comboFilename->count() - 50); i < ui->comboFilename->count(); ++i) {
			f.write(QString(ui->comboFilename->itemText(i) + "\n").toUtf8());
		}
		f.close();
	}

	// Update settings
	QString folder = fixFilename("", ui->lineFolder->text());
	m_settings->setValue("Save/path", folder);
	m_settings->setValue("Save/filename", ui->comboFilename->currentText());
	m_settings->sync();
	emit folderChanged(folder);
}
