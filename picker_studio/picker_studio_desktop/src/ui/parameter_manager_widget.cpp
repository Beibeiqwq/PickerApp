#include "picker_studio/ui/parameter_manager_widget.hpp"

#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace picker_studio
{

namespace
{

QString kindDescription(const ConfigEntryKind kind)
{
  switch (kind) {
    case ConfigEntryKind::DedicatedRouteGraph:
      return "该文件通过“路网编辑”专用页管理。";
    case ConfigEntryKind::DedicatedBtTask:
      return "该文件通过“BT任务”专用页管理。";
    case ConfigEntryKind::DedicatedRfidRecovery:
    case ConfigEntryKind::DedicatedLaunchConfig:
      return "该文件通过“启动配置”专用页管理。";
    case ConfigEntryKind::Ini:
      return "INI/CFG 结构化配置";
    case ConfigEntryKind::Yaml:
    default:
      return "YAML 结构化配置";
  }
}

}  // namespace

ParameterManagerWidget::ParameterManagerWidget(QWidget * parent)
: QWidget(parent),
  catalog_(ConfigCatalog::defaultRootPath())
{
  auto * layout = new QVBoxLayout(this);

  auto * button_layout = new QHBoxLayout();
  refresh_button_ = new QPushButton("刷新列表", this);
  save_current_button_ = new QPushButton("保存当前文件", this);
  save_all_button_ = new QPushButton("保存全部已修改文件", this);
  status_label_ = new QLabel(this);
  status_label_->setWordWrap(true);
  button_layout->addWidget(refresh_button_);
  button_layout->addWidget(save_current_button_);
  button_layout->addWidget(save_all_button_);
  button_layout->addWidget(status_label_, 1);
  layout->addLayout(button_layout);

  auto * splitter = new QSplitter(this);
  catalog_tree_ = new QTreeWidget(this);
  catalog_tree_->setHeaderLabel("参数文件");
  splitter->addWidget(catalog_tree_);

  editor_stack_ = new QStackedWidget(this);

  empty_page_ = new QWidget(this);
  auto * empty_layout = new QVBoxLayout(empty_page_);
  empty_layout->addWidget(new QLabel("请选择左侧参数文件。", empty_page_));
  editor_stack_->addWidget(empty_page_);

  yaml_tree_ = new QTreeWidget(this);
  yaml_tree_->setColumnCount(2);
  yaml_tree_->setHeaderLabels({"字段", "值"});
  yaml_tree_->header()->setSectionResizeMode(QHeaderView::Stretch);
  editor_stack_->addWidget(yaml_tree_);

  ini_tree_ = new QTreeWidget(this);
  ini_tree_->setColumnCount(2);
  ini_tree_->setHeaderLabels({"键", "值"});
  ini_tree_->header()->setSectionResizeMode(QHeaderView::Stretch);
  editor_stack_->addWidget(ini_tree_);

  dedicated_page_ = new QWidget(this);
  auto * dedicated_layout = new QVBoxLayout(dedicated_page_);
  dedicated_title_label_ = new QLabel(dedicated_page_);
  dedicated_description_label_ = new QLabel(dedicated_page_);
  dedicated_description_label_->setWordWrap(true);
  dedicated_open_button_ = new QPushButton("打开专用页", dedicated_page_);
  dedicated_save_button_ = new QPushButton("将专用页内容保存回文件", dedicated_page_);
  dedicated_layout->addWidget(dedicated_title_label_);
  dedicated_layout->addWidget(dedicated_description_label_);
  dedicated_layout->addWidget(dedicated_open_button_);
  dedicated_layout->addWidget(dedicated_save_button_);
  dedicated_layout->addStretch(1);
  editor_stack_->addWidget(dedicated_page_);

  splitter->addWidget(editor_stack_);
  splitter->setStretchFactor(1, 1);
  layout->addWidget(splitter, 1);

  connect(refresh_button_, &QPushButton::clicked, this, [this]() { refreshCatalog(); });
  connect(save_current_button_, &QPushButton::clicked, this, [this]() {
    std::string error;
    if (!saveCurrent(error)) {
      QMessageBox::warning(this, "保存失败", QString::fromStdString(error));
      return;
    }
    QMessageBox::information(this, "保存完成", "当前文件已保存");
  });
  connect(save_all_button_, &QPushButton::clicked, this, [this]() {
    std::string error;
    if (!saveAll(error)) {
      QMessageBox::warning(this, "保存失败", QString::fromStdString(error));
      return;
    }
    QMessageBox::information(this, "保存完成", "已修改文件全部保存完成");
  });
  connect(catalog_tree_, &QTreeWidget::itemSelectionChanged, this, [this]() {
    const auto selected_items = catalog_tree_->selectedItems();
    if (selected_items.empty()) {
      return;
    }
    const auto filepath = selected_items.front()->data(0, Qt::UserRole).toString().toStdString();
    if (filepath.empty()) {
      return;
    }
    const auto * entry = findEntryByPath(filepath);
    if (entry != nullptr) {
      showEntry(*entry);
    }
  });
  connect(yaml_tree_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *, int column) {
    if (column != 1 || !current_entry_ || current_entry_->kind != ConfigEntryKind::Yaml) {
      return;
    }
    markDirty(current_entry_->absolute_path);
  });
  connect(ini_tree_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem * item, int column) {
    if (column != 1 || item->parent() == nullptr || !current_entry_ ||
      current_entry_->kind != ConfigEntryKind::Ini)
    {
      return;
    }
    markDirty(current_entry_->absolute_path);
  });
  connect(dedicated_open_button_, &QPushButton::clicked, this, [this]() {
    if (!current_entry_ || dedicated_config_handler_ == nullptr) {
      return;
    }
    std::string error;
    if (!dedicated_config_handler_(current_entry_->absolute_path, "open", error)) {
      QMessageBox::warning(this, "打开失败", QString::fromStdString(error));
      return;
    }
  });
  connect(dedicated_save_button_, &QPushButton::clicked, this, [this]() {
    if (!current_entry_) {
      return;
    }
    std::string error;
    if (!saveCurrent(error)) {
      QMessageBox::warning(this, "保存失败", QString::fromStdString(error));
      return;
    }
    QMessageBox::information(this, "保存完成", "专用页内容已写回文件");
  });

  refreshCatalog();
}

