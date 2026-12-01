#include <memory>

#include <rclcpp/rclcpp.hpp>

#include "picker_studio/status_gateway/status_gateway_node.hpp"

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<picker_status_gateway::StatusGatewayNode>());
  rclcpp::shutdown();
  return 0;
}
