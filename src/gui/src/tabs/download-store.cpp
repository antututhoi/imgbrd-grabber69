#include "tabs/download-store.h"
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImageReader>
#include <QSettings>
#include <QTimer>
#include <QtConcurrent>
#include "external/picture-converter.h"
#include "downloader/download-queue.h"
#include "downloader/image-downloader.h"
#include "extras69.h"
#include "functions.h"
#include "models/profile.h"
#include "models/site.h"
#include "ui/ui-colors.h"

static const int THUMB = 192; // the longest side, for the large icons
static const QString DOT = QStringLiteral("  ·  ");


DownloadStore *DownloadStore::of(Profile *profile, DownloadQueue *queue)
{
	auto *store = queue->findChild<DownloadStore*>(QString(), Qt::FindDirectChildrenOnly);
	return store != nullptr ? store : new DownloadStore(profile, queue);
}

DownloadStore::DownloadStore(Profile *profile, DownloadQueue *queue)
	: QAbstractTableModel(queue), m_profile(profile), m_queue(queue)
{
	// Speeds and progress are refreshed twice per second, whatever the number of files
	m_timer = new QTimer(this);
	m_timer->setInterval(500);
	connect(m_timer, &QTimer::timeout, this, [this]() {
		for (Entry &entry : m_entries) {
			if (entry.state == Running) {
				const double seconds = entry.timer.restart() / 1000.0;
				if (seconds > 0) {
					const double now = (entry.current - entry.lastBytes) / seconds;
					entry.speed = entry.speed <= 0 ? now : entry.speed * 0.6 + now * 0.4;
				}
				entry.lastBytes = entry.current;
				changed(entry.id);
			}
		}
		updateSummary();
		if (m_active == 0) {
			m_timer->stop();
		}
	});

	connect(queue, &DownloadQueue::added, this, &DownloadStore::added);
	connect(queue, &DownloadQueue::started, this, [this](ImageDownloader *downloader) {
		for (Entry &entry : m_entries) {
			if (entry.downloader == downloader && entry.state == Waiting) {
				entry.state = Running;
				entry.timer.start();
				changed(entry.id);
				break;
			}
		}
	});
	Mp4Converter *converter = Mp4Converter::instance();
	connect(converter, &Mp4Converter::added, this, &DownloadStore::updateSummary);
	connect(converter, &Mp4Converter::progress, this, [this](const QString &path, int percent) { conversion(path, percent, {}); });
	connect(converter, &Mp4Converter::finished, this, [this](const QString &path, const Mp4Converter::Result &result) { conversion(path, -1, result); });
}


int DownloadStore::rowCount(const QModelIndex &parent) const
{ return parent.isValid() ? 0 : int(m_entries.count()); }
int DownloadStore::columnCount(const QModelIndex &parent) const
{ return parent.isValid() ? 0 : ColumnCount; }

int DownloadStore::rowOf(int id) const
{
	for (int i = 0; i < m_entries.count(); ++i) {
		if (m_entries[i].id == id) {
			return i;
		}
	}
	return -1;
}
DownloadStore::Entry *DownloadStore::entryOf(int id)
{
	const int row = rowOf(id);
	return row < 0 ? nullptr : &m_entries[row];
}
const DownloadStore::Entry *DownloadStore::entryOf(int id) const
{
	const int row = rowOf(id);
	return row < 0 ? nullptr : &m_entries[row];
}

QSharedPointer<Image> DownloadStore::image(int id) const
{
	const Entry *entry = entryOf(id);
	return entry == nullptr ? QSharedPointer<Image>() : entry->image;
}
QString DownloadStore::path(int id) const
{
	const Entry *entry = entryOf(id);
	return entry == nullptr ? QString() : entry->path;
}
DownloadStore::State DownloadStore::state(int id) const
{
	const Entry *entry = entryOf(id);
	return entry == nullptr ? Failed : entry->state;
}
bool DownloadStore::canConvert(int id) const
{
	const Entry *entry = entryOf(id);
	return entry != nullptr && !entry->path.isEmpty() && entry->converting < 0 && (Mp4Converter::isMoving(entry->path) || PictureConverter::hasWork(entry->path, PictureConverter::Options::read(m_profile->getSettings())));
}