void ParameterManagerWidget::setDedicatedConfigHandler(DedicatedConfigHandler handler)
{
  dedicated_config_handler_ = std::move(handler);
}

void ParameterManagerWidget::refreshCatalog()
{
  std::string error;
  if (!persistCurrentEditorState(error)) {
    QMessageBox::warning(this, "缓存失败", QString::fromStdString(error));
  }

  entries_ = catalog_.scan(error);
  if (!error.empty()) {
    QMessageBox::warning(this, "扫描失败", QString::fromStdString(error));
  }

  populateCatalogTree();
  updateStatusLabel();
}

bool ParameterManagerWidget::saveCurrent(std::string & error)
{
  if (!current_entry_) {
    error = "当前没有选中的参数文件";
    return false;
  }

  switch (current_entry_->kind) {
    case ConfigEntryKind::Yaml:
      if (!updateYamlDocumentFromEditor(*current_entry_, error)) {
        return false;
      }
      if (!yaml_documents_[current_entry_->absolute_path].saveToFile(current_entry_->absolute_path, error)) {
        return false;
      }
      clearDirty(current_entry_->absolute_path);
      return true;
    case ConfigEntryKind::Ini:
      if (!updateIniDocumentFromEditor(*current_entry_)) {
        error = "同步 CFG 编辑器状态失败";
        return false;
      }
      if (!ini_documents_[current_entry_->absolute_path].saveToFile(current_entry_->absolute_path, error)) {
        return false;
      }
      clearDirty(current_entry_->absolute_path);
      return true;
    case ConfigEntryKind::DedicatedRouteGraph:
    case ConfigEntryKind::DedicatedBtTask:
    case ConfigEntryKind::DedicatedRfidRecovery:
    case ConfigEntryKind::DedicatedLaunchConfig:
      if (dedicated_config_handler_ == nullptr) {
        error = "未注册专用页处理器";
        return false;
      }
      return dedicated_config_handler_(current_entry_->absolute_path, "save", error);
  }

  error = "未知配置文件类型";
  return false;
}

