#include "picker_studio/codec/yaml_config_document.hpp"

#include <fstream>
#include <sstream>

#include <yaml-cpp/yaml.h>

namespace picker_studio
{

namespace
{

constexpr char kRootItemName[] = "__root__";

std::string trim(const std::string & value)
{
  const auto begin = value.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) {
    return "";
  }
  const auto end = value.find_last_not_of(" \t\r\n");
  return value.substr(begin, end - begin + 1U);
}

std::string emitInline(const YAML::Node & node)
{
  YAML::Emitter emitter;
  emitter.SetSeqFormat(YAML::Flow);
  emitter.SetMapFormat(YAML::Flow);
  emitter << node;
  return trim(emitter.c_str());
}

YamlConfigItem buildItem(const std::string & key, const YAML::Node & node)
{
  YamlConfigItem item;
  item.key = key;
  if (node.IsMap()) {
    for (const auto & child : node) {
      item.children.push_back(buildItem(child.first.as<std::string>(), child.second));
    }
  } else {
    item.value = emitInline(node);
  }
  return item;
}

YAML::Node buildNode(const YamlConfigItem & item, std::string & error)
{
  if (!item.children.empty()) {
    YAML::Node map(YAML::NodeType::Map);
    for (const auto & child : item.children) {
      map[child.key] = buildNode(child, error);
      if (!error.empty()) {
        return YAML::Node();
      }
    }
    return map;
  }

  try {
    if (item.value.empty()) {
      return YAML::Node(std::string(""));
    }
    return YAML::Load(item.value);
  } catch (const std::exception & ex) {
    error = "字段 '" + item.key + "' YAML 值非法: " + ex.what();
    return YAML::Node();
  }
}

}  // namespace

bool YamlConfigDocument::loadFromFile(const std::string & filepath, std::string & error)
{
  try {
    const YAML::Node root = YAML::LoadFile(filepath);
    items_.clear();
    if (root.IsMap()) {
      for (const auto & child : root) {
        items_.push_back(buildItem(child.first.as<std::string>(), child.second));
      }
      return true;
    }

    items_.push_back(buildItem(kRootItemName, root));
    return true;
  } catch (const std::exception & ex) {
    error = std::string("加载 YAML 失败: ") + ex.what();
    return false;
  }
}

bool YamlConfigDocument::saveToFile(const std::string & filepath, std::string & error) const
{
  try {
    YAML::Node root;
    if (items_.size() == 1U && items_.front().key == kRootItemName) {
      root = buildNode(items_.front(), error);
    } else {
      root = YAML::Node(YAML::NodeType::Map);
      for (const auto & item : items_) {
        root[item.key] = buildNode(item, error);
        if (!error.empty()) {
          return false;
        }
      }
    }

    YAML::Emitter emitter;
    emitter << root;
    std::ofstream output(filepath, std::ios::out | std::ios::trunc);
    if (!output.is_open()) {
      error = "无法写入文件: " + filepath;
      return false;
    }
    output << emitter.c_str() << '\n';
    return true;
  } catch (const std::exception & ex) {
    error = std::string("保存 YAML 失败: ") + ex.what();
    return false;
  }
}

const std::vector<YamlConfigItem> & YamlConfigDocument::items() const
{
  return items_;
}

void YamlConfigDocument::setItems(std::vector<YamlConfigItem> items)
{
  items_ = std::move(items);
}

}  // namespace picker_studio
