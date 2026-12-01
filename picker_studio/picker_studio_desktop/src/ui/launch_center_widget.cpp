#include "picker_studio/ui/launch_center_widget.hpp"

#include <algorithm>
#include <filesystem>

#include "picker_studio/service/project_paths.hpp"

#include <QComboBox>
#include <QCheckBox>
#include <QDateTime>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QInputDialog>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace picker_studio
{

namespace
{
QString stateText(const ManagedProcessState state)
{
  switch (state) {
    case ManagedProcessState::Starting: return "启动中";
    case ManagedProcessState::Running: return "受管运行中";
    case ManagedProcessState::Stopping: return "停止中";
    case ManagedProcessState::Stopped:
    default: return "未运行";
  }
}

QTableWidgetItem * readonlyItem(const QString & value)
{
  auto * item = new QTableWidgetItem(value);
  item->setFlags(item->flags() & ~Qt::ItemIsEditable);
  return item;
}
}  // namespace

LaunchCenterWidget::LaunchCenterWidget(
  QWidget * parent, std::shared_ptr<RosAdapter> ros_adapter)
: QWidget(parent),
  workspace_root_(ControlCenterCatalogLoader::defaultWorkspaceRoot()),
  catalog_loader_(workspace_root_), process_service_(workspace_root_, this),
  ros_adapter_(std::move(ros_adapter))
{
  if (!ros_adapter_) {
    ros_adapter_ = std::make_shared<RosAdapter>();
  }
  process_service_.log_callback = [this](const std::string & id, const QString & text) {
    appendLog(id, text);
  };
  process_service_.state_callback = [this](const std::string &, ManagedProcessState) {
    updateEntryStates();
  };
  buildUi();
  loadCatalog();
  refresh_timer_ = new QTimer(this);
  refresh_timer_->setInterval(1500);
  connect(refresh_timer_, &QTimer::timeout, this, [this]() { refreshRosNodes(); });
  refresh_timer_->start();
}

LaunchCenterWidget::~LaunchCenterWidget()
{
  if (refresh_timer_) refresh_timer_->stop();
}

bool LaunchCenterWidget::anyManagedProcessRunning() const
{
  return process_service_.anyRunning();
}

void LaunchCenterWidget::buildUi()
{
  auto * layout = new QVBoxLayout(this);
  layout->setContentsMargins(20, 16, 20, 16);
  layout->setSpacing(12);

  auto * heading = new QLabel("启动中心", this);
  heading->setObjectName("pageTitle");
  layout->addWidget(heading);

  auto * profiles = new QGroupBox("快捷场景", this);
  profile_layout_ = new QGridLayout(profiles);
  profile_layout_->setHorizontalSpacing(10);
  layout->addWidget(profiles);
  auto * profile_tools = new QHBoxLayout();
  edit_profile_button_ = new QPushButton("编辑快捷场景", this);
  profile_tools->addWidget(edit_profile_button_);
  profile_tools->addStretch(1);
  layout->addLayout(profile_tools);

  auto * filters = new QHBoxLayout();
  category_combo_ = new QComboBox(this);
  category_combo_->setMinimumWidth(150);
  search_edit_ = new QLineEdit(this);
  search_edit_->setPlaceholderText("搜索入口、包、脚本或命令");
  search_edit_->setClearButtonEnabled(true);
  coverage_label_ = new QLabel(this);
  separate_terminal_checkbox_ = new QCheckBox("每个命令独立终端", this);
  separate_terminal_checkbox_->setChecked(true);
  scan_button_ = new QPushButton("扫描工作目录", this);
  edit_entry_button_ = new QPushButton("编辑选中入口", this);
  separate_terminal_checkbox_->setToolTip("快捷场景中的每个入口分别打开一个终端窗口；取消后使用总控中心后台日志");
  filters->addWidget(category_combo_);
  filters->addWidget(search_edit_, 1);
  filters->addWidget(separate_terminal_checkbox_);
  filters->addWidget(scan_button_);
  filters->addWidget(edit_entry_button_);
  filters->addWidget(coverage_label_);
  layout->addLayout(filters);

  auto * splitter = new QSplitter(Qt::Vertical, this);
  entry_table_ = new QTableWidget(splitter);
  entry_table_->setColumnCount(7);
  entry_table_->setHorizontalHeaderLabels({"分类", "入口", "类型", "状态", "风险", "命令", "操作"});
  entry_table_->verticalHeader()->setVisible(false);
  entry_table_->setAlternatingRowColors(true);
  entry_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  entry_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  entry_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  entry_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  entry_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  entry_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
  entry_table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
  entry_table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
  entry_table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::ResizeToContents);

  log_text_ = new QPlainTextEdit(splitter);
  log_text_->setReadOnly(true);
  log_text_->setPlaceholderText("启动输出与检查结果");
  log_text_->document()->setMaximumBlockCount(1500);
  splitter->addWidget(entry_table_);
  splitter->addWidget(log_text_);
  splitter->setStretchFactor(0, 3);
  splitter->setStretchFactor(1, 1);
  layout->addWidget(splitter, 1);

  connect(search_edit_, &QLineEdit::textChanged, this, [this]() { rebuildEntryTable(); });
  connect(category_combo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
    this, [this]() { rebuildEntryTable(); });
  connect(scan_button_, &QPushButton::clicked, this, [this]() { scanWorkspace(); });
  connect(edit_entry_button_, &QPushButton::clicked, this, [this]() { editSelectedEntry(); });
  connect(edit_profile_button_, &QPushButton::clicked, this, [this]() { editProfile(); });
}

