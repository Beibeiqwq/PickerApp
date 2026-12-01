#pragma once

#include <QPushButton>
#include <QTableWidget>
#include <QWidget>

#include "picker_studio/model/bt_task_model.hpp"
#include "picker_studio/model/route_graph_model.hpp"

class QTableWidgetItem;
class QLabel;

namespace picker_studio
{

class BtTaskEditorWidget : public QWidget
{
  Q_OBJECT

public:
  explicit BtTaskEditorWidget(QWidget * parent = nullptr);

  void setRouteGraph(const RouteGraphModel & route_graph);
  void setCurrentFile(const QString & filepath);
  void setTaskTable(const BtTaskTableModel & model);
  void replaceWithGeneratedTasks(const BtTaskTableModel & model);
  BtTaskTableModel taskTable() const;

signals:
  void loadRequested(const QString & filepath);
  void exportRequested();
  void saveCurrentFileRequested();
  void refreshCurrentFileRequested();

private:
  void addTask();
  void removeSelectedTasks();
  void handleItemChanged(QTableWidgetItem * item);
  void syncPassagewayFromGoalId(int row);
  void chooseFile();

  QTableWidget * table_{nullptr};
  QLabel * current_file_label_{nullptr};
  QPushButton * add_task_button_{nullptr};
  QPushButton * remove_task_button_{nullptr};
  QPushButton * refresh_current_file_button_{nullptr};
  QPushButton * export_button_{nullptr};
  QPushButton * save_current_file_button_{nullptr};
  RouteGraphModel route_graph_;
};

}  // namespace picker_studio
