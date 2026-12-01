#include "picker_studio/ui/passageway_editor_widget.hpp"

#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace picker_studio
{

namespace
{

QTableWidgetItem * createCheckItem(const bool checked)
{
  auto * item = new QTableWidgetItem();
  item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
  return item;
}

int itemInt(const QTableWidget * table, const int row, const int column, const int default_value = 0)
{
  const auto * item = table->item(row, column);
  return item ? item->text().toInt() : default_value;
}

bool itemChecked(const QTableWidget * table, const int row, const int column)
{
  const auto * item = table->item(row, column);
  return item && item->checkState() == Qt::Checked;
}

}  // namespace

PassagewayEditorWidget::PassagewayEditorWidget(QWidget * parent)
: QWidget(parent)
{
  auto * layout = new QVBoxLayout(this);
  auto * top_layout = new QHBoxLayout();
  top_layout->addWidget(new QLabel("通道数", this));
  passageway_count_spin_ = new QSpinBox(this);
  passageway_count_spin_->setRange(0, 64);
  top_layout->addWidget(passageway_count_spin_);
  top_layout->addWidget(new QLabel("通道偏航角", this));
  passageway_yaw_spin_ = new QDoubleSpinBox(this);
  passageway_yaw_spin_->setRange(-360.0, 360.0);
  passageway_yaw_spin_->setDecimals(3);
  top_layout->addWidget(passageway_yaw_spin_);
  export_button_ = new QPushButton("导出通道配置", this);
  top_layout->addWidget(export_button_);
  top_layout->addStretch(1);
  layout->addLayout(top_layout);

  table_ = new QTableWidget(this);
  table_->setColumnCount(12);
  table_->setHorizontalHeaderLabels({
    "通道号", "宽度", "左货架", "右货架", "左层数", "右层数",
    "左H1/H2/H3", "右H1/H2/H3", "左槽高", "右槽高", "左深度", "右深度"
  });
  table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  layout->addWidget(table_);

  connect(passageway_count_spin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int count) {
    syncRowCount(count);
  });
  connect(export_button_, &QPushButton::clicked, this, [this]() { emit exportRequested(); });
}

void PassagewayEditorWidget::setPassageways(
  const std::vector<PassagewayModel> & passageways,
  const double passageway_yaw)
{
  const QSignalBlocker blocker(passageway_count_spin_);
  passageway_count_spin_->setValue(static_cast<int>(passageways.size()));
  passageway_yaw_spin_->setValue(passageway_yaw);
  syncRowCount(static_cast<int>(passageways.size()));

  for (int row = 0; row < static_cast<int>(passageways.size()); ++row) {
    const auto & passageway = passageways[static_cast<std::size_t>(row)];
    table_->setItem(row, 0, new QTableWidgetItem(QString::number(passageway.index)));
    table_->setItem(row, 1, new QTableWidgetItem(QString::number(passageway.width)));
    table_->setItem(row, 2, createCheckItem(passageway.left_shelf.enabled));
    table_->setItem(row, 3, createCheckItem(passageway.right_shelf.enabled));
    table_->setItem(row, 4, new QTableWidgetItem(QString::number(passageway.left_shelf.layer_count)));
    table_->setItem(row, 5, new QTableWidgetItem(QString::number(passageway.right_shelf.layer_count)));
    table_->setItem(row, 6, new QTableWidgetItem(QString("%1/%2/%3")
      .arg(passageway.left_shelf.layer_heights[0])
      .arg(passageway.left_shelf.layer_heights[1])
      .arg(passageway.left_shelf.layer_heights[2])));
    table_->setItem(row, 7, new QTableWidgetItem(QString("%1/%2/%3")
      .arg(passageway.right_shelf.layer_heights[0])
      .arg(passageway.right_shelf.layer_heights[1])
      .arg(passageway.right_shelf.layer_heights[2])));
    table_->setItem(row, 8, new QTableWidgetItem(QString("%1/%2/%3")
      .arg(passageway.left_shelf.food_trough_heights[0])
      .arg(passageway.left_shelf.food_trough_heights[1])
      .arg(passageway.left_shelf.food_trough_heights[2])));
    table_->setItem(row, 9, new QTableWidgetItem(QString("%1/%2/%3")
      .arg(passageway.right_shelf.food_trough_heights[0])
      .arg(passageway.right_shelf.food_trough_heights[1])
      .arg(passageway.right_shelf.food_trough_heights[2])));
    table_->setItem(row, 10, new QTableWidgetItem(QString("%1/%2/%3")
      .arg(passageway.left_shelf.near_depths[0])
      .arg(passageway.left_shelf.near_depths[1])
      .arg(passageway.left_shelf.near_depths[2])));
    table_->setItem(row, 11, new QTableWidgetItem(QString("%1/%2/%3")
      .arg(passageway.right_shelf.near_depths[0])
      .arg(passageway.right_shelf.near_depths[1])
      .arg(passageway.right_shelf.near_depths[2])));
  }
}

