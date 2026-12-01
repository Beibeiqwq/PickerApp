#pragma once

#include <memory>
#include <string>
#include <thread>

#include <QObject>

#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/string.hpp>

namespace picker_studio
{

class RfidTopicListener : public QObject
{
  Q_OBJECT

public:
  explicit RfidTopicListener(QObject * parent = nullptr);
  ~RfidTopicListener() override;

signals:
  void rfid1Updated(const QString & value);
  void rfid2Updated(const QString & value);

private:
  void onRfid1Message(const std_msgs::msg::String::SharedPtr msg);
  void onRfid2Message(const std_msgs::msg::String::SharedPtr msg);

  rclcpp::Node::SharedPtr node_;
  std::shared_ptr<rclcpp::executors::SingleThreadedExecutor> executor_;
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr rfid_1_subscription_;
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr rfid_2_subscription_;
  std::thread spin_thread_;
};

}  // namespace picker_studio
