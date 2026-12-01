#include "picker_studio/diagnostics/picker_diagnostics_node.hpp"

#include <rclcpp/rclcpp.hpp>

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<PickerDiagnosticsNode>());
  rclcpp::shutdown();
  return 0;
}
