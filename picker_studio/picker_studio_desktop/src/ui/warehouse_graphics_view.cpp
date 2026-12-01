#include "picker_studio/ui/warehouse_graphics_view.hpp"

#include <QPainter>
#include <QWheelEvent>

namespace picker_studio
{

WarehouseGraphicsView::WarehouseGraphicsView(QWidget * parent)
: QGraphicsView(parent)
{
  setRenderHint(QPainter::Antialiasing, true);
  setDragMode(QGraphicsView::RubberBandDrag);
  applyViewTransform();
}

void WarehouseGraphicsView::setDisplayRotation(const int degrees)
{
  display_rotation_degrees_ = degrees;
  applyViewTransform();
}

int WarehouseGraphicsView::displayRotation() const
{
  return display_rotation_degrees_;
}

void WarehouseGraphicsView::wheelEvent(QWheelEvent * event)
{
  constexpr double step = 1.15;
  if (event->angleDelta().y() > 0) {
    zoom_factor_ *= step;
  } else {
    zoom_factor_ /= step;
  }
  applyViewTransform();
}

void WarehouseGraphicsView::applyViewTransform()
{
  QTransform transform;
  transform.scale(zoom_factor_, zoom_factor_);
  transform.rotate(display_rotation_degrees_);
  setTransform(transform);
}

}  // namespace picker_studio
