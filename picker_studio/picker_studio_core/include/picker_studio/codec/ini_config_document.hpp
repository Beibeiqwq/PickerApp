#pragma once

#include <string>
#include <vector>

namespace picker_studio
{

struct IniConfigEntry
{
  std::string key;
  std::string value;
};

struct IniConfigSection
{
  std::string name;
  std::vector<IniConfigEntry> entries;
};

class IniConfigDocument
{
public:
  bool loadFromFile(const std::string & filepath, std::string & error);
  bool saveToFile(const std::string & filepath, std::string & error) const;

  const std::vector<IniConfigSection> & sections() const;
  void setSections(std::vector<IniConfigSection> sections);

  void setValue(const std::string & section, const std::string & key, const std::string & value);
  std::string getValue(
    const std::string & section,
    const std::string & key,
    const std::string & default_value = "") const;
  bool hasSection(const std::string & section) const;
  void removeSectionsWithPrefix(const std::string & prefix);

private:
  IniConfigSection * findSection(const std::string & section);
  const IniConfigSection * findSection(const std::string & section) const;

  std::vector<IniConfigSection> sections_;
};

}  // namespace picker_studio
