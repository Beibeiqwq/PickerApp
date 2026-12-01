#include "picker_studio/service/control_center_catalog.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include <yaml-cpp/yaml.h>

#include "picker_studio/service/project_paths.hpp"

namespace picker_studio
{

namespace
{
namespace fs = std::filesystem;

ControlEntryKind parseKind(const std::string & value)
{
  if (value == "ros_launch") return ControlEntryKind::RosLaunch;
  if (value == "build_script") return ControlEntryKind::BuildScript;
  if (value == "package_build") return ControlEntryKind::PackageBuild;
  if (value == "tool") return ControlEntryKind::Tool;
  return ControlEntryKind::Script;
}

bool isKindValue(const std::string & value)
{
  return value == "ros_launch" || value == "build_script" || value == "package_build" ||
         value == "tool" || value == "script";
}

ControlRisk parseRisk(const std::string & value)
{
  if (value == "confirm") return ControlRisk::Confirm;
  if (value == "disabled") return ControlRisk::Disabled;
  return ControlRisk::Normal;
}

template<typename T>
T optionalValue(const YAML::Node & node, const char * key, const T & fallback)
{
  return node[key] ? node[key].as<T>() : fallback;
}

std::string launchKey(const fs::path & path)
{
  const fs::path package_path = path.parent_path().parent_path();
  std::ifstream input(package_path / "package.xml");
  std::ostringstream buffer;
  buffer << input.rdbuf();
  const std::string xml = buffer.str();
  const auto begin = xml.find("<name>");
  const auto end = xml.find("</name>", begin);
  const std::string package = begin != std::string::npos && end != std::string::npos ?
    xml.substr(begin + 6U, end - begin - 6U) : package_path.filename().string();
  return package + "/" + path.filename().string();
}

bool isLaunchFile(const fs::path & path)
{
  return path.parent_path().filename() == "launch" &&
         (path.extension() == ".launch" || path.extension() == ".py");
}

std::string packageName(const fs::path & package_xml)
{
  std::ifstream input(package_xml);
  std::ostringstream buffer;
  buffer << input.rdbuf();
  const std::string xml = buffer.str();
  const auto begin = xml.find("<name>");
  const auto end = xml.find("</name>", begin);
  if (begin == std::string::npos || end == std::string::npos) return "";
  std::string name = xml.substr(begin + 6U, end - begin - 6U);
  const auto first = name.find_first_not_of(" \t\r\n");
  const auto last = name.find_last_not_of(" \t\r\n");
  return first == std::string::npos ? "" : name.substr(first, last - first + 1U);
}

std::set<std::string> discoverPackages(const fs::path & src_root)
{
  std::set<std::string> packages;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(src_root, ec), end; it != end; it.increment(ec)) {
    if (ec) break;
    if (it->is_directory() && fs::exists(it->path() / "COLCON_IGNORE", ec)) {
      it.disable_recursion_pending();
      ec.clear();
      continue;
    }
    if (!it->is_regular_file() || it->path().filename() != "package.xml") continue;
    const auto name = packageName(it->path());
    if (!name.empty()) packages.insert(name);
    it.disable_recursion_pending();
  }
  return packages;
}

std::set<std::string> discoverLaunches(const fs::path & src_root)
{
  std::set<std::string> launches;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(src_root, ec), end; it != end; it.increment(ec)) {
    if (ec) break;
    if (it->is_directory() && fs::exists(it->path() / "COLCON_IGNORE", ec)) {
      it.disable_recursion_pending();
      ec.clear();
      continue;
    }
    if (!it->is_regular_file() || !isLaunchFile(it->path())) continue;
    launches.insert(launchKey(it->path()));
  }
  return launches;
}

std::string kindValue(const ControlEntryKind kind)
{
  switch (kind) {
    case ControlEntryKind::RosLaunch: return "ros_launch";
    case ControlEntryKind::BuildScript: return "build_script";
    case ControlEntryKind::PackageBuild: return "package_build";
    case ControlEntryKind::Tool: return "tool";
    default: return "script";
  }
}

std::string riskValue(const ControlRisk risk)
{
  switch (risk) {
    case ControlRisk::Confirm: return "confirm";
    case ControlRisk::Disabled: return "disabled";
    default: return "normal";
  }
}

bool safeToken(const std::string & value, const bool allow_dot)
{
  if (value.empty() || value.size() > 128U) return false;
  for (const auto character : value) {
    if (std::isalnum(static_cast<unsigned char>(character)) || character == '_' ||
      (allow_dot && (character == '.' || character == '-'))) continue;
    return false;
  }
  return true;
}

bool safeArgument(const std::string & value)
{
  if (value.empty() || value.size() > 256U) return false;
  for (const auto character : value) {
    if (static_cast<unsigned char>(character) < 0x20U || character == '\x7f') return false;
  }
  return true;
}

