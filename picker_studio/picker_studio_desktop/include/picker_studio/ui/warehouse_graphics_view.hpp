#pragma once

#include <QGraphicsView>

namespace picker_studio
{

class WarehouseGraphicsView : public QGraphicsView
{
public:
  explicit WarehouseGraphicsView(QWidget * parent = nullptr);
  void setDisplayRotation(int degrees);
  int displayRotation() const;

protected:
  void wheelEvent(QWheelEvent * event) override;

private:
  void applyViewTransform();

  double zoom_factor_{1.0};
  int display_rotation_degrees_{0};
};

}  // namespace picker_studio
