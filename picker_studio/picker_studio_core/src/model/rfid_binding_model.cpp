#include "picker_studio/model/rfid_binding_model.hpp"

#include <algorithm>
#include <cctype>
#include <regex>
#include <sstream>

namespace picker_studio
{

namespace
{

std::string trim(const std::string & text)
{
  const auto begin = std::find_if_not(text.begin(), text.end(), [](unsigned char ch) {
    return std::isspace(ch);
  });
  const auto end = std::find_if_not(text.rbegin(), text.rend(), [](unsigned char ch) {
    return std::isspace(ch);
  }).base();
  if (begin >= end) {
    return "";
  }
  return std::string(begin, end);
}

std::string lower(std::string text)
{
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return text;
}

}  // namespace

std::vector<RfidTagModel> makeDefaultRfidTags()
{
  return {};
}

std::string normalizeRfidSide(const std::string & side)
{
  const auto value = lower(trim(side));
  if (value == "right" || value == "r" || value == "2") {
    return "right";
  }
  return "left";
}

std::string defaultRfidSideForShelfSide(const int shelf_side)
{
  return shelf_side == 2 ? "right" : "left";
}

std::string normalizeRfidDirection(const std::string & direction)
{
  const auto value = lower(trim(direction));
  if (value == "forward" || value == "reverse") {
    return value;
  }
  return "auto";
}

bool isValidRfidDirection(const std::string & direction)
{
  const auto value = lower(trim(direction));
  return value == "auto" || value == "forward" || value == "reverse";
}

std::string normalizeRfidPayload(const std::string & payload)
{
  const auto value = trim(payload);
  if (value.empty()) {
    return "";
  }

  std::stringstream ss(value);
  std::string item;
  while (std::getline(ss, item, ',')) {
    const auto pos = item.find('=');
    if (pos == std::string::npos) {
      continue;
    }
    const auto key = lower(trim(item.substr(0, pos)));
    if (key == "epc" || key == "tag_id") {
      return trim(item.substr(pos + 1));
    }
  }

  if (value.find('=') == std::string::npos) {
    const auto comma = value.find(',');
    if (comma != std::string::npos) {
      return trim(value.substr(0, comma));
    }
  }
  return value;
}

std::string nextRfidName(const std::vector<RfidTagModel> & tags)
{
  static const std::regex pattern("^RFID_?(\\d+)$", std::regex::icase);
  int max_index = 0;
  for (const auto & tag : tags) {
    std::smatch match;
    if (std::regex_match(tag.name, match, pattern)) {
      max_index = std::max(max_index, std::stoi(match[1].str()));
    }
  }
  return "RFID_" + std::to_string(max_index + 1);
}

}  // namespace picker_studio