bool validateEntry(const fs::path & workspace_root, const std::set<std::string> & packages,
  const std::set<std::string> & launches, const ControlEntry & entry, std::string & error)
{
  if (entry.id.empty() || entry.id.size() > 128U || entry.title.empty()) {
    error = "入口标识或标题无效";
    return false;
  }
  if (entry.kind == ControlEntryKind::RosLaunch) {
    if (!safeToken(entry.package, false) || !safeToken(entry.executable, true) ||
      launches.count(entry.package + "/" + entry.executable) == 0U)
    {
      error = "ROS launch 包名或入口不在工作区白名单中: " + entry.id;
      return false;
    }
  } else if (entry.kind == ControlEntryKind::PackageBuild) {
    if (!safeToken(entry.package, false) || packages.count(entry.package) == 0U) {
      error = "功能包名无效: " + entry.id;
      return false;
    }
  } else {
    const fs::path relative(entry.script);
    if (entry.script.empty() || relative.is_absolute() || entry.script.find("..") != std::string::npos ||
      (relative.extension() != ".sh" && relative.extension() != ".py"))
    {
      error = "脚本路径必须是工作区内的 .sh 或 .py 文件: " + entry.id;
      return false;
    }
    const bool approved = isApprovedControlScript(entry.kind, entry.script);
    const bool disabled_legacy_tool = entry.kind == ControlEntryKind::Tool && !entry.enabled &&
      entry.risk == ControlRisk::Disabled && entry.arguments.empty() &&
      ((entry.id == "add_swap" && entry.script == "run/add_swap.sh") ||
      (entry.id == "malware_cleanup" && entry.script == "run/ss.sh"));
    if (!approved && !disabled_legacy_tool) {
      error = "脚本不在固定白名单中: " + entry.id;
      return false;
    }
    std::error_code ec;
    const auto root = fs::weakly_canonical(workspace_root, ec);
    const auto script = fs::weakly_canonical(root / relative, ec);
    const auto root_text = root.generic_string() + "/";
    if (ec || !fs::is_regular_file(script, ec) ||
      script.generic_string().compare(0, root_text.size(), root_text) != 0)
    {
      error = "脚本文件不存在或越过工作区边界: " + entry.id;
      return false;
    }
  }
  if (entry.arguments.size() > 32U) {
    error = "启动参数数量超过限制: " + entry.id;
    return false;
  }
  for (const auto & argument : entry.arguments) {
    if (!safeArgument(argument)) {
      error = "启动参数无效或过长: " + entry.id;
      return false;
    }
  }
  return true;
}
}  // namespace

ControlCenterCatalogLoader::ControlCenterCatalogLoader(std::string workspace_root)
: workspace_root_(std::move(workspace_root))
{
}

bool ControlCenterCatalogLoader::load(
  const std::string & filepath, ControlCenterCatalog & catalog, std::string & error) const
{
  try {
    const auto manifest_status = fs::symlink_status(filepath);
    const auto disallowed_permissions = fs::perms::group_all | fs::perms::others_all;
    if (!fs::is_regular_file(manifest_status) ||
      (manifest_status.permissions() & disallowed_permissions) != fs::perms::none)
    {
      error = "启动中心清单必须是普通文件且禁止组用户或其他用户写入";
      return false;
    }
    const YAML::Node root = YAML::LoadFile(filepath);
    catalog = {};
    const auto source_root = fs::path(workspace_root_) / "src";
    const auto packages = discoverPackages(source_root);
    const auto launches = discoverLaunches(source_root);
    for (const auto & item : root["entries"]) {
      ControlEntry entry;
      entry.id = item["id"].as<std::string>();
      entry.title = item["title"].as<std::string>();
      entry.category = item["category"].as<std::string>();
      const auto kind = item["kind"].as<std::string>();
      if (!isKindValue(kind)) throw std::runtime_error("入口类型不在允许的命令白名单中");
      entry.kind = parseKind(kind);
      entry.package = optionalValue<std::string>(item, "package", "");
      entry.executable = optionalValue<std::string>(item, "executable", "");
      entry.script = optionalValue<std::string>(item, "script", "");
      entry.arguments = optionalValue<std::vector<std::string>>(item, "arguments", {});
      entry.expected_nodes = optionalValue<std::vector<std::string>>(item, "expected_nodes", {});
      entry.conflict_group = optionalValue<std::string>(item, "conflict_group", "");
      entry.risk = parseRisk(optionalValue<std::string>(item, "risk", "normal"));
      entry.enabled = optionalValue<bool>(item, "enabled", true);
      if (item["command"]) {
        throw std::runtime_error("不再支持 command 字段，请改用结构化入口配置");
      }
      if (!validateEntry(fs::path(workspace_root_), packages, launches, entry, error)) return false;
      catalog.entries.push_back(std::move(entry));
    }
    for (const auto & item : root["profiles"]) {
      catalog.profiles.push_back(ControlProfile{
        item["id"].as<std::string>(), item["title"].as<std::string>(),
        item["entries"].as<std::vector<std::string>>()});
    }
    for (const auto & package : discoverPackages(fs::path(workspace_root_) / "src")) {
      ControlEntry entry;
      entry.id = "build_package_" + package;
      entry.title = "构建 " + package;
      entry.category = "功能包构建";
      entry.kind = ControlEntryKind::PackageBuild;
      entry.package = package;
      entry.risk = ControlRisk::Confirm;
      catalog.entries.push_back(std::move(entry));
    }
    std::string scan_error;
    if (!scanWorkspace(catalog, scan_error) && error.empty()) {
      error = scan_error;
    }
  } catch (const std::exception & exception) {
    error = "读取总控入口清单失败: " + std::string(exception.what());
    return false;
  }
  return true;
}

