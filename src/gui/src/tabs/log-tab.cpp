#include "tabs/log-tab.h"
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QRegularExpression>
#include <QScrollBar>
#include <ui_log-tab.h>
#include "functions.h"
#include "helpers.h"
#include "logger.h"
#include "ui/ui-colors.h"
#include "utils/logging.h"


LogTab::LogTab(QWidget *parent)
	: QWidget(parent), ui(new Ui::LogTab)
{
	ui->setupUi(this);
	ui->labelLog->setLineWrapMode(QPlainTextEdit::WidgetWidth); // 69: long lines were cut on the left

	// Load already written log
	QFile logFile(Logger::getInstance().logFile());
	if (logFile.open(QFile::ReadOnly | QFile::Text)) {
		while (!logFile.atEnd()) {
			write(logFile.readLine());
		}
		logFile.close();
	}

	connect(&Logger::getInstance(), &Logger::newLog, this, &LogTab::write);
}

void LogTab::setCompact()
{
	ui->verticalLayout->setContentsMargins(6, 0, 2, 4);
	for (int i = 0; i < ui->layoutButtons->count(); ++i) {
		if (ui->layoutButtons->itemAt(i)->widget() != nullptr) {
			ui->layoutButtons->itemAt(i)->widget()->hide();
		}
	}
	ui->labelLog->setMaximumBlockCount(2000);
	QFont font = ui->labelLog->font();
	font.setPointSizeF(font.pointSizeF() * 0.9);
	ui->labelLog->setFont(font);
	ui->labelLog->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(ui->labelLog, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QMenu *menu = ui->labelLog->createStandardContextMenu();
		menu->setAttribute(Qt::WA_DeleteOnClose);
		menu->addSeparator();
		menu->addAction(menuIcon69("trash"), tr("Clear this panel"), ui->labelLog, &QPlainTextEdit::clear);
		menu->addAction(menuIcon69("file"), tr("Open the log file"), this, &LogTab::open);
		menu->addAction(menuIcon69("folder"), tr("Open the folder of the log"), this, &LogTab::openDir);
		menu->popup(ui->labelLog->mapToGlobal(pos));
	});
}

LogTab::~LogTab()
{
	close();
	delete ui;
}

void LogTab::write(const QString &msg)
{
	QScrollBar *bar = ui->labelLog->verticalScrollBar();
	const bool atEnd = bar->value() >= bar->maximum() - 2; // 69: stay there when an older line is read
	ui->labelLog->appendHtml(logToHtml(msg));
	if (atEnd) {
		bar->setValue(bar->maximum());
	}
}

void LogTab::clear()
{
	QFile logFile(Logger::getInstance().logFile());
	if (logFile.open(QFile::WriteOnly | QFile::Text)) {
		logFile.resize(0);
		logFile.close();
	}

	ui->labelLog->clear();
}

void LogTab::open()
{
	QDesktopServices::openUrl("file:///" + Logger::getInstance().logFile());
}

void LogTab::openDir()
{
	showInGraphicalShell(Logger::getInstance().logDirectory());
}

void LogTab::changeEvent(QEvent *event)
{
	// Automatically re-translate this tab on language change
	if (event->type() == QEvent::LanguageChange) {
		ui->retranslateUi(this);
	}

	QWidget::changeEvent(event);
}
