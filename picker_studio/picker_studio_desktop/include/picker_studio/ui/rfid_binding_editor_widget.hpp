#pragma once

#include <QPushButton>
#include <QTableWidget>
#include <QWidget>

#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "picker_studio/model/rfid_binding_model.hpp"
#include "picker_studio/model/route_graph_model.hpp"

class QLabel;

namespace picker_studio
{

class RfidTopicListener;

class RfidBindingEditorWidget : public QWidget
{
  Q_OBJECT

public:
  explicit RfidBindingEditorWidget(QWidget * parent = nullptr);
  ~RfidBindingEditorWidget() override;

  void setRouteGraph(const RouteGraphModel & route_graph);
  void setRfidTags(const std::vector<RfidTagModel> & tags);
  std::vector<RfidTagModel> rfidTags() const;
  std::vector<std::pair<std::string, std::string>> deletedRfidBindings() const;
  void clearDeletedRfidBindings();

signals:
  void exportRequested();
  void importRequested();
  void refreshCurrentFileRequested();

private:
  void addTag();
  void removeSelectedTags();
  void refreshDerivedColumns();
  void refreshDerivedColumnsForRow(int row);
  void setReadOnlyItem(int row, int column, const QString & text);
  void applyCurrentRfidToSelectedRow(const QString & value, const QString & topic_name);

  RouteGraphModel route_graph_;
  QString current_rfid_1_;
  QString current_rfid_2_;
  QTableWidget * table_{nullptr};
  QPushButton * add_tag_button_{nullptr};
  QPushButton * remove_tag_button_{nullptr};
  QLabel * current_rfid_1_label_{nullptr};
  QLabel * current_rfid_2_label_{nullptr};
  QPushButton * use_rfid_1_button_{nullptr};
  QPushButton * use_rfid_2_button_{nullptr};
  QPushButton * import_button_{nullptr};
  QPushButton * refresh_current_file_button_{nullptr};
  QPushButton * export_button_{nullptr};
  std::set<std::pair<std::string, std::string>> deleted_rfid_bindings_;
  std::unique_ptr<RfidTopicListener> rfid_topic_listener_;
};

}  // namespace picker_studio
