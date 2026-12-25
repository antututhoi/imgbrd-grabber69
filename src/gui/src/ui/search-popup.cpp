#include "ui/search-popup.h"
#include <QApplication>
#include <QKeyEvent>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTextCursor>
#include <QTimer>
#include <QVBoxLayout>
#include "extras69.h"
#include "models/profile.h"
#include "models/site.h"
#include "network/network-reply.h"
#include "site-extras.h"
#include "tags/tag-stylist.h"
#include "ui/text-edit.h"
#include "ui/ui-colors.h"

enum PopupRole { KindRole = Qt::UserRole, InfoRole, ColorRole, StarRole };


class PopupDelegate : public QStyledItemDelegate
{
	public:
		using QStyledItemDelegate::QStyledItemDelegate;

		QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
		{
			Q_UNUSED(option)
			return { 100, index.data(KindRole).toInt() == 0 ? 26 : 32 };
		}

		static QRect moreRect(const QRect &row)
		{ return { row.right() - 32, row.center().y() - 12, 25, 25 }; }

		void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
		{
			const UiColors &c = uiColors();
			const int kind = index.data(KindRole).toInt();
			const QString text = index.data(Qt::DisplayRole).toString();
			painter->save();
			painter->setRenderHint(QPainter::Antialiasing);
			QFont font = option.font;

			if (kind == 0) {
				font.setPixelSize(11);
				font.setBold(true);
				painter->setFont(font);
				painter->setPen(c.dim);
				painter->drawText(option.rect.adjusted(12, 4, -10, 0), Qt::AlignLeft | Qt::AlignVCenter, text);
				painter->restore();
				return;
			}

			const bool selected = option.state.testFlag(QStyle::State_Selected);
			const bool hover = option.state.testFlag(QStyle::State_MouseOver);
			if (selected || hover) {
				painter->setPen(Qt::NoPen);
				painter->setBrush(selected ? c.tonal : mixColors(c.surf2, c.text, 0.07));
				painter->drawRoundedRect(QRectF(option.rect).adjusted(4, 1, -4, -1), 10, 10);
			}
			const bool star = index.data(StarRole).toBool();
			const QString icon = kind == 1 ? (star ? "starFull" : "clock") : (kind == 2 ? "pin" : "tag");
			drawIcon69(*painter, icon, QRectF(option.rect.left() + 13, option.rect.center().y() - 7.5, 16, 16), star ? QColor("#ffc83d") : (selected ? c.onTonal : c.dim));

			const bool more = hover || selected;
			const int right = option.rect.right() - (more ? 38 : 12);
			font.setPixelSize(12);
			painter->setFont(font);
			const QString info = index.data(InfoRole).toString();
			const int infoWidth = QFontMetrics(font).horizontalAdvance(info);
			painter->setPen(selected ? mixColors(c.onTonal, c.tonal, 0.2) : c.dim);
			painter->drawText(QRect(right - infoWidth, option.rect.top(), infoWidth, option.rect.height()), Qt::AlignRight | Qt::AlignVCenter, info);

			font.setPixelSize(13);
			painter->setFont(font);
			const QColor color = index.data(ColorRole).value<QColor>();
			painter->setPen(selected || !color.isValid() ? (selected ? c.onTonal : c.text) : color);
			const QRect area(option.rect.left() + 38, option.rect.top(), right - infoWidth - 12 - option.rect.left() - 38, option.rect.height());
			painter->drawText(area, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(font).elidedText(text, Qt::ElideRight, area.width()));

			if (more) {
				const QRectF box = moreRect(option.rect);
				painter->setPen(Qt::NoPen);
				painter->setBrush(selected ? c.onTonal : c.text);
				for (int i = -1; i <= 1; ++i) {
					painter->drawEllipse(box.center() + QPointF(i * 5.5, 0), 1.6, 1.6);
				}
			}
			painter->restore();
		}
};