bool ParameterManagerWidget::saveAll(std::string & error)
{
  if (!persistCurrentEditorState(error)) {
    return false;
  }

  for (const auto & filepath : dirty_files_) {
    const auto * entry = findEntryByPath(filepath);
    if (entry == nullptr) {
      continue;
    }
    switch (entry->kind) {
      case ConfigEntryKind::Yaml:
        if (!yaml_documents_[filepath].saveToFile(filepath, error)) {
          return false;
        }
        break;
      case ConfigEntryKind::Ini:
        if (!ini_documents_[filepath].saveToFile(filepath, error)) {
          return false;
        }
        break;
      case ConfigEntryKind::DedicatedRouteGraph:
      case ConfigEntryKind::DedicatedBtTask:
      case ConfigEntryKind::DedicatedRfidRecovery:
      case ConfigEntryKind::DedicatedLaunchConfig:
        if (entry->kind == ConfigEntryKind::DedicatedLaunchConfig) {
          if (dedicated_config_handler_ == nullptr) {
            error = "未注册专用页处理器";
            return false;
          }
          if (!dedicated_config_handler_(filepath, "save", error)) {
            return false;
          }
        }
        break;
    }
  }

  dirty_files_.clear();
  updateStatusLabel();
  return true;
}

void ParameterManagerWidget::openPath(const std::string & filepath)
{
  for (int i = 0; i < catalog_tree_->topLevelItemCount(); ++i) {
    auto * group_item = catalog_tree_->topLevelItem(i);
    for (int j = 0; j < group_item->childCount(); ++j) {
      auto * entry_item = group_item->child(j);
      if (entry_item->data(0, Qt::UserRole).toString().toStdString() == filepath) {
        catalog_tree_->setCurrentItem(entry_item);
        const auto * entry = findEntryByPath(filepath);
        if (entry != nullptr) {
          showEntry(*entry);
        }
        return;
      }
    }
  }
}

void ParameterManagerWidget::populateCatalogTree()
{
  catalog_tree_->clear();
  std::string current_path = current_entry_ ? current_entry_->absolute_path : "";
  QString current_group;
  QTreeWidgetItem * group_item = nullptr;

  for (const auto & entry : entries_) {
    if (current_group != QString::fromStdString(entry.group_name)) {
      current_group = QString::fromStdString(entry.group_name);
      group_item = new QTreeWidgetItem(catalog_tree_);
      group_item->setText(0, current_group);
      group_item->setFlags(Qt::ItemIsEnabled);
    }

    auto * entry_item = new QTreeWidgetItem(group_item);
    entry_item->setText(0, QString::fromStdString(entry.relative_path));
    entry_item->setData(0, Qt::UserRole, QString::fromStdString(entry.absolute_path));
    if (entry.absolute_path == current_path) {
      catalog_tree_->setCurrentItem(entry_item);
    }
  }
  catalog_tree_->expandAll();
}

void ParameterManagerWidget::showEntry(const ConfigEntry & entry)
{
  std::string error;
  if (!persistCurrentEditorState(error)) {
    QMessageBox::warning(this, "切换失败", QString::fromStdString(error));
    return;
  }

  current_entry_ = entry;
  switch (entry.kind) {
    case ConfigEntryKind::Yaml:
      showYamlEntry(entry);
      break;
    case ConfigEntryKind::Ini:
      showIniEntry(entry);
      break;
    case ConfigEntryKind::DedicatedRouteGraph:
    case ConfigEntryKind::DedicatedBtTask:
    case ConfigEntryKind::DedicatedRfidRecovery:
    case ConfigEntryKind::DedicatedLaunchConfig:
      if (entry.kind == ConfigEntryKind::DedicatedLaunchConfig) {
        if (dedicated_config_handler_ == nullptr) {
          QMessageBox::warning(this, "打开失败", "未注册专用页处理器");
          current_entry_.reset();
          editor_stack_->setCurrentWidget(empty_page_);
          return;
        }
        std::string handler_error;
        if (!dedicated_config_handler_(entry.absolute_path, "open", handler_error)) {
          QMessageBox::warning(this, "打开失败", QString::fromStdString(handler_error));
          current_entry_.reset();
          editor_stack_->setCurrentWidget(empty_page_);
          return;
        }
        updateStatusLabel();
        return;
      }
      showDedicatedEntry(entry);
      break;
  }
  updateStatusLabel();
}

