#include "shortcuts/key-hints.h"
#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCursor>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListView>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QSlider>
#include <QTabBar>
#include <QTableView>
#include <QTextEdit>
#include <QTimer>
#include <QTreeView>
#include <algorithm>
#include "ui/details-panel.h"
#include "ui/tag-cloud.h"
#include "ui/ui-colors.h"
#include "ui/wall-tile.h"


static const QString LETTERS = "FJDKSLAGHRUEIWOQPTYVNCMBXZ";

QPointer<KeyHints> KeyHints::s_active;

KeyHints *KeyHints::active()
{ return s_active; }

void KeyHints::closeActive()
{
	if (s_active != nullptr) {
		KeyHints *hints = s_active;
		s_active = nullptr;
		hints->hide();
		hints->deleteLater();
	}
}

void KeyHints::toggle(QWidget *window)
{
	const bool other = s_active == nullptr || s_active->parentWidget() != window;
	closeActive();
	if (other) {
		auto *hints = new KeyHints(window);
		if (hints->m_targets.isEmpty()) {
			hints->deleteLater();
			return;
		}
		s_active = hints;
		hints->show();
		hints->raise();
	}
}

KeyHints::KeyHints(QWidget *window)
	: QWidget(window)
{
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setAttribute(Qt::WA_NoSystemBackground);
	setFocusPolicy(Qt::NoFocus);
	setGeometry(window->rect());
	collect(window);
	giveCodes();
}


void KeyHints::clickAt(QWidget *widget, const QPoint &pos, bool right)
{
	const QPointer<QWidget> guard = widget;
	const QPoint global = widget->mapToGlobal(pos);
	QCursor::setPos(global); // menus and previews open next to the mouse
	const Qt::MouseButton button = right ? Qt::RightButton : Qt::LeftButton;
	QMouseEvent move(QEvent::MouseMove, pos, global, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
	QApplication::sendEvent(widget, &move);
	for (QEvent::Type type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease }) {
		if (guard != nullptr) {
			QMouseEvent event(type, pos, global, button, type == QEvent::MouseButtonPress ? button : Qt::NoButton, Qt::NoModifier);
			QApplication::sendEvent(widget, &event);
		}
	}
	if (right && guard != nullptr) {
		QContextMenuEvent event(QContextMenuEvent::Other, pos, global);
		QApplication::sendEvent(widget, &event);
	}
}

void KeyHints::collect(QWidget *window)
{
	// Only what can really be seen: not scrolled away and not under something else
	auto seen = [window](QWidget *widget, const QRect &rect) {
		QRect visible = rect.intersected(widget->visibleRegion().boundingRect());
		if (visible.width() < 6 || visible.height() < 6) {
			return QRect();
		}
		visible.moveTopLeft(widget->mapTo(window, visible.topLeft()));
		QWidget *top = window->childAt(visible.center());
		if (top == nullptr || (top != widget && !widget->isAncestorOf(top) && !top->isAncestorOf(widget))) {
			return QRect();
		}
		return visible;
	};
	auto add = [this, &seen](QWidget *widget, const QRect &rect, const std::function<void(bool)> &run) {
		const QRect visible = seen(widget, rect);
		if (!visible.isNull()) {
			m_targets.append({ visible, QString(), run });
		}
	};
	auto addClick = [&add](QWidget *widget, const QRect &rect) {
		const QPointer<QWidget> guard = widget;
		const QPoint pos = rect.center();
		add(widget, rect, [guard, pos](bool right) {
			if (guard != nullptr) {
				clickAt(guard, pos, right);
			}
		});
	};
	auto addFocus = [&add](QWidget *widget) {
		const QPointer<QWidget> guard = widget;
		add(widget, widget->rect(), [guard](bool) {
			if (guard != nullptr) {
				guard->setFocus(Qt::ShortcutFocusReason);
			}
		});
	};

	const QList<QWidget*> widgets = window->findChildren<QWidget*>();
	for (QWidget *widget : widgets) {
		if (widget == this || !widget->isVisible() || !widget->isEnabled() || widget->window() != window) {
			continue;
		}
		QWidget *parent = widget->parentWidget();
		const bool part = parent != nullptr && (qobject_cast<QLineEdit*>(parent) != nullptr || qobject_cast<QTabBar*>(parent) != nullptr
			|| qobject_cast<QAbstractSpinBox*>(parent) != nullptr || qobject_cast<QComboBox*>(parent) != nullptr || qobject_cast<QAbstractScrollArea*>(parent) != nullptr);

		if (auto *button = qobject_cast<QAbstractButton*>(widget)) {
			if (part) {
				continue;
			}
			const QPointer<QAbstractButton> guard = button;
			add(button, button->rect(), [guard](bool right) {
				if (guard != nullptr && right) {
					clickAt(guard, guard->rect().center(), true);
				} else if (guard != nullptr) {
					guard->click();
				}
			});
		} else if (auto *combo = qobject_cast<QComboBox*>(widget)) {
			const QPointer<QComboBox> guard = combo;
			add(combo, combo->rect(), [guard](bool) {
				if (guard != nullptr) {
					guard->setFocus(Qt::ShortcutFocusReason);
					guard->showPopup();
				}
			});
		} else if (qobject_cast<QAbstractSpinBox*>(widget) != nullptr || qobject_cast<QSlider*>(widget) != nullptr
			|| (qobject_cast<QLineEdit*>(widget) != nullptr && !part) || qobject_cast<QTextEdit*>(widget) != nullptr || qobject_cast<QPlainTextEdit*>(widget) != nullptr) {
			addFocus(widget);
		} else if (auto *tabBar = qobject_cast<QTabBar*>(widget)) {
			for (int i = 0; i < tabBar->count(); ++i) {
				const QPointer<QTabBar> guard = tabBar;
				add(tabBar, tabBar->tabRect(i), [guard, i](bool) {
					if (guard != nullptr) {
						guard->setCurrentIndex(i);
					}
				});
			}
		} else if (auto *menuBar = qobject_cast<QMenuBar*>(widget)) {
			for (QAction *action : menuBar->actions()) {
				const QPointer<QMenuBar> guard = menuBar;
				const QPointer<QAction> safe = action;
				add(menuBar, menuBar->actionGeometry(action), [guard, safe](bool) {
					if (guard != nullptr && safe != nullptr) {
						guard->setActiveAction(safe);
					}
				});
			}
		} else if (auto *view = qobject_cast<QAbstractItemView*>(widget)) {
			QWidget *viewport = view->viewport();
			auto *list = qobject_cast<QListView*>(view);
			if (list != nullptr && list->isWrapping()) {
				for (int row = 0; row < view->model()->rowCount(view->rootIndex()) && row < 200; ++row) {
					const QRect rect = view->visualRect(view->model()->index(row, list->modelColumn(), view->rootIndex()));
					if (rect.intersects(viewport->rect())) {
						addClick(viewport, rect);
					}
				}
				continue;
			}
			int y = 2;
			for (int count = 0; count < 80 && y < viewport->height(); ++count) {
				QModelIndex index = view->indexAt(QPoint(6, y));
				if (!index.isValid()) {
					index = view->indexAt(QPoint(viewport->width() / 2, y));
				}
				const QRect rect = index.isValid() ? view->visualRect(index) : QRect();
				if (rect.isEmpty()) {
					break;
				}
				if (index.flags().testFlag(Qt::ItemIsEnabled)) {
					addClick(viewport, rect);
				}
				y = rect.bottom() + 6;
			}
		} else if (auto *cloud = qobject_cast<TagCloud*>(widget)) {
			for (const QRect &rect : cloud->chipRects()) {
				addClick(cloud, rect);
			}
		} else if (auto *picture = qobject_cast<PictureBox*>(widget)) {
			addClick(picture, picture->rect());
		} else if (auto *tile = qobject_cast<WallTile*>(widget)) {
			if (window->windowType() == Qt::Popup) {
				addClick(tile, tile->rect());
			}
		}
	}
}