SearchPopup::SearchPopup(TextEdit *edit, Profile *profile, std::function<QList<Site*>()> sites, std::function<QStringList()> words)
	: QFrame(edit), m_edit(edit), m_profile(profile), m_sites(std::move(sites)), m_words(std::move(words))
{
	setObjectName("searchPopup");
	hide();
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(3, 5, 3, 5);
	m_list = new QListWidget(this);
	m_list->setObjectName("searchPopupList");
	m_list->setItemDelegate(new PopupDelegate(m_list));
	m_list->setFocusPolicy(Qt::NoFocus);
	m_list->setMouseTracking(true);
	m_list->viewport()->setMouseTracking(true);
	m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_list->viewport()->installEventFilter(this);
	layout->addWidget(m_list);
	setFocusPolicy(Qt::NoFocus);

	m_timer = new QTimer(this);
	m_timer->setSingleShot(true);
	m_timer->setInterval(230);
	connect(m_timer, &QTimer::timeout, this, [this]() {
		// Ask the first site which can answer
		const QString term = m_word;
		if (term.length() < 2 || !m_edit->hasFocus()) {
			return;
		}
		for (Site *site : m_sites()) {
			m_reply = SiteExtras::suggestions(site, term, this, [this, term](const QList<Tag> &tags) {
				if (term == m_word && m_edit->hasFocus() && !tags.isEmpty()) {
					addTags(tags);
				}
			});
			if (m_reply != nullptr) {
				break;
			}
		}
	});

	m_edit->installEventFilter(this);
	m_edit->viewport()->installEventFilter(this);
	connect(m_edit, &QTextEdit::textChanged, this, [this]() {
		if (!m_changing && m_edit->hasFocus()) {
			refresh();
		}
	});
	connect(m_edit, &TextEdit::returnPressed, this, &SearchPopup::hideList);
}

QString SearchPopup::word() const
{
	const QString text = m_edit->toPlainText();
	const int pos = m_edit->textCursor().position();
	const int start = pos == 0 ? 0 : text.lastIndexOf(' ', pos - 1) + 1;
	QString ret = text.mid(start, pos - start);
	while (ret.startsWith('-') || ret.startsWith('~')) {
		ret.remove(0, 1);
	}
	return ret;
}

void SearchPopup::replaceWord(const QString &tag)
{
	QString text = m_edit->toPlainText();
	const int pos = m_edit->textCursor().position();
	int start = pos == 0 ? 0 : text.lastIndexOf(' ', pos - 1) + 1;
	int end = text.indexOf(' ', pos);
	if (end < 0) {
		end = text.length();
	}
	while (start < end && (text[start] == '-' || text[start] == '~')) {
		start++;
	}
	const bool space = end >= text.length();
	text.replace(start, end - start, tag + (space ? " " : ""));

	m_changing = true;
	m_edit->setPlainText(text);
	QTextCursor cursor = m_edit->textCursor();
	cursor.setPosition(start + tag.length() + 1 > text.length() ? text.length() : start + tag.length() + 1);
	m_edit->setTextCursor(cursor);
	m_changing = false;
}


void SearchPopup::addHeader(const QString &text)
{
	addRow(Header, text, QString(), QColor())->setFlags(Qt::NoItemFlags);
}

QListWidgetItem *SearchPopup::addRow(Kind kind, const QString &text, const QString &info, const QColor &color, bool star)
{
	auto *item = new QListWidgetItem(text);
	item->setData(KindRole, static_cast<int>(kind));
	item->setData(InfoRole, info);
	item->setData(ColorRole, color);
	item->setData(StarRole, star);
	m_list->addItem(item);
	return item;
}

static QString ago(const QDateTime &date)
{
	const qint64 days = date.daysTo(QDateTime::currentDateTime());
	if (days <= 0) {
		return QLocale().toString(date.time(), QLocale::ShortFormat);
	}
	return days < 7 ? SearchPopup::tr("%n day(s) ago", "", static_cast<int>(days)) : QLocale().toString(date.date(), QLocale::ShortFormat);
}

