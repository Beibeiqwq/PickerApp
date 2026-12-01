#pragma once

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <QWidget>

#include "picker_studio/codec/ini_config_document.hpp"
#include "picker_studio/codec/yaml_config_document.hpp"
#include "picker_studio/service/config_catalog.hpp"

class QLabel;
class QPushButton;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace picker_studio
{

class ParameterManagerWidget : public QWidget
{
public:
  using DedicatedConfigHandler =
    std::function<bool(const std::string & filepath, const std::string & action, std::string & error)>;

  explicit ParameterManagerWidget(QWidget * parent = nullptr);

  void setDedicatedConfigHandler(DedicatedConfigHandler handler);
  void refreshCatalog();
  bool saveCurrent(std::string & error);
  bool saveAll(std::string & error);
  void openPath(const std::string & filepath);

private:
  void populateCatalogTree();
  void showEntry(const ConfigEntry & entry);
  void showYamlEntry(const ConfigEntry & entry);
  void showIniEntry(const ConfigEntry & entry);
  void showDedicatedEntry(const ConfigEntry & entry);
  bool persistCurrentEditorState(std::string & error);
  bool updateYamlDocumentFromEditor(const ConfigEntry & entry, std::string & error);
  bool updateIniDocumentFromEditor(const ConfigEntry & entry);
  void populateYamlEditor(const YamlConfigDocument & document);
  void populateIniEditor(const IniConfigDocument & document);
  QTreeWidgetItem * createYamlItem(const YamlConfigItem & item);
  YamlConfigItem createYamlConfigItem(const QTreeWidgetItem * item, std::string & error) const;
  QTreeWidgetItem * createIniSectionItem(const IniConfigSection & section);
  IniConfigSection createIniSection(const QTreeWidgetItem * item) const;
  const ConfigEntry * findEntryByPath(const std::string & filepath) const;
  void markDirty(const std::string & filepath);
  void clearDirty(const std::string & filepath);
  void updateStatusLabel();

  ConfigCatalog catalog_;
  std::vector<ConfigEntry> entries_;
  std::unordered_map<std::string, YamlConfigDocument> yaml_documents_;
  std::unordered_map<std::string, IniConfigDocument> ini_documents_;
  std::unordered_set<std::string> dirty_files_;
  std::optional<ConfigEntry> current_entry_;
  DedicatedConfigHandler dedicated_config_handler_;

  QPushButton * refresh_button_{nullptr};
  QPushButton * save_current_button_{nullptr};
  QPushButton * save_all_button_{nullptr};
  QLabel * status_label_{nullptr};
  QTreeWidget * catalog_tree_{nullptr};
  QStackedWidget * editor_stack_{nullptr};
  QWidget * empty_page_{nullptr};
  QTreeWidget * yaml_tree_{nullptr};
  QTreeWidget * ini_tree_{nullptr};
  QWidget * dedicated_page_{nullptr};
  QLabel * dedicated_title_label_{nullptr};
  QLabel * dedicated_description_label_{nullptr};
  QPushButton * dedicated_open_button_{nullptr};
  QPushButton * dedicated_save_button_{nullptr};
};

}  // namespace picker_studio
