#include "picker_studio/codec/pconfig_private_codec.hpp"
#include "picker_studio/codec/ini_config_document.hpp"

#include <fstream>
#include <sstream>
#include <string>

namespace picker_studio
{

namespace
{

int toInt(
  const IniConfigDocument & document,
  const std::string & section,
  const std::string & key,
  const int default_value = 0)
{
  try {
    return std::stoi(document.getValue(section, key, std::to_string(default_value)));
  } catch (const std::exception &) {
    return default_value;
  }
}

double toDouble(
  const IniConfigDocument & document,
  const std::string & section,
  const std::string & key,
  const double default_value = 0.0)
{
  try {
    return std::stod(document.getValue(section, key, std::to_string(default_value)));
  } catch (const std::exception &) {
    return default_value;
  }
}

int computeShelfType(const PassagewayModel & passageway)
{
  const bool has_left = passageway.left_shelf.enabled && passageway.left_shelf.layer_count > 0;
  const bool has_right = passageway.right_shelf.enabled && passageway.right_shelf.layer_count > 0;
  if (has_left && has_right) {
    return 3;
  }
  if (has_left) {
    return 1;
  }
  if (has_right) {
    return 2;
  }
  return 0;
}

void writeShelf(
  IniConfigDocument & document,
  const std::string & section,
  const std::string & prefix,
  const ShelfModel & shelf)
{
  document.setValue(section, prefix + "_layer_count", std::to_string(shelf.layer_count));
  for (int i = 0; i < 3; ++i) {
    const auto suffix = std::to_string(i + 1);
    document.setValue(section, prefix + "_layer" + suffix + "_food_trough_height",
      std::to_string(shelf.food_trough_heights[static_cast<std::size_t>(i)]));
    document.setValue(section, prefix + "_layer" + suffix + "_near_height",
      std::to_string(shelf.layer_heights[static_cast<std::size_t>(i)]));
    document.setValue(section, prefix + "_layer" + suffix + "_near_depth",
      std::to_string(shelf.near_depths[static_cast<std::size_t>(i)]));
  }
}

}  // namespace

bool PconfigPrivateCodec::loadFromFile(
  const std::string & filepath,
  WarehouseLayout & layout,
  std::string & error) const
{
  IniConfigDocument document;
  if (!document.loadFromFile(filepath, error)) {
    return false;
  }

  layout.warehouse.passageway_count = toInt(document, "Warehouse", "passageway_count", 1);
  layout.warehouse.passageway_yaw = toDouble(document, "Warehouse", "passageway_yaw", 0.0);
  layout.ensurePassagewayCount(layout.warehouse.passageway_count);

  for (int i = 0; i < layout.warehouse.passageway_count; ++i) {
    const std::string section = "Passageway" + std::to_string(i + 1);
    auto * passageway = layout.findPassageway(i + 1);
    if (!passageway) {
      continue;
    }
    passageway->width = toInt(document, section, "width", 1000);
    const int shelf_type = toInt(document, section, "shelf_type", 0);

    passageway->left_shelf.enabled = shelf_type == 1 || shelf_type == 3;
    passageway->right_shelf.enabled = shelf_type == 2 || shelf_type == 3;
    passageway->left_shelf.layer_count = toInt(document, section, "shelf_left_layer_count", 0);
    passageway->right_shelf.layer_count = toInt(document, section, "shelf_right_layer_count", 0);

    for (int layer = 0; layer < 3; ++layer) {
      const auto suffix = std::to_string(layer + 1);
      passageway->left_shelf.food_trough_heights[static_cast<std::size_t>(layer)] =
        toInt(document, section, "shelf_left_layer" + suffix + "_food_trough_height", 0);
      passageway->left_shelf.layer_heights[static_cast<std::size_t>(layer)] =
        toInt(document, section, "shelf_left_layer" + suffix + "_near_height", 0);
      passageway->left_shelf.near_depths[static_cast<std::size_t>(layer)] =
        toInt(document, section, "shelf_left_layer" + suffix + "_near_depth", 0);

      passageway->right_shelf.food_trough_heights[static_cast<std::size_t>(layer)] =
        toInt(document, section, "shelf_right_layer" + suffix + "_food_trough_height", 0);
      passageway->right_shelf.layer_heights[static_cast<std::size_t>(layer)] =
        toInt(document, section, "shelf_right_layer" + suffix + "_near_height", 0);
      passageway->right_shelf.near_depths[static_cast<std::size_t>(layer)] =
        toInt(document, section, "shelf_right_layer" + suffix + "_near_depth", 0);
    }

    normalizePassageway(*passageway);
  }

  return true;
}

bool PconfigPrivateCodec::saveToFile(
  const WarehouseLayout & layout,
  const std::string & filepath,
  std::string & error) const
{
  IniConfigDocument document;
  std::ifstream existing(filepath);
  if (existing.good()) {
    existing.close();
    if (!document.loadFromFile(filepath, error)) {
      return false;
    }
  }

  document.setValue("Warehouse", "passageway_count", std::to_string(layout.warehouse.passageway_count));
  std::ostringstream yaw_stream;
  yaw_stream << layout.warehouse.passageway_yaw;
  document.setValue("Warehouse", "passageway_yaw", yaw_stream.str());

  document.removeSectionsWithPrefix("Passageway");
  for (const auto & passageway : layout.passageways) {
    const std::string section = "Passageway" + std::to_string(passageway.index);
    document.setValue(section, "width", std::to_string(passageway.width));
    document.setValue(section, "shelf_type", std::to_string(computeShelfType(passageway)));
    writeShelf(document, section, "shelf_left", passageway.left_shelf);
    writeShelf(document, section, "shelf_right", passageway.right_shelf);
  }

  return document.saveToFile(filepath, error);
}

}  // namespace picker_studio