void SearchPopup::refresh(bool browse)
{
	Extras69 *extras = Extras69::get(m_profile);
	TagStylist stylist(m_profile);
	m_word = browse ? QString() : word();
	m_list->clear();
	m_timer->stop();

	if (m_word.isEmpty()) {
		// Searches with a star first
		const auto &searches = extras->searches();
		int count = 0;
		for (int pass = 0; pass < 2; ++pass) {
			for (const Extras69::Search &search : searches) {
				if (search.star == (pass == 0) && count < 14) {
					if (count == 0) {
						addHeader(tr("Last searches"));
					}
					addRow(History, search.tags, ago(search.date), QColor(), search.star);
					count++;
				}
			}
		}
		if (!extras->pinnedTags().isEmpty()) {
			addHeader(tr("Pinned tags"));
			for (const QString &tag : extras->pinnedTags()) {
				addRow(Pinned, tag, QString(), stylist.color(stylist.styleKey(Tag(tag))));
			}
		}
	} else {
		QStringList found;
		for (const QString &tag : extras->pinnedTags()) {
			if (tag.contains(m_word, Qt::CaseInsensitive) && found.count() < 3) {
				addRow(Pinned, tag, QString(), stylist.color(stylist.styleKey(Tag(tag))));
				found.append(tag);
			}
		}
		// The words Grabber already knows are shown at once, the site answers a moment later
		int words = 0;
		if (m_word.length() >= 2) {
			for (const QString &known : m_words()) {
				if (known.startsWith(m_word, Qt::CaseInsensitive) && known != m_word && !found.contains(known)) {
					addRow(Suggestion, known, QString(), stylist.color(stylist.styleKey(Tag(known))));
					found.append(known);
					if (++words >= 8) {
						break;
					}
				}
			}
		}
		int past = 0;
		for (const Extras69::Search &search : extras->searches()) {
			if (search.tags.contains(m_word, Qt::CaseInsensitive) && past < 3) {
				addRow(History, search.tags, ago(search.date), QColor(), search.star);
				past++;
			}
		}
		m_timer->start();
	}

	if (m_list->count() == 0 && m_word.length() < 2) {
		hideList();
	} else {
		showList();
	}
}

// Suggestions of the site, best first; they replace the words of the local list
void SearchPopup::addTags(const QList<Tag> &tags)
{
	const QString current = m_list->currentItem() != nullptr ? m_list->currentItem()->text() : QString();
	int position = 0;
	for (int i = m_list->count() - 1; i >= 0; --i) {
		const int kind = m_list->item(i)->data(KindRole).toInt();
		if (kind == Suggestion) {
			delete m_list->takeItem(i);
		}
	}
	while (position < m_list->count() && m_list->item(position)->data(KindRole).toInt() == Pinned) {
		position++;
	}

	TagStylist stylist(m_profile);
	for (const Tag &tag : tags) {
		auto *item = new QListWidgetItem(tag.text());
		item->setData(KindRole, static_cast<int>(Suggestion));
		item->setData(InfoRole, tag.count() > 0 ? QLocale().toString(tag.count()) : QString());
		item->setData(ColorRole, stylist.color(stylist.styleKey(tag)));
		m_list->insertItem(position++, item);
		if (tag.text() == current) {
			m_list->setCurrentItem(item);
		}
	}
	showList();
}

void SearchPopup::showList()
{
	if (m_list->count() == 0) {
		hide();
		return;
	}
	QWidget *window = m_edit->window();
	if (parentWidget() != window) {
		setParent(window);
	}
	const QPoint corner = m_edit->mapTo(window, QPoint(0, m_edit->height() + 4));
	int height = 14;
	for (int i = 0; i < m_list->count(); ++i) {
		height += m_list->sizeHintForRow(i) + 2 * m_list->spacing();
	}
	const int width = qBound(330, m_edit->width(), 640);
	setGeometry(qMin(corner.x(), qMax(0, window->width() - width - 8)), corner.y(), width, qMin(height, qMax(120, window->height() - corner.y() - 30)));
	show();
	raise();
}

void SearchPopup::hideList()
{
	m_timer->stop();
	m_word.clear();
	hide();
}

void SearchPopup::accept(QListWidgetItem *item)
{
	const int kind = item->data(KindRole).toInt();
	const QString text = item->text();
	if (kind == Header) {
		return;
	}
	if (kind == History) {
		hideList();
		m_changing = true;
		m_edit->setPlainText(text);
		m_edit->moveCursor(QTextCursor::End);
		m_changing = false;
		emit search(text);
		return;
	}
	replaceWord(text);
	hideList();
	m_edit->setFocus();
}

