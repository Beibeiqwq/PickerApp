#include "picker_studio/ui/ros_adapter.hpp"

namespace picker_studio
{

RosAdapter::RosAdapter(std::string node_name)
{
  if (!rclcpp::ok()) {
    return;
  }
  node_ = std::make_shared<rclcpp::Node>(std::move(node_name));
  executor_ = std::make_shared<rclcpp::executors::SingleThreadedExecutor>();
  executor_->add_node(node_);
  spin_thread_ = std::thread([executor = executor_]() { executor->spin(); });
}

RosAdapter::~RosAdapter()
{
  if (executor_) {
    executor_->cancel();
  }
  if (spin_thread_.joinable()) {
    spin_thread_.join();
  }
  if (executor_ && node_) {
    executor_->remove_node(node_);
  }
}

} // namespace picker_studio
