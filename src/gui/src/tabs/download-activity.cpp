#include "tabs/download-activity.h"
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImageReader>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent>
#include "downloader/download-queue.h"
#include "downloader/image-downloader.h"
#include "external/mp4-converter.h"
#include "extras69.h"
#include "functions.h"
#include "helpers.h"
#include "models/profile.h"
#include "models/site.h"
#include "ui/ui-colors.h"

enum ActivityRole { IdRole = Qt::UserRole, TitleRole, InfoRole2, StateRole, RatioRole, ThumbRole, BusyRole };


class ActivityDelegate : public QStyledItemDelegate
{
	public:
		using QStyledItemDelegate::QStyledItemDelegate;

		static QRect buttonRect(const QRect &row)
		{ return { row.right() - 44, row.center().y() - 15, 31, 31 }; }

		QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
		{
			Q_UNUSED(option)
			Q_UNUSED(index)
			return { 200, 70 };
		}

		void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
		{
			const UiColors &c = uiColors();
			const int state = index.data(StateRole).toInt();
			const bool hover = option.state.testFlag(QStyle::State_MouseOver);
			const QRectF row = QRectF(option.rect).adjusted(1, 3, -5, -3);
			const QColor green("#3fbf73"), red("#ff6b6b");

			painter->save();
			painter->setRenderHint(QPainter::Antialiasing);
			painter->setPen(Qt::NoPen);
			painter->setBrush(hover ? c.surf2 : c.surf);
			painter->drawRoundedRect(row, 14, 14);

			const QRectF pic(row.left() + 8, row.center().y() - 24, 48, 48);
			QPainterPath clip;
			clip.addRoundedRect(pic, 10, 10);
			const QPixmap thumb = index.data(ThumbRole).value<QPixmap>();
			painter->fillPath(clip, c.outline);
			if (!thumb.isNull()) {
				painter->save();
				painter->setClipPath(clip);
				painter->drawPixmap(pic.toRect(), thumb);
				painter->restore();
			} else {
				drawIcon69(*painter, "image", pic.adjusted(14, 14, -14, -14), c.dim2);
			}

			const qreal left = pic.right() + 12;
			const qreal right = row.right() - 56;
			QFont font = option.font;
			font.setPixelSize(13);
			font.setBold(true);
			painter->setFont(font);
			painter->setPen(c.text);
			painter->drawText(QRectF(left, row.top() + 9, right - left, 18), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(font).elidedText(index.data(TitleRole).toString(), Qt::ElideRight, int(right - left)));
			font.setPixelSize(12);
			font.setBold(false);
			painter->setFont(font);
			painter->setPen(state == DownloadActivity::Failed ? red : c.dim);
			painter->drawText(QRectF(left, row.top() + 28, right - left, 17), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(font).elidedText(index.data(InfoRole2).toString(), Qt::ElideMiddle, int(right - left)));

			if (index.data(BusyRole).toBool()) {
				const QRectF bar(left, row.bottom() - 13, right - left, 5);
				painter->setPen(Qt::NoPen);
				painter->setBrush(c.outline);
				painter->drawRoundedRect(bar, 2.5, 2.5);
				const double ratio = index.data(RatioRole).toDouble();
				if (ratio > 0) {
					painter->setBrush(c.accent);
					painter->drawRoundedRect(QRectF(bar.topLeft(), QSizeF(qMax(5.0, bar.width() * ratio), 5)), 2.5, 2.5);
				}
			}

			const QRectF button = buttonRect(option.rect);
			const bool action = hover && (state == DownloadActivity::Failed || state == DownloadActivity::Done || state == DownloadActivity::Exists);
			if (action || state == DownloadActivity::Failed) {
				painter->setPen(Qt::NoPen);
				painter->setBrush(c.tonal);
				painter->drawEllipse(button);
				drawIcon69(*painter, state == DownloadActivity::Failed ? "retry" : "folder", button.adjusted(7, 7, -7, -7), c.onTonal);
			} else if (state == DownloadActivity::Done || state == DownloadActivity::Exists) {
				drawIcon69(*painter, "check", button.adjusted(6, 6, -6, -6), state == DownloadActivity::Done ? green : c.dim);
			} else {
				drawIcon69(*painter, state == DownloadActivity::Running ? "download" : "clock", button.adjusted(6, 6, -6, -6), state == DownloadActivity::Running ? c.accent : c.dim2);
			}
			painter->restore();
		}
};


