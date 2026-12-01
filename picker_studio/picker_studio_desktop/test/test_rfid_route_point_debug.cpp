#include <QApplication>

#include <rclcpp/rclcpp.hpp>

#include "picker_studio/ui/rfid_route_point_debug_widget.hpp"

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  QApplication app(argc, argv);
  picker_studio::RfidRoutePointDebugWidget widget;
  widget.show();
  const int ret = app.exec();
  rclcpp::shutdown();
  return ret;
}
