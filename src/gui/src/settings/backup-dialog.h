#ifndef BACKUP_DIALOG_H
#define BACKUP_DIALOG_H

#include <QDialog>
#include <QHash>
#include <QStringList>


class QCheckBox;
class QPushButton;

// 69: what to save or to restore
class BackupDialog : public QDialog
{
	Q_OBJECT

	public:
		// Only "available" can be chosen, and "chosen" is checked
		BackupDialog(bool restore, const QStringList &available, const QStringList &chosen, QWidget *parent = nullptr);
		QStringList parts() const;

	private:
		QHash<QString, QCheckBox*> m_checks;
		QPushButton *m_ok;
};

#endif // BACKUP_DIALOG_H