void ParameterManagerWidget::showYamlEntry(const ConfigEntry & entry)
{
  if (yaml_documents_.count(entry.absolute_path) == 0U) {
    std::string error;
    YamlConfigDocument document;
    if (!document.loadFromFile(entry.absolute_path, error)) {
      QMessageBox::warning(this, "打开失败", QString::fromStdString(error));
      current_entry_.reset();
      editor_stack_->setCurrentWidget(empty_page_);
      return;
    }
    yaml_documents_[entry.absolute_path] = document;
  }

  populateYamlEditor(yaml_documents_[entry.absolute_path]);
  editor_stack_->setCurrentWidget(yaml_tree_);
}

void ParameterManagerWidget::showIniEntry(const ConfigEntry & entry)
{
  if (ini_documents_.count(entry.absolute_path) == 0U) {
    std::string error;
    IniConfigDocument document;
    if (!document.loadFromFile(entry.absolute_path, error)) {
      QMessageBox::warning(this, "打开失败", QString::fromStdString(error));
      current_entry_.reset();
      editor_stack_->setCurrentWidget(empty_page_);
      return;
    }
    ini_documents_[entry.absolute_path] = document;
  }

  populateIniEditor(ini_documents_[entry.absolute_path]);
  editor_stack_->setCurrentWidget(ini_tree_);
}

void ParameterManagerWidget::showDedicatedEntry(const ConfigEntry & entry)
{
  dedicated_title_label_->setText(QString::fromStdString(entry.relative_path));
  dedicated_description_label_->setText(kindDescription(entry.kind));
  editor_stack_->setCurrentWidget(dedicated_page_);
}

bool ParameterManagerWidget::persistCurrentEditorState(std::string & error)
{
  if (!current_entry_) {
    return true;
  }

  switch (current_entry_->kind) {
    case ConfigEntryKind::Yaml:
      return updateYamlDocumentFromEditor(*current_entry_, error);
    case ConfigEntryKind::Ini:
      return updateIniDocumentFromEditor(*current_entry_);
    case ConfigEntryKind::DedicatedRouteGraph:
    case ConfigEntryKind::DedicatedBtTask:
    case ConfigEntryKind::DedicatedRfidRecovery:
    case ConfigEntryKind::DedicatedLaunchConfig:
      return true;
  }
  return true;
}

bool ParameterManagerWidget::updateYamlDocumentFromEditor(
  const ConfigEntry & entry,
  std::string & error)
{
  if (editor_stack_->currentWidget() != yaml_tree_ || yaml_documents_.count(entry.absolute_path) == 0U) {
    return true;
  }

  std::vector<YamlConfigItem> items;
  for (int i = 0; i < yaml_tree_->topLevelItemCount(); ++i) {
    items.push_back(createYamlConfigItem(yaml_tree_->topLevelItem(i), error));
    if (!error.empty()) {
      return false;
    }
  }
  yaml_documents_[entry.absolute_path].setItems(std::move(items));
  return true;
}

bool ParameterManagerWidget::updateIniDocumentFromEditor(const ConfigEntry & entry)
{
  if (editor_stack_->currentWidget() != ini_tree_ || ini_documents_.count(entry.absolute_path) == 0U) {
    return true;
  }

  std::vector<IniConfigSection> sections;
  for (int i = 0; i < ini_tree_->topLevelItemCount(); ++i) {
    sections.push_back(createIniSection(ini_tree_->topLevelItem(i)));
  }
  ini_documents_[entry.absolute_path].setSections(std::move(sections));
  return true;
}