DownloadActivity::DownloadActivity(Profile *profile, DownloadQueue *queue, QWidget *parent)
	: QWidget(parent), m_profile(profile), m_queue(queue)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(8);

	auto *top = new QHBoxLayout();
	m_summary = new QLabel(this);
	m_summary->setObjectName("panelInfo");
	m_retry = new QPushButton(icon69("retry"), tr("Retry failed"), this);
	m_clear = new QPushButton(icon69("trash"), tr("Clear finished"), this);
	connect(m_retry, &QPushButton::clicked, this, &DownloadActivity::retryAll);
	connect(m_clear, &QPushButton::clicked, this, &DownloadActivity::clearFinished);
	top->addWidget(m_summary, 1);
	top->addWidget(m_retry);
	top->addWidget(m_clear);
	layout->addLayout(top);

	m_empty = new QLabel(tr("Nothing downloaded yet. Click the arrow on a picture, or select several pictures."), this);
	m_empty->setObjectName("panelInfo");
	m_empty->setAlignment(Qt::AlignCenter);
	layout->addWidget(m_empty, 1);

	m_list = new QListWidget(this);
	m_list->setObjectName("cardList");
	m_list->setItemDelegate(new ActivityDelegate(m_list));
	m_list->setMouseTracking(true);
	m_list->viewport()->setMouseTracking(true);
	m_list->setSelectionMode(QAbstractItemView::NoSelection);
	m_list->setFocusPolicy(Qt::TabFocus);
	m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_list->setUniformItemSizes(true);
	m_list->viewport()->installEventFilter(this);
	m_list->hide();
	layout->addWidget(m_list, 1);

	// Speeds and progress are refreshed twice per second, whatever the number of files
	m_timer = new QTimer(this);
	m_timer->setInterval(500);
	connect(m_timer, &QTimer::timeout, this, [this]() {
		for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
			Entry &entry = it.value();
			if (entry.state == Running) {
				const double seconds = entry.timer.restart() / 1000.0;
				if (seconds > 0) {
					const double now = (entry.current - entry.lastBytes) / seconds;
					entry.speed = entry.speed <= 0 ? now : entry.speed * 0.6 + now * 0.4;
				}
				entry.lastBytes = entry.current;
				updateItem(it.key());
			}
		}
		updateSummary();
		if (activeCount() == 0) {
			m_timer->stop();
		}
	});

	connect(queue, &DownloadQueue::added, this, &DownloadActivity::added);
	Mp4Converter *converter = Mp4Converter::instance();
	connect(converter, &Mp4Converter::added, this, &DownloadActivity::updateSummary);
	connect(converter, &Mp4Converter::progress, this, [this](const QString &path, int percent) { conversion(path, percent, QString(), QString()); });
	connect(converter, &Mp4Converter::finished, this, [this](const QString &path, const Mp4Converter::Result &result) { conversion(path, -1, result.ok ? result.path : QString(), result.ok ? QString() : result.error); });
	connect(queue, &DownloadQueue::started, this, [this](ImageDownloader *downloader) {
		for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
			if (it->downloader == downloader && it->state == Waiting) {
				it->state = Running;
				it->timer.start();
				updateItem(it.key());
				break;
			}
		}
	});
	updateSummary();
}

int DownloadActivity::activeCount() const
{
	int count = 0;
	for (const Entry &entry : m_entries) {
		count += entry.state == Waiting || entry.state == Running ? 1 : 0;
	}
	return count;
}

