#pragma once

#include <memory>
#include <set>
#include <string>
#include <unordered_map>

#include <QWidget>

#include <rclcpp/rclcpp.hpp>

#include "picker_studio/model/control_center_model.hpp"
#include "picker_studio/service/control_center_catalog.hpp"
#include "picker_studio/service/managed_process_service.hpp"
#include "picker_studio/ui/ros_adapter.hpp"

class QComboBox;
class QCheckBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QToolButton;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QTimer;

namespace picker_studio
{

class LaunchCenterWidget : public QWidget
{
public:
  explicit LaunchCenterWidget(
    QWidget * parent = nullptr, std::shared_ptr<RosAdapter> ros_adapter = nullptr);
  ~LaunchCenterWidget() override;

  bool anyManagedProcessRunning() const;

private:
  void buildUi();
  void loadCatalog();
  void scanWorkspace();
  void editSelectedEntry();
  void editProfile();
  void buildProfiles();
  void rebuildEntryTable();
  void updateEntryStates();
  void refreshRosNodes();
  void startEntry(const std::string & id);
  void stopEntry(const std::string & id);
  void startProfile(const ControlProfile & profile);
  void showLaunchArguments(const ControlEntry & entry);
  void appendLog(const std::string & id, const QString & text);
  const ControlEntry * findEntry(const std::string & id) const;
  bool isExternallyRunning(const ControlEntry & entry) const;

  std::string workspace_root_;
  std::string manifest_path_;
  ControlCenterCatalogLoader catalog_loader_;
  ControlCenterCatalog catalog_;
  ManagedProcessService process_service_;
  std::set<std::string> ros_nodes_;
  std::unordered_map<std::string, int> entry_rows_;
  QGridLayout * profile_layout_{nullptr};
  QComboBox * category_combo_{nullptr};
  QLineEdit * search_edit_{nullptr};
  QLabel * coverage_label_{nullptr};
  QCheckBox * separate_terminal_checkbox_{nullptr};
  QTableWidget * entry_table_{nullptr};
  QPlainTextEdit * log_text_{nullptr};
  QPushButton * scan_button_{nullptr};
  QPushButton * edit_entry_button_{nullptr};
  QPushButton * edit_profile_button_{nullptr};
  QTimer * refresh_timer_{nullptr};
  std::shared_ptr<RosAdapter> ros_adapter_;
};

}  // namespace picker_studio
