#pragma once

#include <memory>
#include <string>
#include <vector>

#include <QMap>
#include <QString>
#include <QWidget>

#include "rcl_interfaces/srv/get_parameters.hpp"
#include "rcl_interfaces/srv/set_parameters.hpp"
#include "rclcpp/rclcpp.hpp"

#include "picker_studio/ui/ros_adapter.hpp"

class QComboBox;
class QLabel;
class QLineEdit;
class QTableWidget;

namespace picker_studio
{

struct NavControllerParamSpec
{
  const char * name;
  const char * label;
  bool boolean{false};
};

class NavControllerTunerWidget : public QWidget
{
public:
  explicit NavControllerTunerWidget(
    QWidget * parent = nullptr, std::shared_ptr<RosAdapter> ros_adapter = nullptr);

private:
  using GetParameters = rcl_interfaces::srv::GetParameters;
  using SetParameters = rcl_interfaces::srv::SetParameters;

  void buildUi();
  QString normalizeNodeName(QString node_name) const;
  QString serverNodeName() const;
  QString serviceName(const char * service) const;
  QString controllerId() const;
  std::string fullParamName(const NavControllerParamSpec & param) const;
  QString valueText(int row) const;
  void setValueText(int row, const QString & value);
  QString nav2ParamsFile() const;
  QString formatYamlDouble(double value) const;
  bool collectTableValues(QMap<QString, QString> & values);
  QString discoverControllerServer();
  void detectServerNode();
  void rebuildClients();
  bool waitForService(const rclcpp::ClientBase::SharedPtr & client, const QString & name);
  void readParams();
  void applyParams();
  void saveCurrentParamsToYaml();

  std::shared_ptr<RosAdapter> ros_adapter_;
  std::shared_ptr<rclcpp::Node> node_;
  rclcpp::Client<GetParameters>::SharedPtr get_client_;
  rclcpp::Client<SetParameters>::SharedPtr set_client_;
  QString initial_server_node_;
  QString initial_nav2_params_file_;
  QString current_server_node_;
  QLineEdit * server_node_editor_{nullptr};
  QLineEdit * params_file_editor_{nullptr};
  QComboBox * controller_combo_{nullptr};
  QLabel * status_label_{nullptr};
  QTableWidget * table_{nullptr};
};

}  // namespace picker_studio