void DownloadActivity::added(ImageDownloader *downloader)
{
	const int id = m_nextId++;
	Entry entry;
	entry.image = downloader->image();
	entry.downloader = downloader;
	entry.item = new QListWidgetItem();
	entry.item->setData(IdRole, id);
	m_list->insertItem(0, entry.item);
	m_entries.insert(id, entry);

	connect(downloader, &ImageDownloader::downloadProgress, this, [this, id](const QSharedPointer<Image> &, qint64 current, qint64 total) {
		auto it = m_entries.find(id);
		if (it != m_entries.end()) {
			it->current = current;
			it->total = total;
		}
	});
	connect(downloader, &ImageDownloader::saved, this, [this, id](const QSharedPointer<Image> &, const QList<ImageSaveResult> &results) { finished(id, results); });

	m_empty->hide();
	m_list->show();
	updateItem(id);
	updateSummary();
	m_timer->start();
	trim();
}

void DownloadActivity::finished(int id, const QList<ImageSaveResult> &results)
{
	auto it = m_entries.find(id);
	if (it == m_entries.end()) {
		return;
	}
	Entry &entry = it.value();
	entry.state = Failed;
	entry.error = tr("Failed");
	entry.missesDetails = entry.downloader != nullptr && entry.downloader->missesDetails();
	for (const ImageSaveResult &result : results) {
		switch (result.result)
		{
			case Image::SaveResult::Saved:
			case Image::SaveResult::Copied:
			case Image::SaveResult::Moved:
			case Image::SaveResult::Shortcut:
			case Image::SaveResult::Linked:
				entry.state = Done;
				entry.path = result.path;
				break;
			case Image::SaveResult::AlreadyExistsMd5:
			case Image::SaveResult::AlreadyExistsDisk:
			case Image::SaveResult::AlreadyExistsDeletedMd5:
				if (entry.state != Done) {
					entry.state = Exists;
					entry.path = result.path;
				}
				break;
			case Image::SaveResult::NotFound: entry.error = tr("The site says this file does not exist"); break;
			case Image::SaveResult::NetworkError: entry.error = tr("Network error"); break;
			case Image::SaveResult::DetailsLoadError: entry.error = tr("The details of the picture could not be loaded"); break;
			case Image::SaveResult::Blacklisted: entry.error = tr("Blacklisted"); break;
			case Image::SaveResult::Error: entry.error = tr("The file could not be written, check the destination folder"); break;
			default: break;
		}
	}
	if (entry.total <= 0) {
		entry.total = entry.state == Done ? QFileInfo(entry.path).size() : 0;
	}
	if (entry.state == Done && Mp4Converter::instance()->isWaiting(entry.path)) {
		entry.converting = 0;
	}
	if (entry.state == Done || entry.state == Exists) {
		Extras69::get(m_profile)->addDownloaded(entry.image);
	}
	updateItem(id);
	updateSummary();

	// Pictures of a list have no small version yet: make one from the file
	if (!entry.path.isEmpty() && !entry.image->isVideo() && entry.item->data(ThumbRole).isNull()) {
		const QString path = entry.path;
		const int size = qRound(48 * devicePixelRatioF());
		auto *watcher = new QFutureWatcher<QImage>(this);
		connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, id]() {
			const QImage image = watcher->result();
			watcher->deleteLater();
			if (!image.isNull() && m_entries.contains(id)) {
				m_entries[id].item->setData(ThumbRole, QPixmap::fromImage(image));
			}
		});
		watcher->setFuture(QtConcurrent::run([path, size]() {
			QImageReader reader(path);
			const QSize full = reader.size();
			if (full.isValid()) {
				reader.setScaledSize(full.scaled(size, size, Qt::KeepAspectRatioByExpanding));
			}
			const QImage image = reader.read();
			return image.isNull() ? image : image.copy((image.width() - size) / 2, (image.height() - size) / 4, size, size);
		}));
	}
}