QString DownloadStore::text(const Mp4Converter::FileInfo &info)
{
	static const QHash<QString, QString> codecs { { "av1", "AV1" }, { "hevc", "H.265" }, { "h264", "H.264" }, { "vp8", "VP8" }, { "vp9", "VP9" } };
	QStringList parts;
	if (!info.type.isEmpty()) {
		parts.append((info.type == QLatin1String("webp") ? QStringLiteral("WebP") : info.type.toUpper()) + (info.codec.isEmpty() || info.type == QLatin1String("gif") ? QString() : " " + codecs.value(info.codec, info.codec.toUpper())));
	}
	if (info.width > 0 && info.height > 0) {
		parts.append(QStringLiteral("%1 × %2").arg(info.width).arg(info.height));
	}
	if (info.size > 0) {
		parts.append(formatFilesize(info.size));
	}
	return parts.join(DOT);
}

QString DownloadStore::afterText(const Entry &entry) const
{
	if (entry.after.type.isEmpty()) {
		return QString();
	}
	QString result = text(entry.after);
	if (entry.before.size > 0 && entry.after.size > 0) {
		const int percent = qRound((double(entry.after.size) / entry.before.size - 1) * 100);
		if (percent != 0) {
			result += DOT + (percent < 0 ? QStringLiteral("−%1 %").arg(-percent) : QStringLiteral("+%1 %").arg(percent));
		}
	}
	return result;
}

QString DownloadStore::status(const Entry &entry) const
{
	switch (entry.state)
	{
		case Waiting: return tr("Waiting");
		case Running: return entry.total > 0 ? QStringLiteral("%1 %").arg(int(qBound(0.0, double(entry.current) / entry.total, 1.0) * 100)) : tr("Starting...");
		case Done: return entry.converting < 0 ? tr("Done") : (entry.converting > 0 ? tr("MP4 %1 %").arg(entry.converting) : tr("Waits for MP4"));
		case Exists: return tr("Already there");
		case Failed: return tr("Failed");
	}
	return QString();
}

QString DownloadStore::info(const Entry &entry) const
{
	switch (entry.state)
	{
		case Waiting:
			return tr("Waiting");
		case Running: {
			QString info = entry.total > 0 ? tr("%1 of %2").arg(formatFilesize(entry.current), formatFilesize(entry.total)) : (entry.current > 0 ? formatFilesize(entry.current) : tr("Starting..."));
			return entry.speed > 0 ? info + DOT + tr("%1/s").arg(formatFilesize(entry.speed)) : info;
		}
		case Done: {
			QStringList parts;
			if (entry.converting >= 0) {
				parts.append(entry.converting > 0 ? tr("Converting to MP4: %1 %").arg(entry.converting) : tr("Waits to be converted to MP4"));
			}
			if (!entry.note.isEmpty()) {
				parts.append(entry.note);
			}
			if (entry.missesDetails) {
				parts.append(tr("Saved without its artist, the site did not give the details"));
			}
			parts.append(text(entry.before));
			return parts.join(DOT);
		}
		case Exists:
			return tr("Already downloaded") + (entry.path.isEmpty() ? QString() : DOT + QDir::toNativeSeparators(entry.path));
		case Failed:
			return entry.error;
	}
	return QString();
}

QVariant DownloadStore::data(const QModelIndex &index, int role) const
{
	if (!index.isValid() || index.row() >= m_entries.count()) {
		return QVariant();
	}
	const Entry &entry = m_entries[index.row()];
	const QString file = !entry.path.isEmpty() ? QFileInfo(entry.path).fileName() : QString();
	switch (role)
	{
		case IdRole: return entry.id;
		case StateRole: return static_cast<int>(entry.state);
		case ThumbRole: return entry.thumb;
		case InfoRole: return info(entry);
		case BeforeRole: return text(entry.before);
		case AfterRole: return afterText(entry) + (entry.steps.isEmpty() ? QString() : DOT + entry.steps.join(", "));
		case StatusRole: return status(entry);
		case BusyRole: return entry.state == Waiting || entry.state == Running || entry.converting >= 0;
		case RatioRole: return entry.converting >= 0 ? entry.converting / 100.0 : (entry.total > 0 ? qBound(0.0, double(entry.current) / entry.total, 1.0) : 0.0);
		case TitleRole: {
			QString title = entry.image->name();
			if (title.isEmpty()) {
				title = (entry.image->id() != 0 ? QStringLiteral("#%1  ").arg(entry.image->id()) : QString()) + QString(entry.image->tagsString().mid(0, 12).join(' ')).replace('_', ' ');
			}
			return title;
		}
		case FileRole:
			return !file.isEmpty() ? file : data(index, TitleRole);
		case Qt::ToolTipRole: {
			QStringList lines { data(index, TitleRole).toString() };
			if (!entry.before.type.isEmpty()) {
				lines.append(tr("Original: %1").arg(text(entry.before)));
			}
			if (!entry.after.type.isEmpty()) {
				lines.append(tr("Now: %1").arg(afterText(entry)));
			}
			if (!entry.steps.isEmpty()) {
				lines.append(tr("Done: %1").arg(entry.steps.join(", ")));
			}
			if (!entry.note.isEmpty() || entry.state == Failed) {
				lines.append(entry.state == Failed ? entry.error : entry.note);
			}
			if (!entry.path.isEmpty()) {
				lines.append(QDir::toNativeSeparators(entry.path));
			}
			return lines.join('\n');
		}
		case Qt::DisplayRole:
			switch (index.column())
			{
				case NameColumn: return data(index, FileRole);
				case StatusColumn: return status(entry);
				case BeforeColumn: return text(entry.before);
				case AfterColumn: return afterText(entry);
				case DoneColumn: return entry.state == Failed ? entry.error : (entry.steps.isEmpty() ? entry.note : entry.steps.join(", "));
				case SiteColumn: return entry.image->parentSite() != nullptr ? entry.image->parentSite()->name() : QString();
				case FolderColumn: return entry.path.isEmpty() ? QString() : QDir::toNativeSeparators(QFileInfo(entry.path).path());
				case TimeColumn: return entry.time.time().toString("HH:mm:ss");
			}
			break;
		case SortRole:
			switch (index.column())
			{
				case StatusColumn: return static_cast<int>(entry.state);
				case BeforeColumn: return entry.before.size;
				case AfterColumn: return entry.after.size;
				case TimeColumn: return entry.time;
				default: return data(index, Qt::DisplayRole).toString().toLower();
			}
	}
	return QVariant();
}