void ParameterManagerWidget::populateYamlEditor(const YamlConfigDocument & document)
{
  yaml_tree_->blockSignals(true);
  yaml_tree_->clear();
  for (const auto & item : document.items()) {
    yaml_tree_->addTopLevelItem(createYamlItem(item));
  }
  yaml_tree_->expandAll();
  yaml_tree_->blockSignals(false);
}

void ParameterManagerWidget::populateIniEditor(const IniConfigDocument & document)
{
  ini_tree_->blockSignals(true);
  ini_tree_->clear();
  for (const auto & section : document.sections()) {
    ini_tree_->addTopLevelItem(createIniSectionItem(section));
  }
  ini_tree_->expandAll();
  ini_tree_->blockSignals(false);
}

QTreeWidgetItem * ParameterManagerWidget::createYamlItem(const YamlConfigItem & item)
{
  auto * tree_item = new QTreeWidgetItem();
  tree_item->setText(0, QString::fromStdString(item.key));
  if (item.children.empty()) {
    tree_item->setText(1, QString::fromStdString(item.value));
    tree_item->setFlags(tree_item->flags() | Qt::ItemIsEditable);
  }
  for (const auto & child : item.children) {
    tree_item->addChild(createYamlItem(child));
  }
  return tree_item;
}

YamlConfigItem ParameterManagerWidget::createYamlConfigItem(
  const QTreeWidgetItem * item,
  std::string & error) const
{
  YamlConfigItem config_item;
  config_item.key = item->text(0).toStdString();
  if (item->childCount() == 0) {
    config_item.value = item->text(1).toStdString();
    return config_item;
  }

  for (int i = 0; i < item->childCount(); ++i) {
    config_item.children.push_back(createYamlConfigItem(item->child(i), error));
    if (!error.empty()) {
      return config_item;
    }
  }
  return config_item;
}

QTreeWidgetItem * ParameterManagerWidget::createIniSectionItem(const IniConfigSection & section)
{
  auto * section_item = new QTreeWidgetItem();
  section_item->setText(0, QString::fromStdString(section.name));
  section_item->setFlags(Qt::ItemIsEnabled);
  for (const auto & entry : section.entries) {
    auto * entry_item = new QTreeWidgetItem(section_item);
    entry_item->setText(0, QString::fromStdString(entry.key));
    entry_item->setText(1, QString::fromStdString(entry.value));
    entry_item->setFlags(entry_item->flags() | Qt::ItemIsEditable);
  }
  return section_item;
}

IniConfigSection ParameterManagerWidget::createIniSection(const QTreeWidgetItem * item) const
{
  IniConfigSection section;
  section.name = item->text(0).toStdString();
  for (int i = 0; i < item->childCount(); ++i) {
    const auto * entry_item = item->child(i);
    section.entries.push_back(
      IniConfigEntry{
        entry_item->text(0).toStdString(),
        entry_item->text(1).toStdString()});
  }
  return section;
}

const ConfigEntry * ParameterManagerWidget::findEntryByPath(const std::string & filepath) const
{
  for (const auto & entry : entries_) {
    if (entry.absolute_path == filepath) {
      return &entry;
    }
  }
  return nullptr;
}

void ParameterManagerWidget::markDirty(const std::string & filepath)
{
  dirty_files_.insert(filepath);
  updateStatusLabel();
}

void ParameterManagerWidget::clearDirty(const std::string & filepath)
{
  dirty_files_.erase(filepath);
  updateStatusLabel();
}

void ParameterManagerWidget::updateStatusLabel()
{
  QString text = QString("配置根目录: %1").arg(QString::fromStdString(catalog_.rootPath()));
  if (!dirty_files_.empty()) {
    text += QString(" | 已修改: %1").arg(static_cast<int>(dirty_files_.size()));
  }
  if (current_entry_) {
    text += QString(" | 当前: %1").arg(QString::fromStdString(current_entry_->relative_path));
  }
  status_label_->setText(text);
}

}  // namespace picker_studio
