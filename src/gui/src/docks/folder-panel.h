#ifndef FOLDER_PANEL_H
#define FOLDER_PANEL_H

#include <QString>
#include <QStringList>
#include <QWidget>


class FolderTree;
class QPushButton;
class QSettings;
class QTimer;
class QTreeWidgetItem;

// 69: the folders of the computer as a tree, a click chooses where the pictures go.
// Folders are read in the background, so a slow (network) drive never blocks the program, and nothing stays open:
// the folders can still be renamed, moved and deleted in the Explorer.
class FolderPanel : public QWidget
{
	Q_OBJECT

	public:
		explicit FolderPanel(QSettings *settings, QWidget *parent = nullptr);
		QWidget *header() const; // title bar of the panel: it can be moved with it

	public slots:
		void setCurrent(const QString &folder); // the destination was changed somewhere else
		void refresh();
		void focusTree();
		void folderUsed(); // something was saved, the destination can be new

	signals:
		void folderChosen(const QString &folder);
		void closeAsked();

	protected:
		bool eventFilter(QObject *object, QEvent *event) override;
		void changeEvent(QEvent *event) override;
		void showEvent(QShowEvent *event) override;

	private:
		enum Role { PathRole = Qt::UserRole, LoadedRole, KindRole, LookRole };
		enum Kind { Section, Folder, Drive, Shortcut };

		QTreeWidgetItem *addItem(QTreeWidgetItem *parent, int index, const QString &path, const QString &text, Kind kind);
		void fillShortcuts();
		void fillDrives();
		void load(QTreeWidgetItem *item);
		void loaded(QTreeWidgetItem *item, const QStringList &names, bool exists);
		void reveal();
		void choose(QTreeWidgetItem *item);
		void menu(const QPoint &pos);
		void createFolder(QTreeWidgetItem *item);
		void togglePin(const QString &folder);
		void updateMarks();
		void updateIcons();
		void updateLook(QTreeWidgetItem *item);
		QTreeWidgetItem *itemOf(const QString &path) const; // in the tree of the drives
		static bool same(const QString &a, const QString &b);

		QSettings *m_settings;
		QWidget *m_header;
		FolderTree *m_tree;
		QTimer *m_revealTimer;
		QPushButton *m_new, *m_pin, *m_refresh;
		QTreeWidgetItem *m_pinned, *m_recent, *m_computer;
		QString m_current;
		QString m_wanted; // to be shown in the tree
		QString m_readAgain; // folder which was already read again for m_wanted
		bool m_ready = false;
};

#endif // FOLDER_PANEL_H
