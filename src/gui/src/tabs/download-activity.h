#ifndef DOWNLOAD_ACTIVITY_H
#define DOWNLOAD_ACTIVITY_H

#include <QList>
#include <QSharedPointer>
#include <QString>
#include <QWidget>
#include "models/image.h"


class DownloadStore;
class QAbstractItemView;
class QLabel;
class QListView;
class QMenu;
class QProgressBar;
class QPushButton;
class QSettings;
class QSortFilterProxyModel;
class QTreeView;

// 69: shows the downloads in one of several ways, like the Windows Explorer. Each place remembers its own way.
class DownloadActivity : public QWidget
{
	Q_OBJECT

	public:
		enum Mode { Cards, Details, List, Tiles, MediumIcons, LargeIcons };
		DownloadActivity(QSettings *settings, DownloadStore *store, const QString &place, bool compact, QWidget *parent = nullptr);

	signals:
		void openImage(const QSharedPointer<Image> &img);

	protected:
		bool eventFilter(QObject *object, QEvent *event) override;
		void changeEvent(QEvent *event) override;

	private:
		void setMode(Mode mode);
		void updateSummary();
		void updateIcons();
		void contextMenu(const QPoint &global);
		QList<int> selected() const;
		QAbstractItemView *view() const;

		QSettings *m_settings;
		DownloadStore *m_store;
		QString m_place;
		bool m_compact;
		Mode m_mode = Cards;
		QSortFilterProxyModel *m_proxy;
		QListView *m_list;
		QTreeView *m_details;
		QLabel *m_summary, *m_empty;
		QProgressBar *m_total;
		QPushButton *m_retry, *m_clear, *m_view;
};

#endif // DOWNLOAD_ACTIVITY_H