bool ControlCenterCatalogLoader::save(
  const std::string & filepath, const ControlCenterCatalog & catalog, std::string & error) const
{
  try {
    std::error_code existing_error;
    const auto existing_status = fs::symlink_status(filepath, existing_error);
    if (existing_error || (fs::exists(existing_status) && !fs::is_regular_file(existing_status))) {
      error = "启动中心清单必须是普通文件，禁止通过符号链接写入";
      return false;
    }
    YAML::Emitter output;
    output << YAML::BeginMap << YAML::Key << "entries" << YAML::Value << YAML::BeginSeq;
    const auto source_root = fs::path(workspace_root_) / "src";
    const auto packages = discoverPackages(source_root);
    const auto launches = discoverLaunches(source_root);
    for (const auto & entry : catalog.entries) {
      if (!validateEntry(fs::path(workspace_root_), packages, launches, entry, error)) return false;
      output << YAML::BeginMap
        << YAML::Key << "id" << YAML::Value << entry.id
        << YAML::Key << "title" << YAML::Value << entry.title
        << YAML::Key << "category" << YAML::Value << entry.category
        << YAML::Key << "kind" << YAML::Value << kindValue(entry.kind)
        << YAML::Key << "package" << YAML::Value << entry.package
        << YAML::Key << "executable" << YAML::Value << entry.executable
        << YAML::Key << "script" << YAML::Value << entry.script
        << YAML::Key << "arguments" << YAML::Value << entry.arguments
        << YAML::Key << "expected_nodes" << YAML::Value << entry.expected_nodes
        << YAML::Key << "conflict_group" << YAML::Value << entry.conflict_group
        << YAML::Key << "risk" << YAML::Value << riskValue(entry.risk)
        << YAML::Key << "enabled" << YAML::Value << entry.enabled;
      output << YAML::EndMap;
    }
    output << YAML::EndSeq << YAML::Key << "profiles" << YAML::Value << YAML::BeginSeq;
    for (const auto & profile : catalog.profiles) {
      output << YAML::BeginMap << YAML::Key << "id" << YAML::Value << profile.id
        << YAML::Key << "title" << YAML::Value << profile.title
        << YAML::Key << "entries" << YAML::Value << profile.entries << YAML::EndMap;
    }
    output << YAML::EndSeq << YAML::EndMap;
    std::ofstream stream(filepath, std::ios::out | std::ios::trunc);
    if (!stream.is_open()) { error = "无法写入启动中心清单: " + filepath; return false; }
    stream << output.c_str() << '\n';
    if (!stream) return false;
    std::error_code permission_error;
    fs::permissions(filepath, fs::perms::owner_read | fs::perms::owner_write,
      fs::perm_options::replace, permission_error);
    if (permission_error) {
      error = "无法将启动中心清单权限收紧为 0600: " + permission_error.message();
      return false;
    }
    return true;
  } catch (const std::exception & ex) {
    error = "保存启动中心清单失败: " + std::string(ex.what());
    return false;
  }
}

