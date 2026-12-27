#include "settings/backup-dialog.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include "backup.h"


BackupDialog::BackupDialog(bool restore, const QStringList &available, const QStringList &chosen, QWidget *parent)
	: QDialog(parent)
{
	setWindowTitle(restore ? tr("Restore a backup") : tr("Make a backup"));
	auto *layout = new QVBoxLayout(this);
	layout->setSpacing(12);
	auto *title = new QLabel(restore ? tr("What do you want to take from this backup?") : tr("What do you want to put in the backup?"), this);
	title->setObjectName("panelTitle");
	layout->addWidget(title);

	const QHash<QString, QPair<QString, QString>> texts {
		{ "options", { tr("Options"), tr("Everything in the options window, also the destination and the name of the files") } },
		{ "layout", { tr("Layout"), tr("Size and place of the window and its panels, views and shape of the pictures") } },
		{ "shortcuts", { tr("Shortcuts"), tr("Keys, mouse buttons and wheel") } },
		{ "tabs", { tr("Open tabs"), tr("The searches in the list on the left") } },
		{ "sites", { tr("Sources and their options"), tr("The list of your sites and what you changed for them") } },
		{ "logins", { tr("Logins of the sites"), tr("User names, passwords and keys. Leave it out when you give the backup to somebody") } },
		{ "favorites", { tr("Favorites"), tr("Also what you kept for later") } },
		{ "liked", { tr("Liked and downloaded pictures"), tr("The hearts, the marks on downloaded pictures and the list which avoids doubles") } },
		{ "blacklist", { tr("Blacklist and ignored tags"), QString() } },
		{ "monitors", { tr("Monitors"), QString() } },
		{ "downloads", { tr("Lists of downloads"), tr("The groups and files which are not downloaded yet") } },
		{ "history", { tr("History"), tr("Searches, opened pictures and names of files") } },
		{ "themes", { tr("Themes"), tr("Only themes which are missing are added") } },
	};
	auto *grid = new QGridLayout();
	grid->setHorizontalSpacing(24);
	grid->setVerticalSpacing(8);
	const QStringList parts = backupParts();
	const int rows = (parts.count() + 1) / 2;
	for (int i = 0; i < parts.count(); ++i) {
		auto *check = new QCheckBox(texts.value(parts[i]).first, this);
		check->setToolTip(available.contains(parts[i]) ? texts.value(parts[i]).second : tr("Not in this backup"));
		check->setEnabled(available.contains(parts[i]));
		check->setChecked(available.contains(parts[i]) && chosen.contains(parts[i]));
		m_checks.insert(parts[i], check);
		grid->addWidget(check, i % rows, i / rows);
	}
	layout->addLayout(grid);

	auto *info = new QLabel(restore
		? tr("Grabber will close and start again. What you have now is first saved in \"%1\". Pictures on your disk are not touched.").arg(restoreSafetyFile())
		: tr("Pictures on your disk are not in the backup."), this);
	info->setObjectName("panelInfo");
	info->setWordWrap(true);
	layout->addWidget(info);

	auto *bottom = new QHBoxLayout();
	auto *all = new QPushButton(tr("All"), this);
	auto *none = new QPushButton(tr("None"), this);
	auto checkAll = [this](bool checked) {
		for (QCheckBox *check : qAsConst(m_checks)) {
			check->setChecked(checked && check->isEnabled());
		}
	};
	connect(all, &QPushButton::clicked, this, [checkAll]() { checkAll(true); });
	connect(none, &QPushButton::clicked, this, [checkAll]() { checkAll(false); });
	all->setAutoDefault(false);
	none->setAutoDefault(false);
	bottom->addWidget(all);
	bottom->addWidget(none);
	bottom->addStretch(1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
	m_ok = buttons->addButton(restore ? tr("Restore and restart") : tr("Save..."), QDialogButtonBox::AcceptRole);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	bottom->addWidget(buttons);
	layout->addLayout(bottom);

	auto update = [this]() {
		m_ok->setEnabled(!this->parts().isEmpty());
		m_ok->setDefault(m_ok->isEnabled());
	};
	for (QCheckBox *check : qAsConst(m_checks)) {
		connect(check, &QCheckBox::toggled, this, update);
	}
	update();
}

QStringList BackupDialog::parts() const
{
	QStringList chosen;
	for (const QString &part : backupParts()) {
		if (m_checks[part]->isChecked()) {
			chosen.append(part);
		}
	}
	return chosen;
}