QVariant DownloadStore::headerData(int section, Qt::Orientation orientation, int role) const
{
	if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
		return QVariant();
	}
	const QStringList names { tr("Name"), tr("Status"), tr("Original"), tr("Now"), tr("What was done"), tr("Site"), tr("Folder"), tr("Time") };
	return names.value(section);
}


int DownloadStore::activeCount() const
{ return m_active; }

double DownloadStore::totalRatio() const
{
	double done = 0;
	int count = 0;
	bool busy = Mp4Converter::instance()->count() > 0;
	for (const Entry &entry : m_entries) {
		if (!entry.inBatch) {
			continue;
		}
		count++;
		if (entry.state == Waiting || entry.state == Running) {
			busy = true;
			done += entry.total > 0 ? qBound(0.0, double(entry.current) / entry.total, 1.0) : 0;
		} else {
			done += entry.converting >= 0 ? 0.5 + entry.converting / 200.0 : 1;
		}
	}
	if (!busy) {
		return -1;
	}
	const int conversions = Mp4Converter::instance()->count(); // only a folder
	return count > 0 ? done / count : (m_batchDone + m_converting / 100.0) / qMax(1, m_batchDone + conversions);
}

int DownloadStore::failedCount() const
{
	int count = 0;
	for (const Entry &entry : m_entries) {
		count += entry.state == Failed ? 1 : 0;
	}
	return count;
}

bool DownloadStore::hasFinished() const
{ return m_entries.count() > m_active || m_converted + m_notConverted > 0; }

QString DownloadStore::problems() const
{ return m_conversionErrors.join('\n'); }

QString DownloadStore::summary() const
{
	int done = 0;
	double speed = 0;
	for (const Entry &entry : m_entries) {
		done += entry.state == Done || entry.state == Exists ? 1 : 0;
		speed += entry.state == Running ? entry.speed : 0;
	}
	const int failed = failedCount(), conversions = Mp4Converter::instance()->count();
	QStringList parts;
	if (m_active > 0) {
		parts.append(tr("%1 to do").arg(m_active));
	}
	if (!m_entries.isEmpty()) {
		parts.append(tr("%1 done").arg(done));
	}
	if (failed > 0) {
		parts.append(tr("%1 failed").arg(failed));
	}
	if (speed > 0) {
		parts.append(tr("%1/s").arg(formatFilesize(speed)));
	}
	if (conversions > 0) {
		parts.append(tr("%1 to convert").arg(conversions) + (m_converting > 0 ? QStringLiteral(" (%1 %)").arg(m_converting) : QString()));
	}
	if (m_converted > 0) {
		parts.append(tr("%1 converted").arg(m_converted));
	}
	if (m_notConverted > 0) {
		parts.append(m_notConverted == 1 ? tr("1 original kept") : tr("%1 originals kept").arg(m_notConverted));
	}
	return parts.join(DOT);
}