void DownloadActivity::updateItem(int id)
{
	const Entry &entry = m_entries[id];
	const QString tags = QString(entry.image->tagsString().mid(0, 12).join(' ')).replace('_', ' ');
	QString title = entry.image->name();
	if (title.isEmpty()) {
		title = (entry.image->id() != 0 ? QStringLiteral("#%1  ").arg(entry.image->id()) : QString()) + tags;
	}

	QString info;
	double ratio = entry.total > 0 ? qBound(0.0, double(entry.current) / entry.total, 1.0) : 0.0;
	switch (entry.state)
	{
		case Waiting: info = tr("Waiting"); break;
		case Running:
			info = entry.total > 0 ? tr("%1 of %2").arg(formatFilesize(entry.current), formatFilesize(entry.total)) : (entry.current > 0 ? formatFilesize(entry.current) : tr("Starting..."));
			if (entry.speed > 0) {
				info += QStringLiteral("  ·  ") + tr("%1/s").arg(formatFilesize(entry.speed));
			}
			break;
		case Done:
			if (entry.converting >= 0) {
				info = (entry.converting > 0 ? tr("Converting to MP4: %1 %").arg(entry.converting) : tr("Waits to be converted to MP4")) + "  ·  " + entry.path;
				ratio = entry.converting / 100.0;
				break;
			}
			info = (entry.note.isEmpty() ? QString() : entry.note + "  ·  ") + (entry.total > 0 ? formatFilesize(entry.total) + "  ·  " : QString()) + (entry.missesDetails ? tr("Saved without its artist, the site did not give the details") + "  ·  " : QString()) + entry.path; break;
		case Exists: info = tr("Already downloaded") + (entry.path.isEmpty() ? QString() : "  ·  " + entry.path); break;
		case Failed: info = entry.error; break;
	}
	entry.item->setData(TitleRole, title);
	entry.item->setData(InfoRole2, info);
	entry.item->setData(StateRole, static_cast<int>(entry.state));
	entry.item->setData(RatioRole, ratio);
	entry.item->setData(BusyRole, entry.state == Running || entry.state == Waiting || entry.converting >= 0);
	if (entry.item->data(ThumbRole).isNull()) {
		const QPixmap preview = static_cast<const Image*>(entry.image.data())->previewImage();
		if (!preview.isNull()) {
			const int size = qRound(48 * devicePixelRatioF());
			const QPixmap scaled = preview.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
			entry.item->setData(ThumbRole, scaled.copy((scaled.width() - size) / 2, (scaled.height() - size) / 4, size, size));
		}
	}
}

// A file becomes a MP4 file
void DownloadActivity::conversion(const QString &path, int percent, const QString &newPath, const QString &error)
{
	const QFileInfo file(path);
	for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
		if (it->path.isEmpty() || QFileInfo(it->path) != file) {
			continue;
		}
		it->converting = percent;
		if (percent < 0) {
			it->note = error.isEmpty() ? QString() : tr("Original kept: %1").arg(error);
			if (error.isEmpty() && !newPath.isEmpty()) {
				it->path = newPath;
				it->total = QFileInfo(newPath).size();
				Extras69::get(m_profile)->addDownloaded(it->image);
			}
		}
		updateItem(it.key());
	}
	m_converting = qMax(0, percent);
	if (percent < 0) {
		if (error.isEmpty() && !newPath.isEmpty()) {
			m_converted++;
		} else if (!error.isEmpty()) {
			m_notConverted++;
			if (m_conversionErrors.count() < 20) {
				m_conversionErrors.append(QStringLiteral("%1: %2").arg(file.fileName(), error));
			}
		}
	}
	updateSummary();
}

void DownloadActivity::updateSummary()
{
	int active = 0, done = 0, failedCount = 0;
	double speed = 0;
	for (const Entry &entry : qAsConst(m_entries)) {
		active += entry.state == Waiting || entry.state == Running ? 1 : 0;
		done += entry.state == Done || entry.state == Exists ? 1 : 0;
		failedCount += entry.state == Failed ? 1 : 0;
		speed += entry.state == Running ? entry.speed : 0;
	}
	QStringList parts;
	if (active > 0) {
		parts.append(tr("%n to do", "", active));
	}
	if (!m_entries.isEmpty()) {
		parts.append(tr("%n done", "", done));
	}
	if (failedCount > 0) {
		parts.append(tr("%n failed", "", failedCount));
	}
	if (speed > 0) {
		parts.append(tr("%1/s").arg(formatFilesize(speed)));
	}
	const int conversions = Mp4Converter::instance()->count();
	if (conversions > 0) {
		parts.append(tr("%n to convert to MP4", "", conversions) + (m_converting > 0 ? QStringLiteral(" (%1%)").arg(m_converting) : QString()));
	}
	if (m_converted > 0) {
		parts.append(tr("%n converted to MP4", "", m_converted));
	}
	if (m_notConverted > 0) {
		parts.append((m_notConverted == 1 ? tr("1 original kept") : tr("%1 originals kept").arg(m_notConverted)));
	}
	m_summary->setText(parts.join(QStringLiteral("   ·   ")));
	m_summary->setToolTip(m_conversionErrors.join('\n'));
	m_retry->setVisible(failedCount > 0);
	m_clear->setVisible(done + failedCount + m_converted + m_notConverted > 0);
	emit activeChanged(active);
}

