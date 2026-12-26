#include "ui/filter-popup.h"
#include <QCheckBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>
#include "models/profile.h"
#include "models/site.h"
#include "shortcuts/shortcuts.h"
#include "site-extras.h"
#include "ui/ui-colors.h"


PopupBox::PopupBox(QWidget *parent)
	: QFrame(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
{
	setObjectName("popupBox");
	setAttribute(Qt::WA_DeleteOnClose);
	setAttribute(Qt::WA_TranslucentBackground);
}

// A see-through window does not get its background from the style sheet
void PopupBox::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	const UiColors &c = uiColors();
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setPen(QPen(c.outline2, 1));
	painter.setBrush(c.surf2);
	painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 18, 18);
}

void PopupBox::showUnder(QWidget *button)
{
	adjustSize();
	const QRect screen = button->screen()->availableGeometry();
	QPoint pos = button->mapToGlobal(QPoint(button->width() / 2 - width() / 2, button->height() + 6));
	pos.setX(qBound(screen.left() + 6, pos.x(), qMax(screen.left() + 6, screen.right() - width() - 6)));
	pos.setY(qMin(pos.y(), qMax(screen.top(), screen.bottom() - height() - 6)));
	move(pos);
	show();
}

// With the keyboard the first button is ready
void PopupBox::showEvent(QShowEvent *event)
{
	QFrame::showEvent(event);
	if (Shortcuts::instance()->lastInputWasKeyboard()) {
		QTimer::singleShot(0, this, [this]() { focusNextChild(); });
	}
}


// ---- filters

FilterPopup::FilterPopup(Site *site, const QString &current, QWidget *parent)
	: PopupBox(parent), m_site(site)
{
	m_other = current.split(' ', Qt::SkipEmptyParts);
	m_layout = new QVBoxLayout(this);
	m_layout->setContentsMargins(18, 14, 18, 14);
	m_layout->setSpacing(9);

	auto *title = new QLabel(tr("Filters"), this);
	title->setObjectName("panelTitle");
	m_layout->addWidget(title);

	const QString any = tr("Any");
	typedef QList<QPair<QString, QString>> Choices;
	auto addIf = [](Choices &choices, const QString &name, const QString &code) {
		if (!code.isEmpty()) {
			choices.append({ name, code });
		}
	};

	Choices order { { tr("Newest"), QString() } };
	addIf(order, tr("Best score"), SiteExtras::order(site, "score"));
	addIf(order, tr("Most liked"), SiteExtras::order(site, "favorites"));
	addIf(order, tr("Random"), SiteExtras::order(site, "random"));
	addIf(order, tr("Oldest"), SiteExtras::order(site, "oldest"));
	addChoice("order", tr("Order"), order);

	Choices ratings { { any, QString() } };
	for (const QString &rating : SiteExtras::ratings(site)) {
		const QMap<QString, QString> names { { "general", tr("General") }, { "safe", tr("Safe") }, { "sensitive", tr("Sensitive") }, { "questionable", tr("Questionable") }, { "explicit", tr("Explicit") } };
		ratings.append({ names[rating], "rating:" + rating });
	}
	addChoice("rating", tr("Rating"), ratings);

	Choices kinds { { any, QString() } };
	addIf(kinds, tr("Pictures"), SiteExtras::kindOfFile(site, "picture"));
	addIf(kinds, tr("GIF"), SiteExtras::kindOfFile(site, "gif"));
	addIf(kinds, tr("Videos"), SiteExtras::kindOfFile(site, "video"));
	addChoice("kind", tr("Type"), kinds);

	if (SiteExtras::hasNumbers(site)) {
		addChoice("score", tr("Score at least"), { { any, QString() }, { "10", "score:>=10" }, { "50", "score:>=50" }, { "100", "score:>=100" }, { "300", "score:>=300" } });
		addChoice("width", tr("Width at least"), { { any, QString() }, { "HD", "width:>=1280" }, { "Full HD", "width:>=1920" }, { "4K", "width:>=3840" } });
	}

	Choices shapes { { any, QString() } };
	addIf(shapes, tr("Wide"), SiteExtras::shape(site, "landscape"));
	addIf(shapes, tr("Tall"), SiteExtras::shape(site, "portrait"));
	addChoice("shape", tr("Shape"), shapes);

	Choices ages { { any, QString() } };
	addIf(ages, tr("Today"), SiteExtras::age(site, "day"));
	addIf(ages, tr("This week"), SiteExtras::age(site, "week"));
	addIf(ages, tr("This month"), SiteExtras::age(site, "month"));
	addIf(ages, tr("This year"), SiteExtras::age(site, "year"));
	addChoice("age", tr("Added"), ages);

	addChoice("ai", tr("AI pictures"), { { tr("Show"), QString() }, { tr("Hide"), SiteExtras::noAi(site) } });

	if (m_groups.isEmpty()) {
		auto *none = new QLabel(tr("This site has no filters I know. Use the advanced search."), this);
		none->setWordWrap(true);
		m_layout->addWidget(none);
	}

	auto *buttons = new QHBoxLayout();
	auto *advancedButton = new QPushButton(tr("Advanced..."), this);
	advancedButton->setFlat(true);
	connect(advancedButton, &QPushButton::clicked, this, [this]() {
		emit advanced();
		close();
	});
	auto *reset = new QPushButton(tr("Reset"), this);
	connect(reset, &QPushButton::clicked, this, [this]() {
		for (const auto &group : qAsConst(m_groups)) {
			group.first()->setChecked(true);
		}
	});
	auto *ok = new QPushButton(icon69("search", uiColors().onAccent), tr("Search"), this);
	ok->setObjectName("mainAction");
	connect(ok, &QPushButton::clicked, this, [this]() {
		emit search(result());
		close();
	});
	buttons->addWidget(advancedButton);
	buttons->addStretch(1);
	buttons->addWidget(reset);
	buttons->addWidget(ok);
	m_layout->addSpacing(4);
	m_layout->addLayout(buttons);
}