void LaunchCenterWidget::loadCatalog()
{
  const std::string manifest =
    (ProjectPaths::packageConfigRoot() / "control_center.yaml").string();
  manifest_path_ = manifest;
  std::string error;
  if (!catalog_loader_.load(manifest, catalog_, error)) {
    coverage_label_->setText(QString::fromStdString(error));
    return;
  }
  category_combo_->clear();
  category_combo_->addItem("全部分类");
  std::set<std::string> categories;
  for (const auto & entry : catalog_.entries) categories.insert(entry.category);
  for (const auto & category : categories) category_combo_->addItem(QString::fromStdString(category));
  const auto coverage = catalog_loader_.validateCoverage(catalog_);
  coverage_label_->setText(coverage.empty() ?
    QString("已覆盖 %1 个入口").arg(catalog_.entries.size()) :
    QString("%1 个入口未登记").arg(coverage.size()));
  coverage_label_->setProperty("status", coverage.empty() ? "ok" : "warning");
  for (const auto & issue : coverage) appendLog("清单", QString::fromStdString(issue));
  buildProfiles();
  rebuildEntryTable();
}

void LaunchCenterWidget::scanWorkspace()
{
  std::string error;
  if (!catalog_loader_.scanWorkspace(catalog_, error)) {
    QMessageBox::warning(this, "扫描失败", QString::fromStdString(error));
    return;
  }
  if (!catalog_loader_.save(manifest_path_, catalog_, error)) {
    QMessageBox::warning(this, "保存失败", QString::fromStdString(error));
    return;
  }
  loadCatalog();
  coverage_label_->setText(QString("扫描完成，共 %1 个入口").arg(catalog_.entries.size()));
}

void LaunchCenterWidget::editSelectedEntry()
{
  const auto ranges = entry_table_->selectedRanges();
  if (ranges.empty()) return;
  const int row = ranges.front().topRow();
  const auto id_it = std::find_if(entry_rows_.begin(), entry_rows_.end(),
    [row](const auto & item) { return item.second == row; });
  if (id_it == entry_rows_.end()) return;
  auto entry_it = std::find_if(catalog_.entries.begin(), catalog_.entries.end(),
    [&id_it](const auto & entry) { return entry.id == id_it->first; });
  if (entry_it == catalog_.entries.end()) return;
  bool ok = false;
  const auto title = QInputDialog::getText(this, "编辑启动入口", "按钮名称", QLineEdit::Normal,
    QString::fromStdString(entry_it->title), &ok);
  if (!ok) return;
  entry_it->title = title.toStdString();
  std::string error;
  if (!catalog_loader_.save(manifest_path_, catalog_, error)) {
    QMessageBox::warning(this, "保存失败", QString::fromStdString(error));
    return;
  }
  rebuildEntryTable();
}

