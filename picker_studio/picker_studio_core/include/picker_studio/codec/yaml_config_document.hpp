#pragma once

#include <string>
#include <vector>

namespace picker_studio
{

struct YamlConfigItem
{
  std::string key;
  std::string value;
  std::vector<YamlConfigItem> children;
};

class YamlConfigDocument
{
public:
  bool loadFromFile(const std::string & filepath, std::string & error);
  bool saveToFile(const std::string & filepath, std::string & error) const;

  const std::vector<YamlConfigItem> & items() const;
  void setItems(std::vector<YamlConfigItem> items);

private:
  std::vector<YamlConfigItem> items_;
};

}  // namespace picker_studio
