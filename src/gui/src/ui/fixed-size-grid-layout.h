#ifndef FIXED_SIZE_GRID_LAYOUT_H
#define FIXED_SIZE_GRID_LAYOUT_H

#include <QLayout>
#include <QRect>
#include <QStyle>


class QWidget;
class QLayoutItem;

class FixedSizeGridLayout : public QLayout
{
	Q_OBJECT

	public:
		explicit FixedSizeGridLayout(QWidget *parent, int hSpacing = -1, int vSpacing = -1);
		explicit FixedSizeGridLayout(int hSpacing = -1, int vSpacing = -1);
		~FixedSizeGridLayout() override;

		void setFixedWidth(int width);
		void setWallShape(double ratio); // 69: height / width of every picture, 0 = its own shape
		void setWall(int tileWidth); // 69: picture wall (columns without gaps); 0 = normal grid

		void addItem(QLayoutItem *item) override;
		void insertItem(int index, QLayoutItem *item);
		void insertWidget(int index, QWidget *widget);
		QLayoutItem *itemAt(int index) const override;
		QLayoutItem *takeAt(int index) override;
		int count() const override;

		int horizontalSpacing() const;
		int verticalSpacing() const;
		Qt::Orientations expandingDirections() const override;
		bool hasHeightForWidth() const override;
		int heightForWidth(int width) const override;
		QSize minimumSize() const override;
		QSize sizeHint() const override;
		void setGeometry(const QRect &rect) override;

	private:
		int doLayout(QRect rect, bool testOnly) const;
		int doWallLayout(QRect rect, bool testOnly) const;
		int smartSpacing(QStyle::PixelMetric pm) const;
		int widgetSpacing(int spacing, QWidget *widget, Qt::Orientation orientation) const;

		int m_hSpace;
		int m_vSpace;
		int m_fixedWidth;
		int m_wall = 0;
		double m_wallShape = 0;
		QList<QLayoutItem*> m_items;
};

#endif // FIXED_SIZE_GRID_LAYOUT_H
