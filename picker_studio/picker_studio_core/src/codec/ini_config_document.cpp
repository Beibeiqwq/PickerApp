#include "picker_studio/codec/ini_config_document.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>

namespace picker_studio
{

namespace
{

std::string trim(const std::string & value)
{
  std::size_t begin = 0;
  while (begin < value.size() && std::isspace(static_cast<unsigned char>(value[begin]))) {
    ++begin;
  }

  std::size_t end = value.size();
  while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1U]))) {
    --end;
  }
  return value.substr(begin, end - begin);
}

}  // namespace

bool IniConfigDocument::loadFromFile(const std::string & filepath, std::string & error)
{
  std::ifstream input(filepath);
  if (!input.is_open()) {
    error = "无法打开文件: " + filepath;
    return false;
  }

  sections_.clear();
  IniConfigSection * current_section = nullptr;
  std::string line;
  while (std::getline(input, line)) {
    const auto trimmed = trim(line);
    if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') {
      continue;
    }
    if (trimmed.front() == '[' && trimmed.back() == ']') {
      sections_.push_back(IniConfigSection{trimmed.substr(1, trimmed.size() - 2U), {}});
      current_section = &sections_.back();
      continue;
    }
    if (current_section == nullptr) {
      continue;
    }

    const auto delimiter = trimmed.find('=');
    if (delimiter == std::string::npos) {
      continue;
    }

    auto value = trim(trimmed.substr(delimiter + 1U));
    const auto comment_pos = value.find('#');
    if (comment_pos != std::string::npos) {
      value = trim(value.substr(0, comment_pos));
    }
    current_section->entries.push_back(
      IniConfigEntry{trim(trimmed.substr(0, delimiter)), value});
  }

  return true;
}

bool IniConfigDocument::saveToFile(const std::string & filepath, std::string & error) const
{
  std::ofstream output(filepath, std::ios::out | std::ios::trunc);
  if (!output.is_open()) {
    error = "无法写入文件: " + filepath;
    return false;
  }

  for (std::size_t i = 0; i < sections_.size(); ++i) {
    const auto & section = sections_[i];
    output << '[' << section.name << "]\n";
    for (const auto & entry : section.entries) {
      output << entry.key << '=' << entry.value << '\n';
    }
    if (i + 1U < sections_.size()) {
      output << '\n';
    }
  }
  return true;
}

const std::vector<IniConfigSection> & IniConfigDocument::sections() const
{
  return sections_;
}

void IniConfigDocument::setSections(std::vector<IniConfigSection> sections)
{
  sections_ = std::move(sections);
}

void IniConfigDocument::setValue(
  const std::string & section,
  const std::string & key,
  const std::string & value)
{
  auto * section_ptr = findSection(section);
  if (section_ptr == nullptr) {
    sections_.push_back(IniConfigSection{section, {}});
    section_ptr = &sections_.back();
  }

  auto entry_it = std::find_if(
    section_ptr->entries.begin(), section_ptr->entries.end(),
    [&](const IniConfigEntry & entry) {return entry.key == key;});
  if (entry_it == section_ptr->entries.end()) {
    section_ptr->entries.push_back(IniConfigEntry{key, value});
    return;
  }
  entry_it->value = value;
}

std::string IniConfigDocument::getValue(
  const std::string & section,
  const std::string & key,
  const std::string & default_value) const
{
  const auto * section_ptr = findSection(section);
  if (section_ptr == nullptr) {
    return default_value;
  }

  const auto entry_it = std::find_if(
    section_ptr->entries.begin(), section_ptr->entries.end(),
    [&](const IniConfigEntry & entry) {return entry.key == key;});
  return entry_it == section_ptr->entries.end() ? default_value : entry_it->value;
}

bool IniConfigDocument::hasSection(const std::string & section) const
{
  return findSection(section) != nullptr;
}

void IniConfigDocument::removeSectionsWithPrefix(const std::string & prefix)
{
  sections_.erase(
    std::remove_if(sections_.begin(), sections_.end(), [&](const IniConfigSection & section) {
      return section.name.rfind(prefix, 0U) == 0U;
    }),
    sections_.end());
}

IniConfigSection * IniConfigDocument::findSection(const std::string & section)
{
  const auto it = std::find_if(
    sections_.begin(), sections_.end(),
    [&](const IniConfigSection & entry) {return entry.name == section;});
  return it == sections_.end() ? nullptr : &(*it);
}

const IniConfigSection * IniConfigDocument::findSection(const std::string & section) const
{
  const auto it = std::find_if(
    sections_.begin(), sections_.end(),
    [&](const IniConfigSection & entry) {return entry.name == section;});
  return it == sections_.end() ? nullptr : &(*it);
}

}  // namespace picker_studio