void DownloadActivity::retry(int id)
{
	auto it = m_entries.find(id);
	if (it == m_entries.end() || it->state != Failed) {
		return;
	}
	const auto image = it->image;
	delete it->item;
	m_entries.erase(it);

	QSettings *settings = m_profile->getSettings();
	m_queue->add(DownloadQueue::Manual, new ImageDownloader(m_profile, image, settings->value("Save/filename").toString(), settings->value("Save/path").toString(), 1, true, true, m_queue));
}

void DownloadActivity::retryAll()
{
	QList<int> ids;
	for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
		if (it->state == Failed) {
			ids.append(it.key());
		}
	}
	for (int id : qAsConst(ids)) {
		retry(id);
	}
}

void DownloadActivity::clearFinished()
{
	for (auto it = m_entries.begin(); it != m_entries.end();) {
		if (it->state == Done || it->state == Exists || it->state == Failed) {
			delete it->item;
			it = m_entries.erase(it);
		} else {
			++it;
		}
	}
	m_converted = m_notConverted = 0;
	m_conversionErrors.clear();
	m_list->setVisible(!m_entries.isEmpty());
	m_empty->setVisible(m_entries.isEmpty());
	updateSummary();
}

// The list stays usable after thousands of files
void DownloadActivity::trim()
{
	for (int row = m_list->count() - 1; row > 0 && m_list->count() > 600; --row) {
		const int id = m_list->item(row)->data(IdRole).toInt();
		const State state = m_entries[id].state;
		if (state == Done || state == Exists) {
			delete m_list->takeItem(row);
			m_entries.remove(id);
		}
	}
}

bool DownloadActivity::eventFilter(QObject *object, QEvent *event)
{
	if (object == m_list->viewport() && (event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::MouseButtonDblClick)) {
		auto *mouse = static_cast<QMouseEvent*>(event);
		QListWidgetItem *item = m_list->itemAt(mouse->pos());
		if (item == nullptr) {
			return false;
		}
		const int id = item->data(IdRole).toInt();
		const Entry &entry = m_entries[id];
		const bool onButton = ActivityDelegate::buttonRect(m_list->visualItemRect(item)).contains(mouse->pos());
		if (event->type() == QEvent::MouseButtonDblClick) {
			if (!onButton) {
				emit openImage(entry.image);
			}
			return true;
		}
		if (mouse->button() == Qt::LeftButton && onButton) {
			if (entry.state == Failed) {
				retry(id);
			} else if (!entry.path.isEmpty()) {
				showInGraphicalShell(entry.path);
			}
			return true;
		}
		if (mouse->button() == Qt::RightButton) {
			const auto image = entry.image;
			const QString path = entry.path;
			QMenu menu(this);
			menu.addAction(menuIcon69("image"), tr("Open the picture"), this, [this, image]() { emit openImage(image); });
			if (!path.isEmpty()) {
				menu.addAction(menuIcon69("folder"), tr("Show in its folder"), this, [path]() { showInGraphicalShell(path); });
			}
			if (!path.isEmpty() && entry.converting < 0 && !path.endsWith(QLatin1String(".mp4"), Qt::CaseInsensitive) && Mp4Converter::isMoving(path)) {
				menu.addAction(menuIcon69("play"), tr("Convert to MP4"), this, [path, image]() { Mp4Converter::instance()->add({ path, image->md5(), {}, nullptr }); });
			}
			if (entry.state == Failed) {
				menu.addAction(menuIcon69("retry"), tr("Retry"), this, [this, id]() { retry(id); });
			}
			menu.exec(QCursor::pos());
			return true;
		}
	}
	return QWidget::eventFilter(object, event);
}
