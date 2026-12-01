#pragma once

#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <thread>

#include <rclcpp/rclcpp.hpp>

namespace picker_studio
{

// Owns the UI ROS node and its executor so widgets only use ROS interfaces.
class RosAdapter
{
public:
  explicit RosAdapter(std::string node_name = "picker_studio_ui");
  ~RosAdapter();

  RosAdapter(const RosAdapter &) = delete;
  RosAdapter & operator=(const RosAdapter &) = delete;

  rclcpp::Node::SharedPtr node() const { return node_; }
  bool available() const { return static_cast<bool>(node_) && rclcpp::ok(); }

  template <typename FutureT>
  bool waitForFuture(FutureT & future, const std::chrono::milliseconds timeout) const
  {
    return future.wait_for(timeout) == std::future_status::ready;
  }

private:
  rclcpp::Node::SharedPtr node_;
  std::shared_ptr<rclcpp::executors::SingleThreadedExecutor> executor_;
  std::thread spin_thread_;
};

} // namespace picker_studio