std::vector<PassagewayModel> PassagewayEditorWidget::passageways() const
{
  std::vector<PassagewayModel> passageways;
  passageways.reserve(static_cast<std::size_t>(table_->rowCount()));
  for (int row = 0; row < table_->rowCount(); ++row) {
    PassagewayModel passageway;
    passageway.index = itemInt(table_, row, 0, row + 1);
    passageway.width = itemInt(table_, row, 1, 1000);
    passageway.left_shelf.enabled = itemChecked(table_, row, 2);
    passageway.right_shelf.enabled = itemChecked(table_, row, 3);
    passageway.left_shelf.layer_count = itemInt(table_, row, 4, 0);
    passageway.right_shelf.layer_count = itemInt(table_, row, 5, 0);

    const auto fill_triplet = [](const QString & text, std::array<int, 3> & output) {
        const auto parts = text.split('/');
        for (int i = 0; i < 3; ++i) {
          output[static_cast<std::size_t>(i)] =
            i < parts.size() ? parts[i].trimmed().toInt() : 0;
        }
      };

    fill_triplet(table_->item(row, 6) ? table_->item(row, 6)->text() : "", passageway.left_shelf.layer_heights);
    fill_triplet(table_->item(row, 7) ? table_->item(row, 7)->text() : "", passageway.right_shelf.layer_heights);
    fill_triplet(table_->item(row, 8) ? table_->item(row, 8)->text() : "", passageway.left_shelf.food_trough_heights);
    fill_triplet(table_->item(row, 9) ? table_->item(row, 9)->text() : "", passageway.right_shelf.food_trough_heights);
    fill_triplet(table_->item(row, 10) ? table_->item(row, 10)->text() : "", passageway.left_shelf.near_depths);
    fill_triplet(table_->item(row, 11) ? table_->item(row, 11)->text() : "", passageway.right_shelf.near_depths);
    normalizePassageway(passageway);
    passageways.push_back(passageway);
  }
  return passageways;
}

int PassagewayEditorWidget::passagewayCount() const
{
  return passageway_count_spin_->value();
}

double PassagewayEditorWidget::passagewayYaw() const
{
  return passageway_yaw_spin_->value();
}

void PassagewayEditorWidget::syncRowCount(const int count)
{
  const int old_count = table_->rowCount();
  table_->setRowCount(count);
  for (int row = old_count; row < count; ++row) {
    table_->setItem(row, 0, new QTableWidgetItem(QString::number(row + 1)));
    table_->setItem(row, 1, new QTableWidgetItem("1000"));
    table_->setItem(row, 2, createCheckItem(true));
    table_->setItem(row, 3, createCheckItem(true));
    table_->setItem(row, 4, new QTableWidgetItem("3"));
    table_->setItem(row, 5, new QTableWidgetItem("3"));
    table_->setItem(row, 6, new QTableWidgetItem("370/770/1170"));
    table_->setItem(row, 7, new QTableWidgetItem("370/770/1170"));
    table_->setItem(row, 8, new QTableWidgetItem("370/0/0"));
    table_->setItem(row, 9, new QTableWidgetItem("370/0/0"));
    table_->setItem(row, 10, new QTableWidgetItem("0/0/0"));
    table_->setItem(row, 11, new QTableWidgetItem("0/0/0"));
  }
}

}  // namespace picker_studio