void FilterPopup::addChoice(const QString &group, const QString &title, const QList<QPair<QString, QString>> &choices)
{
	int usable = 0;
	for (const auto &choice : choices) {
		usable += choice.second.isEmpty() ? 0 : 1;
	}
	if (usable == 0) {
		return;
	}

	auto *row = new QHBoxLayout();
	row->setSpacing(5);
	auto *label = new QLabel(title, this);
	label->setObjectName("panelInfo");
	label->setMinimumWidth(105);
	row->addWidget(label);

	QList<QPushButton*> buttons;
	QPushButton *current = nullptr;
	QStringList matched;
	for (const auto &choice : choices) {
		auto *button = new QPushButton(choice.first, this);
		button->setObjectName("segment");
		button->setCheckable(true);
		button->setProperty("code", choice.second);
		button->setFocusPolicy(Qt::TabFocus);
		row->addWidget(button);

		// Already in the search?
		const QStringList codes = choice.second.split(' ', Qt::SkipEmptyParts);
		bool all = !codes.isEmpty();
		for (const QString &code : codes) {
			all = all && m_other.contains(code);
		}
		if (all && codes.count() > matched.count()) {
			current = button;
			matched = codes;
		}
		buttons.append(button);
	}
	for (const QString &code : qAsConst(matched)) {
		m_other.removeAll(code);
	}
	// A value written by hand ("score:>=77") is replaced only when another one is chosen
	(current != nullptr ? current : buttons.first())->setChecked(true);
	for (QPushButton *button : qAsConst(buttons)) {
		connect(button, &QPushButton::toggled, this, [buttons, button](bool checked) {
			if (checked) {
				for (QPushButton *other : buttons) {
					if (other != button) {
						other->setChecked(false);
					}
				}
			}
		});
		connect(button, &QPushButton::clicked, this, [button]() { button->setChecked(true); });
	}
	row->addStretch(1);
	m_layout->addLayout(row);
	m_groups.insert(group, buttons);
	m_order.append(group);
}

QString FilterPopup::result() const
{
	QStringList tags = m_other;
	for (const QString &group : m_order) {
		for (const QPushButton *button : m_groups[group]) {
			const QString code = button->property("code").toString();
			if (!button->isChecked() || code.isEmpty()) {
				continue;
			}
			// Replace the same kind of code written by hand
			const QString prefix = code.contains(':') ? code.left(code.indexOf(':') + 1) : QString();
			if (!prefix.isEmpty()) {
				for (int i = tags.count() - 1; i >= 0; --i) {
					if (tags[i].startsWith(prefix)) {
						tags.removeAt(i);
					}
				}
			}
			tags.append(code.split(' ', Qt::SkipEmptyParts));
		}
	}
	tags.removeDuplicates();
	return tags.join(' ');
}


// ---- hide

const QList<QPair<QString, QString>> &HidePopup::choices()
{
	static const QList<QPair<QString, QString>> list {
		{ "downloaded", QT_TR_NOOP("Already downloaded") }, { "liked", QT_TR_NOOP("Liked") }, { "ai", QT_TR_NOOP("Made by AI") },
		{ "video", QT_TR_NOOP("Videos") }, { "gif", QT_TR_NOOP("GIF") }, { "blacklisted", QT_TR_NOOP("With blacklisted tags") }, { "unmarked", QT_TR_NOOP("Without a marked tag") }
	};
	return list;
}

bool HidePopup::anyActive(Profile *profile)
{
	for (const auto &choice : choices()) {
		if (profile->getSettings()->value("Extras/hide_" + choice.first, false).toBool()) {
			return true;
		}
	}
	return false;
}

HidePopup::HidePopup(Profile *profile, QWidget *parent)
	: PopupBox(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(18, 14, 18, 14);
	layout->setSpacing(4);
	auto *title = new QLabel(tr("Hide pictures"), this);
	title->setObjectName("panelTitle");
	layout->addWidget(title);
	layout->addSpacing(4);

	QSettings *settings = profile->getSettings();
	for (const auto &choice : choices()) {
		auto *check = new QCheckBox(tr(choice.second.toUtf8().constData()), this);
		const QString key = "Extras/hide_" + choice.first;
		check->setChecked(settings->value(key, false).toBool());
		check->setFocusPolicy(Qt::TabFocus);
		connect(check, &QCheckBox::toggled, this, [this, settings, key](bool checked) {
			settings->setValue(key, checked);
			emit changed();
		});
		layout->addWidget(check);
	}
	auto *info = new QLabel(tr("For every tab, until you switch it off."), this);
	info->setObjectName("panelInfo");
	layout->addSpacing(4);
	layout->addWidget(info);
}
