#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <QWidget>

#include <rclcpp/rclcpp.hpp>
#include <rcl_interfaces/msg/parameter_value.hpp>

#include "picker_studio/model/setting_definition.hpp"
#include "picker_studio/service/settings_repository.hpp"
#include "picker_studio/ui/ros_adapter.hpp"

class QComboBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace picker_studio
{

class VehicleSettingsWidget : public QWidget
{
public:
  explicit VehicleSettingsWidget(
    QWidget * parent = nullptr, std::shared_ptr<RosAdapter> ros_adapter = nullptr);

  void refreshSettings();
  void selectRuntimeNode(const QString & node_name);

private:
  void buildUi();
  void refreshGroupFilter();
  void rebuildTable();
  QWidget * createValueEditor(std::size_t setting_index);
  void updateStatus();
  void saveChanges();
  void applyLiveChanges();
  void showChanges();
  void restoreLastBackup();
  bool settingMatchesFilter(const SettingDefinition & setting) const;
  bool verifyRuntimeValue(
    const SettingDefinition & setting,
    const rcl_interfaces::msg::ParameterValue & value) const;

  SettingsRepository repository_;
  std::vector<SettingDefinition> settings_;
  rclcpp::Node::SharedPtr node_;
  std::shared_ptr<RosAdapter> ros_adapter_;

  QLineEdit * search_edit_{nullptr};
  QComboBox * group_combo_{nullptr};
  QComboBox * node_combo_{nullptr};
  QCheckBox * show_advanced_checkbox_{nullptr};
  QPushButton * save_button_{nullptr};
  QPushButton * apply_button_{nullptr};
  QPushButton * restore_button_{nullptr};
  QLabel * status_label_{nullptr};
  QTableWidget * table_{nullptr};
};

}  // namespace picker_studio