bool ControlCenterCatalogLoader::scanWorkspace(
  ControlCenterCatalog & catalog, std::string & error) const
{
  try {
    std::set<std::string> launch_ids;
    std::set<std::string> script_ids;
    for (const auto & entry : catalog.entries) {
      if (entry.kind == ControlEntryKind::RosLaunch) launch_ids.insert(entry.package + "/" + entry.executable);
      if (!entry.script.empty()) script_ids.insert(entry.script);
    }
    const fs::path src_root = fs::path(workspace_root_) / "src";
    std::error_code ec;
    for (fs::recursive_directory_iterator it(src_root, ec), end; it != end; it.increment(ec)) {
      if (ec) break;
      if (it->is_directory() && it->path().filename() == "picker_nav2_depend") { it.disable_recursion_pending(); continue; }
      if (!it->is_regular_file() || !isLaunchFile(it->path())) continue;
      const auto key = launchKey(it->path());
      if (launch_ids.count(key) != 0U) continue;
      const auto slash = key.find('/');
      ControlEntry entry;
      entry.id = "launch_" + key.substr(0, slash) + "_" + key.substr(slash + 1);
      entry.title = key;
      entry.category = "扫描发现 launch";
      entry.kind = ControlEntryKind::RosLaunch;
      entry.package = key.substr(0, slash);
      entry.executable = key.substr(slash + 1);
      entry.risk = ControlRisk::Confirm;
      catalog.entries.push_back(std::move(entry));
      launch_ids.insert(key);
    }
    for (const auto & directory : {fs::path(workspace_root_) / "run", fs::path(workspace_root_) / "run/bd"}) {
      for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file()) continue;
        const auto ext = it->path().extension().string();
        if (ext != ".sh" && ext != ".py") continue;
        const auto relative = fs::relative(it->path(), workspace_root_, ec).generic_string();
        const auto kind = it->path().parent_path().filename() == "bd" ?
          ControlEntryKind::BuildScript :
          (relative == "run/picker_config_checker.py" || relative == "run/gpu_check.sh" ||
          relative == "run/mali_diagnostic.sh" ? ControlEntryKind::Tool : ControlEntryKind::Script);
        if (!isApprovedControlScript(kind, relative)) continue;
        if (ec || script_ids.count(relative) != 0U) continue;
        ControlEntry entry;
        entry.id = "script_" + relative;
        std::replace(entry.id.begin(), entry.id.end(), '/', '_');
        entry.title = it->path().stem().string();
        entry.category = it->path().parent_path().filename() == "bd" ? "扫描发现构建脚本" : "扫描发现脚本";
        entry.kind = kind;
        entry.script = relative;
        entry.risk = ControlRisk::Confirm;
        catalog.entries.push_back(std::move(entry));
        script_ids.insert(relative);
      }
    }
    return true;
  } catch (const std::exception & ex) {
    error = "扫描工作目录失败: " + std::string(ex.what());
    return false;
  }
}

std::vector<std::string> ControlCenterCatalogLoader::validateCoverage(
  const ControlCenterCatalog & catalog) const
{
  std::set<std::string> registered_launches;
  std::set<std::string> registered_scripts;
  std::set<std::string> registered_build_packages;
  for (const auto & entry : catalog.entries) {
    if (entry.kind == ControlEntryKind::RosLaunch) {
      registered_launches.insert(entry.package + "/" + entry.executable);
    } else if (entry.kind == ControlEntryKind::PackageBuild) {
      registered_build_packages.insert(entry.package);
    } else if (!entry.script.empty()) {
      registered_scripts.insert(entry.script);
    }
  }
  std::vector<std::string> missing;
  std::error_code ec;
  const fs::path src_root = fs::path(workspace_root_) / "src";
  for (const auto & package : discoverPackages(src_root)) {
    if (registered_build_packages.count(package) == 0U) {
      missing.push_back("未登记功能包构建: " + package);
    }
  }
  for (fs::recursive_directory_iterator it(src_root, ec), end; it != end; it.increment(ec)) {
    if (ec) break;
    if (it->is_directory() && it->path().filename() == "picker_nav2_depend") {
      it.disable_recursion_pending();
      continue;
    }
    if (it->is_regular_file() && isLaunchFile(it->path())) {
      const auto key = launchKey(it->path());
      if (registered_launches.count(key) == 0U) missing.push_back("未登记 launch: " + key);
    }
  }
  for (const auto & directory : {fs::path(workspace_root_) / "run", fs::path(workspace_root_) / "run/bd"}) {
    for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
      if (!it->is_regular_file()) continue;
      const auto extension = it->path().extension().string();
      if (extension != ".sh" && extension != ".py") continue;
      const auto relative = fs::relative(it->path(), workspace_root_, ec).generic_string();
      const auto kind = it->path().parent_path().filename() == "bd" ?
        ControlEntryKind::BuildScript :
        (relative == "run/picker_config_checker.py" || relative == "run/gpu_check.sh" ||
        relative == "run/mali_diagnostic.sh" ? ControlEntryKind::Tool : ControlEntryKind::Script);
      if (!isApprovedControlScript(kind, relative)) continue;
      if (!ec && registered_scripts.count(relative) == 0U) missing.push_back("未登记脚本: " + relative);
    }
  }
  return missing;
}

std::string ControlCenterCatalogLoader::defaultWorkspaceRoot()
{
  return ProjectPaths::workspaceRoot().string();
}

}  // namespace picker_studio