void DownloadStore::updateSummary()
{
	int active = 0;
	for (const Entry &entry : m_entries) {
		active += entry.state == Waiting || entry.state == Running ? 1 : 0;
	}
	m_active = active;
	if (active == 0 && Mp4Converter::instance()->count() == 0) {
		m_batchDone = 0;
		for (Entry &entry : m_entries) {
			entry.inBatch = false; // the next progress bar starts at zero
		}
	}
	emit summaryChanged();
	emit activeChanged(active);
}

void DownloadStore::changed(int id)
{
	const int row = rowOf(id);
	if (row >= 0) {
		updateThumb(m_entries[row]);
		emit dataChanged(index(row, 0), index(row, ColumnCount - 1));
	}
}

void DownloadStore::updateThumb(Entry &entry)
{
	if (entry.thumb.isNull()) {
		const QPixmap preview = static_cast<const Image*>(entry.image.data())->previewImage();
		if (!preview.isNull()) {
			entry.thumb = preview.width() > THUMB || preview.height() > THUMB ? preview.scaled(THUMB, THUMB, Qt::KeepAspectRatio, Qt::SmoothTransformation) : preview;
		}
	}
}

void DownloadStore::added(ImageDownloader *downloader)
{
	const int id = m_nextId++;
	Entry entry;
	entry.id = id;
	entry.image = downloader->image();
	entry.downloader = downloader;
	entry.time = QDateTime::currentDateTime();
	entry.before.type = entry.image->extension().toLower();
	const QSize size = entry.image->size();
	entry.before.width = size.width();
	entry.before.height = size.height();
	entry.before.size = entry.image->fileSize();
	updateThumb(entry);
	beginInsertRows(QModelIndex(), 0, 0);
	m_entries.prepend(entry);
	endInsertRows();

	connect(downloader, &ImageDownloader::downloadProgress, this, [this, id](const QSharedPointer<Image> &, qint64 current, qint64 total) {
		Entry *entry = entryOf(id);
		if (entry != nullptr) {
			entry->current = current;
			entry->total = total;
		}
	});
	connect(downloader, &ImageDownloader::saved, this, [this, id](const QSharedPointer<Image> &, const QList<ImageSaveResult> &results) { finished(id, results); });

	updateSummary();
	m_timer->start();
	trim();
}

void DownloadStore::finished(int id, const QList<ImageSaveResult> &results)
{
	Entry *found = entryOf(id);
	if (found == nullptr) {
		return;
	}
	Entry &entry = *found;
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
	// The site can say something else than what really came
	entry.before.type = entry.image->extension().toLower();
	const QSize size = entry.image->size();
	if (size.width() > 0) {
		entry.before.width = size.width();
		entry.before.height = size.height();
	}
	if (entry.state == Done && entry.current > 0) {
		entry.before.size = entry.current;
	}
	if (entry.state == Done && Mp4Converter::instance()->isWaiting(entry.path)) {
		entry.converting = 0;
	}
	const bool saved = entry.state == Done || entry.state == Exists;
	const QString path = entry.path;
	if (saved) {
		Extras69::get(m_profile)->addDownloaded(entry.image);
	}
	changed(id);
	updateSummary();
	if (saved && !path.isEmpty()) {
		readFile(id);
		emit fileSaved(path);
	}
}

// What is really on the disk: the program can change the type and the size of pictures too
void DownloadStore::readFile(int id)
{
	struct Result { Mp4Converter::FileInfo info; QImage image; };
	const Entry *entry = entryOf(id);
	const QString path = entry->path;
	const bool needsThumb = entry->thumb.isNull();
	auto *watcher = new QFutureWatcher<Result>(this);
	connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, id, path]() {
		const Result result = watcher->result();
		watcher->deleteLater();
		Entry *entry = entryOf(id);
		if (entry == nullptr || entry->path != path) {
			return;
		}
		if (entry->thumb.isNull() && !result.image.isNull()) {
			entry->thumb = QPixmap::fromImage(result.image);
		}
		Mp4Converter::FileInfo &before = entry->before;
		const Mp4Converter::FileInfo &now = result.info;
		if (before.size <= 0) {
			before.size = now.size;
		}
		if (now.width > 0 && before.width <= 0) {
			before.width = now.width;
			before.height = now.height;
		}
		auto type = [](const QString &name) { return name == QLatin1String("jpeg") ? QStringLiteral("jpg") : name; };
		const bool otherType = !before.type.isEmpty() && type(before.type) != type(now.type);
		const bool otherSize = now.width > 0 && (now.width != before.width || now.height != before.height);
		if (entry->state == Done && entry->after.type.isEmpty() && (otherType || otherSize)) {
			entry->after = now;
			if (otherType) {
				entry->steps.append(tr("Converted"));
			}
			if (otherSize) {
				entry->steps.append(tr("Resized"));
			}
		}
		changed(id);
	});
	watcher->setFuture(QtConcurrent::run([path, needsThumb]() {
		Result result;
		const QFileInfo file(path);
		result.info.type = file.suffix().toLower();
		result.info.size = file.size();
		static const QStringList videos { "mp4", "webm", "mkv", "avi", "mov", "m4v", "flv", "wmv", "zip" };
		if (!videos.contains(result.info.type)) {
			QImageReader reader(path);
			const QSize size = reader.size();
			result.info.width = size.width();
			result.info.height = size.height();
			if (needsThumb && size.isValid()) {
				if (size.width() > THUMB || size.height() > THUMB) {
					reader.setScaledSize(size.scaled(THUMB, THUMB, Qt::KeepAspectRatio));
				}
				result.image = reader.read();
			}
		}
		return result;
	}));
}