// One letter when there are enough of them, else some letters start a code of two
void KeyHints::giveCodes()
{
	std::stable_sort(m_targets.begin(), m_targets.end(), [](const Target &a, const Target &b) {
		return a.rect.top() / 24 != b.rect.top() / 24 ? a.rect.top() < b.rect.top() : a.rect.left() < b.rect.left();
	});
	const int letters = LETTERS.length();
	const int count = qMin(m_targets.count(), letters * letters);
	const int prefixes = count <= letters ? 0 : qMin(letters, (count - letters + letters - 2) / (letters - 1));
	QStringList codes;
	for (int i = 0; i < letters - prefixes; ++i) {
		codes.append(LETTERS.mid(i, 1));
	}
	for (int i = letters - prefixes; i < letters; ++i) {
		for (const QChar &second : LETTERS) {
			codes.append(LETTERS.mid(i, 1) + second);
		}
	}
	while (m_targets.count() > codes.count()) {
		m_targets.removeLast();
	}
	for (int i = 0; i < m_targets.count(); ++i) {
		m_targets[i].code = codes[i];
	}
}

void KeyHints::key(QKeyEvent *event)
{
	if (event->key() == Qt::Key_Backspace && !m_typed.isEmpty()) {
		m_typed.chop(1);
		update();
		return;
	}
	const QString letter = event->key() >= Qt::Key_A && event->key() <= Qt::Key_Z ? QString(QChar(event->key()))
		: (event->nativeVirtualKey() >= 'A' && event->nativeVirtualKey() <= 'Z' ? QString(QChar(event->nativeVirtualKey())) : QString());
	if (letter.isEmpty()) {
		closeActive(); // Esc, F1 or anything else
		return;
	}
	m_typed += letter;
	bool possible = false;
	for (const Target &target : qAsConst(m_targets)) {
		if (target.code == m_typed) {
			const auto run = target.run;
			const bool right = event->modifiers().testFlag(Qt::ShiftModifier);
			closeActive();
			QTimer::singleShot(0, qApp, [run, right]() { run(right); });
			return;
		}
		possible = possible || target.code.startsWith(m_typed);
	}
	if (!possible) {
		closeActive();
		return;
	}
	update();
}

void KeyHints::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	const UiColors &c = uiColors();
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	QFont font = this->font();
	font.setPixelSize(12);
	font.setBold(true);
	painter.setFont(font);
	const QFontMetrics fm(font);

	for (const Target &target : qAsConst(m_targets)) {
		if (!target.code.startsWith(m_typed)) {
			continue;
		}
		const QSize size(qMax(18, fm.horizontalAdvance(target.code) + 10), 18);
		// On the left side of long things, in the middle of small ones
		QPoint corner = target.rect.width() > 90
			? QPoint(target.rect.left() - 2, target.rect.center().y() - size.height() / 2)
			: QPoint(target.rect.center().x() - size.width() / 2, target.rect.top() - 5);
		corner.setX(qBound(0, corner.x(), width() - size.width()));
		corner.setY(qBound(0, corner.y(), height() - size.height()));
		const QRectF box(corner, size);
		painter.setPen(QPen(c.bg, 1.5));
		painter.setBrush(c.accent);
		painter.drawRoundedRect(box, 6, 6);
		painter.setPen(c.onAccent);
		painter.drawText(box, Qt::AlignCenter, target.code.mid(m_typed.length()));
	}
}