void SearchPopup::move(int step)
{
	int row = m_list->currentRow();
	for (int i = 0; i < m_list->count(); ++i) {
		row = (row < 0 && step < 0 ? m_list->count() : row) + step;
		if (row < 0) {
			row = m_list->count() - 1;
		} else if (row >= m_list->count()) {
			row = 0;
		}
		if (m_list->item(row)->data(KindRole).toInt() != Header) {
			m_list->setCurrentRow(row);
			return;
		}
	}
}

void SearchPopup::moreMenu(QListWidgetItem *item)
{
	Extras69 *extras = Extras69::get(m_profile);
	const QColor color = uiColors().text;
	const QString text = item->text();
	const bool star = item->data(StarRole).toBool();
	QMenu menu(this);
	if (item->data(KindRole).toInt() == History) {
		menu.addAction(icon69("star", color), star ? tr("Remove the star") : tr("Keep with a star"), this, [=]() { extras->setStar(text, !star); });
		menu.addAction(icon69("trash", color), tr("Remove from history"), this, [=]() { extras->removeSearch(text); });
		menu.addSeparator();
		menu.addAction(tr("Clear the history (keeps the stars)"), this, [=]() { extras->clearSearches(); });
	} else {
		const bool pinned = extras->pinnedTags().contains(text);
		const bool marked = extras->markedTags().contains(text);
		menu.addAction(icon69("pin", color), pinned ? tr("Unpin this tag") : tr("Pin this tag"), this, [=]() { extras->setPinned(text, !pinned); });
		menu.addAction(icon69("star", color), marked ? tr("Don't mark this tag anymore") : tr("Mark pictures with this tag"), this, [=]() { extras->setMarked(text, !marked); });
	}
	menu.exec(QCursor::pos());
	m_edit->setFocus();
	refresh();
}


bool SearchPopup::eventFilter(QObject *object, QEvent *event)
{
	if (object == m_list->viewport()) {
		if (event->type() == QEvent::MouseButtonPress) {
			return true; // never take the focus of the text field
		}
		if (event->type() == QEvent::MouseButtonRelease) {
			auto *mouse = static_cast<QMouseEvent*>(event);
			QListWidgetItem *item = m_list->itemAt(mouse->pos());
			if (item != nullptr && item->data(KindRole).toInt() != Header) {
				if (mouse->button() == Qt::RightButton || PopupDelegate::moreRect(m_list->visualItemRect(item)).contains(mouse->pos())) {
					moreMenu(item);
				} else if (mouse->button() == Qt::LeftButton) {
					accept(item);
				}
			}
			return true;
		}
		return false;
	}

	if (object == m_edit->viewport() && event->type() == QEvent::MouseButtonRelease) {
		QTimer::singleShot(0, this, [this]() { refresh(true); });
	} else if (object == m_edit) {
		if (event->type() == QEvent::FocusOut) {
			QTimer::singleShot(0, this, [this]() {
				if (!m_edit->hasFocus() && QApplication::activePopupWidget() == nullptr) {
					hideList();
				}
			});
		} else if (event->type() == QEvent::Hide) {
			hideList();
		} else if (event->type() == QEvent::ShortcutOverride && isVisible() && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
			event->accept();
			return true;
		} else if (event->type() == QEvent::KeyPress) {
			auto *key = static_cast<QKeyEvent*>(event);
			if (!isVisible()) {
				if (key->key() == Qt::Key_Down) {
					refresh(true);
					return true;
				}
				return false;
			}
			switch (key->key())
			{
				case Qt::Key_Down: move(1); return true;
				case Qt::Key_Up: move(-1); return true;
				case Qt::Key_Escape: hideList(); return true;
				case Qt::Key_Tab: {
					if (m_list->currentItem() == nullptr) {
						move(1);
					}
					if (m_list->currentItem() != nullptr) {
						accept(m_list->currentItem());
					}
					return true;
				}
				case Qt::Key_Return:
				case Qt::Key_Enter:
					if (m_list->currentItem() != nullptr) {
						accept(m_list->currentItem());
						return true;
					}
					break;
				default:
					break;
			}
		}
	}
	return QFrame::eventFilter(object, event);
}