void LaunchCenterWidget::editProfile()
{
  if (catalog_.profiles.empty()) return;
  QStringList names;
  for (const auto & profile : catalog_.profiles) names << QString::fromStdString(profile.title);
  bool ok = false;
  const auto selected = QInputDialog::getItem(this, "编辑快捷场景", "场景", names, 0, false, &ok);
  if (!ok) return;
  const auto index = names.indexOf(selected);
  if (index < 0) return;
  auto & profile = catalog_.profiles[static_cast<std::size_t>(index)];
  const auto title = QInputDialog::getText(this, "编辑快捷场景", "按钮名称", QLineEdit::Normal,
    QString::fromStdString(profile.title), &ok);
  if (!ok) return;
  const auto entries = QInputDialog::getText(this, "编辑快捷场景", "入口 ID（逗号分隔）",
    QLineEdit::Normal, QString::fromStdString([&profile]() {
      std::string value;
      for (const auto & id : profile.entries) { if (!value.empty()) value += ","; value += id; }
      return value;
    }()), &ok);
  if (!ok) return;
  profile.title = title.toStdString();
  profile.entries.clear();
  for (const auto & item : entries.split(',', Qt::SkipEmptyParts)) profile.entries.push_back(item.trimmed().toStdString());
  std::string error;
  if (!catalog_loader_.save(manifest_path_, catalog_, error)) {
    QMessageBox::warning(this, "保存失败", QString::fromStdString(error));
    return;
  }
  loadCatalog();
}

void LaunchCenterWidget::buildProfiles()
{
  int index = 0;
  for (const auto & profile : catalog_.profiles) {
    auto * button = new QPushButton(QString::fromStdString(profile.title), this);
    button->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    button->setMinimumHeight(42);
    connect(button, &QPushButton::clicked, this, [this, profile]() { startProfile(profile); });
    profile_layout_->addWidget(button, index / 3, index % 3);
    ++index;
  }
}

void LaunchCenterWidget::rebuildEntryTable()
{
  entry_rows_.clear();
  entry_table_->setRowCount(0);
  const QString query = search_edit_->text().trimmed().toLower();
  for (const auto & entry : catalog_.entries) {
    if (category_combo_->currentIndex() > 0 &&
      category_combo_->currentText() != QString::fromStdString(entry.category)) continue;
    const QString haystack = QString::fromStdString(
      entry.title + " " + entry.package + " " + entry.executable + " " + entry.script + " " +
      entry.commandText(workspace_root_)).toLower();
    if (!query.isEmpty() && !haystack.contains(query)) continue;

    const int row = entry_table_->rowCount();
    entry_table_->insertRow(row);
    entry_rows_[entry.id] = row;
    entry_table_->setItem(row, 0, readonlyItem(QString::fromStdString(entry.category)));
    entry_table_->setItem(row, 1, readonlyItem(QString::fromStdString(entry.title)));
    entry_table_->setItem(row, 2, readonlyItem(QString::fromStdString(controlEntryKindName(entry.kind))));
    entry_table_->setItem(row, 3, readonlyItem("未运行"));
    entry_table_->setItem(row, 4, readonlyItem(QString::fromStdString(controlRiskName(entry.risk))));
    auto * command_item = readonlyItem(QString::fromStdString(entry.commandText(workspace_root_)));
    command_item->setToolTip(command_item->text());
    entry_table_->setItem(row, 5, command_item);

    auto * actions = new QWidget(entry_table_);
    auto * row_layout = new QHBoxLayout(actions);
    row_layout->setContentsMargins(2, 2, 2, 2);
    row_layout->setSpacing(4);
    auto * start = new QToolButton(actions);
    start->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    start->setToolTip("启动");
    start->setProperty("entryAction", "start");
    auto * stop = new QToolButton(actions);
    stop->setIcon(style()->standardIcon(QStyle::SP_MediaStop));
    stop->setToolTip("停止由总控中心启动的进程");
    stop->setProperty("entryAction", "stop");
    row_layout->addWidget(start);
    row_layout->addWidget(stop);
    if (entry.kind == ControlEntryKind::RosLaunch) {
      auto * args = new QToolButton(actions);
      args->setText("参数");
      args->setToolTip("查看 launch 参数");
      connect(args, &QToolButton::clicked, this, [this, entry]() { showLaunchArguments(entry); });
      row_layout->addWidget(args);
    }
    connect(start, &QToolButton::clicked, this, [this, id = entry.id]() { startEntry(id); });
    connect(stop, &QToolButton::clicked, this, [this, id = entry.id]() { stopEntry(id); });
    entry_table_->setCellWidget(row, 6, actions);
  }
  updateEntryStates();
}

