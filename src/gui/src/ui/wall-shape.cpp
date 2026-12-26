#include "ui/wall-shape.h"
#include <QAction>
#include <QActionGroup>
#include <QMenu>
#include <QObject>
#include <QPushButton>
#include <QSettings>
#include "ui/ui-colors.h"
#include "ui/wall-tile.h"


struct Shape
{
	QString id, icon, text;
	double ratio;
};

static const QList<Shape> &shapes()
{
	static const QList<Shape> all {
		{ "own", "masonry", QObject::tr("Own shape of every picture"), 0 },
		{ "square", "all", QObject::tr("Squares"), 1 },
		{ "tall", "tall", QObject::tr("Tall rectangles"), 1.42 },
		{ "wide", "wide", QObject::tr("Wide rectangles"), 0.68 },
	};
	return all;
}

static int current(const QSettings *settings)
{
	const QString id = settings->value("Interface/wallShape", "own").toString();
	for (int i = 0; i < shapes().count(); ++i) {
		if (shapes()[i].id == id) {
			return i;
		}
	}
	return 0;
}

double WallShape::ratio(const QSettings *settings)
{ return shapes()[current(settings)].ratio; }

QString WallShape::name(const QSettings *settings)
{ return shapes()[current(settings)].text; }

void WallShape::next(QSettings *settings)
{ settings->setValue("Interface/wallShape", shapes()[(current(settings) + 1) % shapes().count()].id); }

void WallShape::setIcon(QPushButton *button, const QSettings *settings)
{
	button->setIcon(icon69(shapes()[current(settings)].icon));
	button->setIconSize(QSize(18, 18));
}

void WallShape::apply(const QSettings *settings)
{ WallTile::setWhole(settings->value("Interface/wallWhole", false).toBool()); }

void WallShape::showMenu(QPushButton *button, QSettings *settings, const std::function<void()> &changed)
{
	auto *menu = new QMenu(button);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	auto *group = new QActionGroup(menu);
	for (int i = 0; i < shapes().count(); ++i) {
		const QString id = shapes()[i].id;
		QAction *action = menu->addAction(shapes()[i].text);
		action->setCheckable(true);
		action->setChecked(i == current(settings));
		group->addAction(action);
		QObject::connect(action, &QAction::triggered, button, [settings, id, changed]() {
			settings->setValue("Interface/wallShape", id);
			changed();
		});
	}
	menu->addSeparator();
	QAction *whole = menu->addAction(QObject::tr("Show the whole picture, nothing is cut"));
	whole->setCheckable(true);
	whole->setChecked(settings->value("Interface/wallWhole", false).toBool());
	QObject::connect(whole, &QAction::toggled, button, [settings, changed](bool checked) {
		settings->setValue("Interface/wallWhole", checked);
		changed();
	});
	menu->popup(button->mapToGlobal(QPoint(0, button->height() + 4)));
}
