#pragma once

#include <unordered_map>
#include <vector>

#include <QWidget>

#include <rclcpp/rclcpp.hpp>

#include "picker_studio/model/setting_definition.hpp"
#include "picker_studio/service/settings_repository.hpp"
#include "picker_studio/ui/ros_adapter.hpp"

class QLabel;
class QComboBox;
class QFormLayout;
class QLineEdit;
class QPushButton;
class QTimer;

namespace picker_studio
{

class SafetyGatewayWidget : public QWidget
{
public:
  explicit SafetyGatewayWidget(
    QWidget * parent = nullptr, std::shared_ptr<RosAdapter> ros_adapter = nullptr);
  ~SafetyGatewayWidget() override;

private:
  void refreshStatus();
  void loadParameters();
  void saveParameters();

  QLabel * gateway_status_{nullptr};
  QLabel * monitors_status_{nullptr};
  QLabel * params_file_label_{nullptr};
  QLabel * params_status_label_{nullptr};
  QFormLayout * params_form_{nullptr};
  std::unordered_map<std::string, QWidget *> editors_;
  std::vector<SettingDefinition> settings_;
  SettingsRepository settings_repository_;
  rclcpp::Node::SharedPtr graph_node_;
  std::shared_ptr<RosAdapter> ros_adapter_;
  QTimer * refresh_timer_{nullptr};
};

}  // namespace picker_studio
