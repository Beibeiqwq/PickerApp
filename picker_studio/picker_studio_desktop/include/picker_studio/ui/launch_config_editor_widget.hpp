#pragma once

#include "picker_studio/model/launch_config_model.hpp"

#include <QWidget>

class QLineEdit;
class QPushButton;
class QTableWidget;

namespace picker_studio
{

class LaunchConfigEditorWidget : public QWidget
{
public:
  explicit LaunchConfigEditorWidget(QWidget * parent = nullptr);

  void setConfig(const PickerCarRoadnetLaunchConfig & config);
  PickerCarRoadnetLaunchConfig config() const;

private:
  void buildUi();
  void refreshTable();
  void syncCurrentNodeFromTable();
  void addNodeRow();
  void removeSelectedNodeRow();

  QLineEdit * use_sim_time_edit_{nullptr};
  QLineEdit * config_dir_edit_{nullptr};
  QLineEdit * map_file_edit_{nullptr};
  QLineEdit * nav2_params_file_edit_{nullptr};
  QLineEdit * slam_params_file_edit_{nullptr};
  QLineEdit * roadnet_file_edit_{nullptr};
  QLineEdit * autostart_edit_{nullptr};
  QLineEdit * use_rviz_edit_{nullptr};
  QLineEdit * use_robot_model_tools_edit_{nullptr};
  QLineEdit * use_joint_state_publisher_gui_edit_{nullptr};
  QLineEdit * publish_static_base_tf_edit_{nullptr};
  QLineEdit * use_localization_edit_{nullptr};
  QLineEdit * use_ekf_edit_{nullptr};
  QPushButton * add_node_button_{nullptr};
  QPushButton * remove_node_button_{nullptr};
  QPushButton * save_node_button_{nullptr};
  QTableWidget * node_table_{nullptr};
  PickerCarRoadnetLaunchConfig config_;
};

}  // namespace picker_studio
