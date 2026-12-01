#pragma once

#include <QDoubleSpinBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QWidget>

#include <vector>

#include "picker_studio/model/passageway_model.hpp"

namespace picker_studio
{

class PassagewayEditorWidget : public QWidget
{
  Q_OBJECT

public:
  explicit PassagewayEditorWidget(QWidget * parent = nullptr);

  void setPassageways(
    const std::vector<PassagewayModel> & passageways,
    double passageway_yaw);

  std::vector<PassagewayModel> passageways() const;
  int passagewayCount() const;
  double passagewayYaw() const;

signals:
  void exportRequested();

private:
  void syncRowCount(int count);

  QSpinBox * passageway_count_spin_{nullptr};
  QDoubleSpinBox * passageway_yaw_spin_{nullptr};
  QTableWidget * table_{nullptr};
  QPushButton * export_button_{nullptr};
};

}  // namespace picker_studio