// A file becomes a MP4 file
void DownloadStore::conversion(const QString &path, int percent, const Mp4Converter::Result &result)
{
	const QFileInfo file(path);
	const QString key = Mp4Converter::key(path);
	const bool done = percent < 0;
	for (Entry &entry : m_entries) {
		if (entry.path.isEmpty() || Mp4Converter::key(entry.path) != key) {
			continue;
		}
		entry.converting = percent;
		if (done) {
			entry.note = result.error.isEmpty() ? QString() : (result.ok ? result.error : tr("Original kept: %1").arg(result.error));
			if (!result.before.type.isEmpty()) {
				const qint64 size = result.before.size;
				entry.before = result.before;
				entry.before.size = size > 0 ? size : entry.before.size;
			}
			if (result.ok) {
				entry.path = result.path;
				entry.total = result.after.size;
				entry.after = result.after;
				entry.steps.clear();
				if (result.converted) {
					entry.steps.append(tr("Converted"));
				}
				if (result.resized) {
					entry.steps.append(tr("Resized"));
				}
				if (result.thumbnail) {
					entry.steps.append(tr("Thumbnail added"));
				}
				Extras69::get(m_profile)->addDownloaded(entry.image);
			}
		}
		changed(entry.id);
	}
	if (percent > 0 || (done && !result.picture)) {
		m_converting = qMax(0, percent); // of the video
	}
	if (done) {
		m_batchDone++;
		if (result.ok) {
			m_converted++;
		} else if (!result.error.isEmpty()) {
			m_notConverted++;
			if (m_conversionErrors.count() < 20) {
				m_conversionErrors.append(QStringLiteral("%1: %2").arg(file.fileName(), result.error));
			}
		}
	}
	updateSummary();
}


void DownloadStore::remove(int id)
{
	const int row = rowOf(id);
	if (row >= 0 && m_entries[row].state != Waiting && m_entries[row].state != Running) {
		beginRemoveRows(QModelIndex(), row, row);
		m_entries.removeAt(row);
		endRemoveRows();
		updateSummary();
	}
}

void DownloadStore::retry(int id)
{
	const Entry *entry = entryOf(id);
	if (entry == nullptr || entry->state != Failed) {
		return;
	}
	const auto image = entry->image;
	remove(id);
	QSettings *settings = m_profile->getSettings();
	m_queue->add(DownloadQueue::Manual, new ImageDownloader(m_profile, image, settings->value("Save/filename").toString(), settings->value("Save/path").toString(), 1, true, true, m_queue));
}

void DownloadStore::retryAll()
{
	QList<int> ids;
	for (const Entry &entry : qAsConst(m_entries)) {
		if (entry.state == Failed) {
			ids.append(entry.id);
		}
	}
	for (int id : qAsConst(ids)) {
		retry(id);
	}
}

void DownloadStore::convert(int id)
{
	if (canConvert(id)) {
		const Entry *entry = entryOf(id);
		const QString path = entry->path, md5 = entry->image->md5();
		Mp4Converter::instance()->add({ path, md5, {}, nullptr });
	}
}

void DownloadStore::clearFinished()
{
	beginResetModel();
	m_entries.removeIf([](const Entry &entry) { return entry.state != Waiting && entry.state != Running && entry.converting < 0; });
	endResetModel();
	m_converted = m_notConverted = 0;
	m_conversionErrors.clear();
	updateSummary();
}

// The list stays usable after thousands of files
void DownloadStore::trim()
{
	for (int row = int(m_entries.count()) - 1; row > 0 && m_entries.count() > 600; --row) {
		const State state = m_entries[row].state;
		if ((state == Done || state == Exists) && m_entries[row].converting < 0) {
			beginRemoveRows(QModelIndex(), row, row);
			m_entries.removeAt(row);
			endRemoveRows();
		}
	}
}
