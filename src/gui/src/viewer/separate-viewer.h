#ifndef SEPARATE_VIEWER_H
#define SEPARATE_VIEWER_H

#include <QList>
#include <QSharedPointer>
#include <QWidget>
#include "shortcuts/shortcuts.h"


class DetailsPanel;
class DownloadQueue;
class Image;
class InlineViewer;
class Profile;
class QPushButton;
class SearchTab;

// 69: a window of its own for the viewer, with the details and the tags on the right
class SeparateViewer : public QWidget, public ShortcutHost
{
	Q_OBJECT

	public:
		SeparateViewer(Profile *profile, DownloadQueue *downloadQueue);
		void open(const QList<QSharedPointer<Image>> &images, const QSharedPointer<Image> &image, SearchTab *tab);
		InlineViewer *viewer() const;
		DetailsPanel *details() const;
		QStringList shortcutAreas(const ShortcutTrigger &trigger) override;
		bool canRunShortcut(const QString &id, const ShortcutTrigger &trigger) override;
		void runShortcut(const QString &id, const ShortcutTrigger &trigger) override;

	protected:
		bool eventFilter(QObject *object, QEvent *event) override;
		void closeEvent(QCloseEvent *event) override;

	private:
		void showDetails(bool visible);

		Profile *m_profile;
		QWidget *m_area;
		InlineViewer *m_viewer;
		DetailsPanel *m_details;
};

#endif // SEPARATE_VIEWER_H