void LaunchCenterWidget::updateEntryStates()
{
  for (const auto & entry : catalog_.entries) {
    const auto row_it = entry_rows_.find(entry.id);
    if (row_it == entry_rows_.end()) continue;
    const int row = row_it->second;
    const auto managed_state = process_service_.state(entry.id);
    const bool external = managed_state == ManagedProcessState::Stopped && isExternallyRunning(entry);
    entry_table_->item(row, 3)->setText(external ? "外部运行中" : stateText(managed_state));
    auto * actions = entry_table_->cellWidget(row, 6);
    const auto buttons = actions->findChildren<QToolButton *>();
    for (auto * button : buttons) {
      if (button->property("entryAction") == "start") {
        button->setEnabled(entry.enabled && entry.risk != ControlRisk::Disabled &&
          managed_state == ManagedProcessState::Stopped && !external);
      } else if (button->property("entryAction") == "stop") {
        button->setEnabled(managed_state != ManagedProcessState::Stopped);
      }
    }
  }
}

void LaunchCenterWidget::refreshRosNodes()
{
  if (!ros_adapter_ || !ros_adapter_->available()) return;
  ros_nodes_.clear();
  for (const auto & name : ros_adapter_->node()->get_node_names()) {
    ros_nodes_.insert(name);
    if (!name.empty() && name.front() == '/') ros_nodes_.insert(name.substr(1));
  }
  updateEntryStates();
}

void LaunchCenterWidget::startEntry(const std::string & id)
{
  const auto * entry = findEntry(id);
  if (!entry) return;
  if ((entry->kind == ControlEntryKind::BuildScript ||
    entry->kind == ControlEntryKind::PackageBuild) && process_service_.anyRunning())
  {
    QMessageBox::warning(this, "禁止构建", "总控中心仍有受管进程运行，请先停止后再构建。");
    return;
  }
  if (entry->risk == ControlRisk::Confirm && QMessageBox::question(
      this, "确认启动", QString("确认执行：\n%1").arg(
        QString::fromStdString(entry->commandText(workspace_root_)))) != QMessageBox::Yes) return;
  std::string error;
  if (!process_service_.start(*entry, error, separate_terminal_checkbox_->isChecked())) {
    QMessageBox::warning(this, "启动失败", QString::fromStdString(error));
  }
}

void LaunchCenterWidget::stopEntry(const std::string & id)
{
  process_service_.stop(id);
}

void LaunchCenterWidget::startProfile(const ControlProfile & profile)
{
  for (const auto & id : profile.entries) {
    const auto * entry = findEntry(id);
    if (!entry || isExternallyRunning(*entry)) continue;
    std::string error;
    if (!process_service_.start(*entry, error, separate_terminal_checkbox_->isChecked())) {
      QMessageBox::warning(this, "场景启动中止", QString::fromStdString(error));
      return;
    }
  }
}

void LaunchCenterWidget::showLaunchArguments(const ControlEntry & entry)
{
  auto * process = new QProcess(this);
  process->setProcessChannelMode(QProcess::MergedChannels);
  connect(process, &QProcess::readyReadStandardOutput, this, [this, process, id = entry.id]() {
    appendLog(id, QString::fromLocal8Bit(process->readAllStandardOutput()).trimmed());
  });
  connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), process,
    &QObject::deleteLater);
  appendLog(entry.id, "读取 launch 参数");
  process->start("ros2", {"launch", QString::fromStdString(entry.package),
    QString::fromStdString(entry.executable), "--show-args"});
}

void LaunchCenterWidget::appendLog(const std::string & id, const QString & text)
{
  if (text.isEmpty()) return;
  log_text_->appendPlainText(QString("[%1] [%2] %3")
    .arg(QDateTime::currentDateTime().toString("HH:mm:ss"), QString::fromStdString(id), text));
}

const ControlEntry * LaunchCenterWidget::findEntry(const std::string & id) const
{
  const auto found = std::find_if(catalog_.entries.begin(), catalog_.entries.end(),
    [&id](const auto & entry) {return entry.id == id;});
  return found == catalog_.entries.end() ? nullptr : &*found;
}

bool LaunchCenterWidget::isExternallyRunning(const ControlEntry & entry) const
{
  if (entry.expected_nodes.empty() || process_service_.state(entry.id) != ManagedProcessState::Stopped) {
    return false;
  }
  return std::all_of(entry.expected_nodes.begin(), entry.expected_nodes.end(),
    [this](const auto & node) {return ros_nodes_.count(node) > 0U || ros_nodes_.count("/" + node) > 0U;});
}

}  // namespace picker_studio
