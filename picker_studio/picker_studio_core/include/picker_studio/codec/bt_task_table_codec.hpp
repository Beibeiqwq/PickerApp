#pragma once

#include <string>

#include "picker_studio/model/bt_task_model.hpp"

namespace picker_studio
{

class BtTaskTableCodec
{
public:
  bool decodeTableString(
    const std::string & table_string,
    BtTaskTableModel & model,
    std::string & error) const;

  std::string encodeTableString(const BtTaskTableModel & model) const;

  bool loadFromYaml(
    const std::string & filepath,
    BtTaskTableModel & model,
    std::string & error) const;

  bool saveToYaml(
    const BtTaskTableModel & model,
    const std::string & filepath,
    std::string & error) const;
};

}  // namespace picker_studio
