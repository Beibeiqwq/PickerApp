#include "picker_web_console_node_internal.hpp"

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  try {
    auto node = std::make_shared<picker_studio::web_detail::PickerWebConsoleNode>();
    node->startServer();
    rclcpp::spin(node);
    node->stopServer();
  } catch (const std::exception & ex) {
    fprintf(stderr, "picker_web_console_node: %s\n", ex.what());
  }
  if (rclcpp::ok()) rclcpp::shutdown();
  return 0;
}
