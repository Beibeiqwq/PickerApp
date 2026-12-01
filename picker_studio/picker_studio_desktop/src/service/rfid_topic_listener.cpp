#include "picker_studio/service/rfid_topic_listener.hpp"

namespace picker_studio
{

RfidTopicListener::RfidTopicListener(QObject * parent)
: QObject(parent)
{
  if (!rclcpp::ok()) {
    return;
  }

  node_ = std::make_shared<rclcpp::Node>("picker_studio_rfid_listener");
  executor_ = std::make_shared<rclcpp::executors::SingleThreadedExecutor>();
  executor_->add_node(node_);

  rfid_1_subscription_ = node_->create_subscription<std_msgs::msg::String>(
    "/picker_car/rfid_1", 10,
    [this](const std_msgs::msg::String::SharedPtr msg) { onRfid1Message(msg); });
  rfid_2_subscription_ = node_->create_subscription<std_msgs::msg::String>(
    "/picker_car/rfid_2", 10,
    [this](const std_msgs::msg::String::SharedPtr msg) { onRfid2Message(msg); });

  spin_thread_ = std::thread([this]() {
    executor_->spin();
  });
}

RfidTopicListener::~RfidTopicListener()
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

void RfidTopicListener::onRfid1Message(const std_msgs::msg::String::SharedPtr msg)
{
  emit rfid1Updated(QString::fromStdString(msg->data));
}

void RfidTopicListener::onRfid2Message(const std_msgs::msg::String::SharedPtr msg)
{
  emit rfid2Updated(QString::fromStdString(msg->data));
}

}  // namespace picker_studio
