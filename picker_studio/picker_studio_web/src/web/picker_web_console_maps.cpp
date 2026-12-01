#include "picker_web_console_node_internal.hpp"

namespace picker_studio::web_detail
{

void PickerWebConsoleNode::loadStaticMap(const std::string & map_file)
{
  try {
    const auto frame = staticMapFrame(map_file, map_save_directory_);
    std::lock_guard<std::mutex> lock(data_mutex_);
    route_map_frame_cache_ = frame;
    ++route_map_revision_;
  } catch (const std::exception & ex) {
    std::lock_guard<std::mutex> lock(data_mutex_);
    route_map_frame_cache_.clear();
    ++route_map_revision_;
    RCLCPP_WARN(get_logger(), "Cannot load static map from %s: %s", map_file.c_str(), ex.what());
  }
  }

std::filesystem::path PickerWebConsoleNode::mapDirectoryForMap(const std::string & map_file) const
{
  const auto path = std::filesystem::path(map_file);
  return mapFileWithinRoot(path) ? path.parent_path() : std::filesystem::path{};
  }

std::filesystem::path PickerWebConsoleNode::virtualWallFileForMap(const std::string & map_file) const
{
  const auto path = std::filesystem::path(map_file);
  if (!mapFileWithinRoot(path)) return {};
  const auto canonical_map = canonicalPath(path, "地图 YAML");
  const auto candidate = canonical_map.parent_path() /
    (canonical_map.stem().string() + ".virtual_walls.json");
  if (!safeMapSidecarPath(candidate)) return {};
  return candidate;
  }

bool PickerWebConsoleNode::safeMapSidecarPath(const std::filesystem::path & path) const
{
  std::error_code error;
  const auto root = std::filesystem::weakly_canonical(map_save_directory_, error);
  if (error) return false;
  const auto status = std::filesystem::symlink_status(path, error);
  if (error && error != std::errc::no_such_file_or_directory) return false;
  if (!error && status.type() != std::filesystem::file_type::not_found &&
    !std::filesystem::is_regular_file(status)) return false;
  error.clear();
  const auto canonical = std::filesystem::weakly_canonical(path, error);
  return !error && pathWithin(root, canonical);
  }

Json PickerWebConsoleNode::readVirtualWalls(const std::string & map_file)
{
  Json loaded = Json::array();
  const auto path = virtualWallFileForMap(map_file);
  try {
    if (path.empty()) return loaded;
    if (!std::filesystem::is_regular_file(path)) return loaded;
    if (std::filesystem::file_size(path) > kMaxVirtualWallFileBytes) {
      throw std::runtime_error("虚拟墙文件超过大小限制");
    }
    std::ifstream input(path);
    const auto document = Json::parse(input);
    if (document.value("frame", "map") != "map") {
      throw std::runtime_error("虚拟墙坐标系必须为 map");
    }
    const auto walls = document.value("walls", Json::array());
    std::string validation_error;
    if (!validateVirtualWalls(walls, validation_error)) throw std::runtime_error(validation_error);
    for (const auto & wall : walls) loaded.push_back(wall);
  } catch (const std::exception & ex) {
    RCLCPP_WARN(get_logger(), "读取虚拟墙文件失败 %s: %s", path.c_str(), ex.what());
  }
  return loaded;
  }

void PickerWebConsoleNode::loadVirtualWalls(const std::string & map_file)
{
  const auto path = virtualWallFileForMap(map_file);
  const auto loaded_json = readVirtualWalls(map_file);
  std::vector<Json> loaded(loaded_json.begin(), loaded_json.end());
  {
    std::lock_guard<std::mutex> lock(virtual_wall_mutex_);
    virtual_walls_ = std::move(loaded);
    next_virtual_wall_id_ = 1;
    for (const auto & wall : virtual_walls_) {
      next_virtual_wall_id_ = std::max(next_virtual_wall_id_,
        static_cast<uint64_t>(wall.value("id", uint64_t{0}) + uint64_t{1}));
    }
    virtual_wall_map_file_ = path.string();
  }
  publishVirtualWalls();
  }

bool PickerWebConsoleNode::saveVirtualWallsFile(const std::string & map_file, const Json & walls)
{
  const auto path = virtualWallFileForMap(map_file);
  if (path.empty()) return false;
  const auto temp = path.string() + ".tmp";
  try {
    std::string validation_error;
    if (!validateVirtualWalls(walls, validation_error) || !safeMapSidecarPath(temp)) return false;
    std::filesystem::create_directories(path.parent_path());
    Json document = {{"version", 1}, {"frame", "map"}, {"walls", walls}};
    const auto serialized = document.dump(2) + "\n";
    if (serialized.size() > kMaxVirtualWallFileBytes) return false;
    std::ofstream output(temp, std::ios::trunc);
    output << serialized;
    output.close();
    if (!output) return false;
    std::error_code error;
    std::filesystem::rename(temp, path, error);
    if (error) {
      std::filesystem::remove(path, error);
      error.clear();
      std::filesystem::rename(temp, path, error);
    }
    return !error;
  } catch (const std::exception & ex) {
    RCLCPP_WARN(get_logger(), "保存虚拟墙文件失败 %s: %s", path.c_str(), ex.what());
    return false;
  }
  }

bool PickerWebConsoleNode::saveVirtualWallsLocked(const std::string & map_file)
{
  return saveVirtualWallsFile(map_file, virtual_walls_);
  }

Json PickerWebConsoleNode::virtualWallsJson()
{
  std::lock_guard<std::mutex> lock(virtual_wall_mutex_);
  return virtual_walls_;
  }

void PickerWebConsoleNode::clearCostmaps()
{
  auto clear = [](const rclcpp::Client<ClearEntireCostmap>::SharedPtr & client) {
      if (!client || !client->service_is_ready()) return;
      client->async_send_request(std::make_shared<ClearEntireCostmap::Request>());
    };
  clear(global_costmap_clear_client_);
  clear(local_costmap_clear_client_);
  }

void PickerWebConsoleNode::publishVirtualWalls()
{
  if (!virtual_wall_pub_) return;
  std::vector<Json> walls;
  {
    std::lock_guard<std::mutex> lock(virtual_wall_mutex_);
    walls = virtual_walls_;
  }
  Json wall_document = Json::array();
  for (const auto & wall : walls) wall_document.push_back(wall);
  std::string validation_error;
  if (!validateVirtualWalls(wall_document, validation_error)) {
    RCLCPP_WARN(get_logger(), "拒绝发布超预算虚拟墙: %s", validation_error.c_str());
    return;
  }
  size_t point_count = 0;
  for (const auto & wall : walls) {
    point_count += virtualWallSamples(wall);
  }
  sensor_msgs::msg::PointCloud2 cloud;
  cloud.header.stamp = now();
  cloud.header.frame_id = "map";
  sensor_msgs::PointCloud2Modifier modifier(cloud);
  modifier.setPointCloud2FieldsByString(1, "xyz");
  modifier.resize(point_count);
  sensor_msgs::PointCloud2Iterator<float> x(cloud, "x");
  sensor_msgs::PointCloud2Iterator<float> y(cloud, "y");
  sensor_msgs::PointCloud2Iterator<float> z(cloud, "z");
  for (const auto & wall : walls) {
    const double x1 = wall.value("x1", 0.0), y1 = wall.value("y1", 0.0);
    const double x2 = wall.value("x2", 0.0), y2 = wall.value("y2", 0.0);
    const size_t samples = virtualWallSamples(wall);
    for (size_t i = 0; i < samples; ++i, ++x, ++y, ++z) {
      const double ratio = samples <= 1U ? 0.0 : static_cast<double>(i) / (samples - 1U);
      *x = static_cast<float>(x1 + (x2 - x1) * ratio);
      *y = static_cast<float>(y1 + (y2 - y1) * ratio);
      *z = 0.0F;
    }
  }
  virtual_wall_pub_->publish(cloud);
  }

Json PickerWebConsoleNode::addVirtualWall(const Json & message)
{
  Json wall = {{"id", uint64_t{0}}, {"x1", message.value("x1", 0.0)},
    {"y1", message.value("y1", 0.0)}, {"x2", message.value("x2", 0.0)},
    {"y2", message.value("y2", 0.0)}};
  if (!validVirtualWall(wall)) {
    return {{"t", "result"}, {"ok", false}, {"message", "虚拟墙坐标无效或长度过短"}};
  }
  bool saved = false;
  {
    std::lock_guard<std::mutex> lock(virtual_wall_mutex_);
    if (virtual_walls_.size() >= kMaxVirtualWalls) {
      return {{"t", "result"}, {"ok", false}, {"message", "虚拟墙数量超过限制"}};
    }
    wall["id"] = next_virtual_wall_id_++;
    auto candidate = virtual_walls_;
    candidate.push_back(wall);
    Json candidate_json = Json::array();
    for (const auto & item : candidate) candidate_json.push_back(item);
    std::string validation_error;
    if (!validateVirtualWalls(candidate_json, validation_error)) {
      --next_virtual_wall_id_;
      return {{"t", "result"}, {"ok", false}, {"message", validation_error}};
    }
    virtual_walls_ = std::move(candidate);
    saved = saveVirtualWallsLocked(selectedMapFile());
  }
  clearCostmaps();
  publishVirtualWalls();
  return {{"t", "result"}, {"ok", saved}, {"message", saved ? "虚拟墙已添加" : "虚拟墙已添加但保存失败"},
    {"virtual_walls", virtualWallsJson()}};
  }

Json PickerWebConsoleNode::deleteVirtualWall(uint64_t id)
{
  bool saved = false;
  bool removed = false;
  {
    std::lock_guard<std::mutex> lock(virtual_wall_mutex_);
    const auto old_size = virtual_walls_.size();
    virtual_walls_.erase(std::remove_if(virtual_walls_.begin(), virtual_walls_.end(),
      [id](const Json & wall) { return wall.value("id", 0ULL) == id; }), virtual_walls_.end());
    removed = virtual_walls_.size() != old_size;
    if (removed) saved = saveVirtualWallsLocked(selectedMapFile());
  }
  if (removed) {
    clearCostmaps();
    publishVirtualWalls();
  }
  return {{"t", "result"}, {"ok", removed && saved},
    {"message", !removed ? "虚拟墙不存在" : (saved ? "虚拟墙已删除" : "删除成功但保存失败")},
    {"virtual_walls", virtualWallsJson()}};
  }

Json PickerWebConsoleNode::clearVirtualWalls()
{
  bool saved = false;
  {
    std::lock_guard<std::mutex> lock(virtual_wall_mutex_);
    virtual_walls_.clear();
    saved = saveVirtualWallsLocked(selectedMapFile());
  }
  clearCostmaps();
  publishVirtualWalls();
  return {{"t", "result"}, {"ok", saved},
    {"message", saved ? "虚拟墙已清空" : "虚拟墙已清空但保存失败"}, {"virtual_walls", Json::array()}};
  }

Json PickerWebConsoleNode::saveMap(const std::string & requested_name)
{
  {
    std::lock_guard<std::mutex> lock(data_mutex_);
    if (!map_.has_value()) {
      return {{"t", "result"}, {"ok", false}, {"message", "当前还没有可保存的地图"}};
    }
  }
  if (!map_save_client_->service_is_ready()) {
    return {{"t", "result"}, {"ok", false}, {"message", "地图保存服务尚未启动"}};
  }
  if (requested_name.empty() || requested_name.size() > 80U ||
    requested_name.find_first_not_of(
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-" ) != std::string::npos)
  {
    return {{"t", "result"}, {"ok", false}, {"message", "地图名只能包含字母、数字、下划线和短横线"}};
  }
  try {
    std::filesystem::create_directories(map_save_directory_);
  } catch (const std::exception & ex) {
    return {{"t", "result"}, {"ok", false}, {"message", "无法创建地图保存目录: " + std::string(ex.what())}};
  }
  const auto directory = std::filesystem::path(map_save_directory_) / requested_name;
  std::filesystem::create_directories(directory);
  const auto path = (directory / requested_name).string();
  auto request = std::make_shared<SaveMap::Request>();
  request->name.data = path;
  {
    std::lock_guard<std::mutex> lock(task_mutex_);
    appendTaskLogLocked("提交保存地图: " + path);
  }
  map_save_client_->async_send_request(request,
    [this, path](rclcpp::Client<SaveMap>::SharedFuture future) {
      std::string message;
      try {
        const auto result = future.get()->result;
        message = result == SaveMap::Response::RESULT_SUCCESS ?
          "地图保存成功: " + path : "地图保存失败，服务返回码 " + std::to_string(result);
      } catch (const std::exception & ex) {
        message = "地图保存服务异常: " + std::string(ex.what());
      }
      appendTaskLog(message);
    });
  return {{"t", "result"}, {"ok", true}, {"message", "已提交地图保存请求"}};
  }

Json PickerWebConsoleNode::serializeMap(const std::string & requested_name)
{
  if (!map_serialize_client_->service_is_ready()) {
    return {{"t", "result"}, {"ok", false}, {"message", "地图序列化服务尚未启动"}};
  }
  if (requested_name.empty() || requested_name.size() > 80U ||
    requested_name.find_first_not_of(
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-" ) != std::string::npos)
  {
    return {{"t", "result"}, {"ok", false}, {"message", "序列化文件名只能包含字母、数字、下划线和短横线"}};
  }
  try {
    const auto selected_map = selectedMapFile();
    if (!std::filesystem::is_regular_file(selected_map)) {
      return {{"t", "result"}, {"ok", false}, {"message", "请先选择地图"}};
    }
    std::filesystem::create_directories(mapDirectoryForMap(selected_map));
    const auto path = (mapDirectoryForMap(selected_map) / requested_name).string();
    auto request = std::make_shared<SerializePoseGraph::Request>();
    request->filename = path;
    {
      std::lock_guard<std::mutex> lock(task_mutex_);
      appendTaskLogLocked("提交序列化地图: " + path);
    }
    map_serialize_client_->async_send_request(request,
      [this, path](rclcpp::Client<SerializePoseGraph>::SharedFuture future) {
        std::string message;
        try {
          const auto result = future.get()->result;
          message = result == SerializePoseGraph::Response::RESULT_SUCCESS ?
            "地图序列化成功: " + path : "地图序列化失败，服务返回码 " + std::to_string(result);
        } catch (const std::exception & ex) {
          message = "地图序列化服务异常: " + std::string(ex.what());
        }
        appendTaskLog(message);
      });
    return { {"t", "result"}, {"ok", true}, {"message", "已提交地图序列化请求"} };
  } catch (const std::exception & ex) {
    return { {"t", "result"}, {"ok", false}, {"message", "无法创建序列化目录: " + std::string(ex.what())} };
  }
  }

std::string PickerWebConsoleNode::selectedMapFile()
{
  std::lock_guard<std::mutex> lock(map_library_mutex_);
  return selected_map_file_.empty() ? default_map_file_ : selected_map_file_;
  }

std::string PickerWebConsoleNode::selectedPosegraphFile()
{
  std::lock_guard<std::mutex> lock(map_library_mutex_);
  return selected_posegraph_file_;
  }

bool PickerWebConsoleNode::mapFileWithinRoot(const std::filesystem::path & map_file) const
{
  std::error_code error;
  const auto root = std::filesystem::weakly_canonical(map_save_directory_, error);
  if (error) return false;
  const auto map = std::filesystem::weakly_canonical(map_file, error);
  if (error || !std::filesystem::is_regular_file(map, error)) return false;
  return map.parent_path().parent_path() == root && pathWithin(root, map);
  }

bool PickerWebConsoleNode::posegraphExists(const std::filesystem::path & base)
{
  std::error_code error;
  return std::filesystem::is_regular_file(base.string() + ".posegraph", error) &&
    std::filesystem::is_regular_file(base.string() + ".data", error);
  }

bool PickerWebConsoleNode::validMapName(const std::string & name)
{
  return !name.empty() && name.size() <= 64U &&
         name.find_first_not_of(
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-" ) == std::string::npos;
  }

Json PickerWebConsoleNode::loadMapEdit(const std::string & name)
{
  if (!validMapName(name)) return {{"t", "result"}, {"ok", false}, {"message", "地图名无效"}};
  const auto yaml = std::filesystem::path(map_save_directory_) / name / (name + ".yaml");
  if (!std::filesystem::is_regular_file(yaml)) {
    return {{"t", "result"}, {"ok", false}, {"message", "只支持编辑已保存到 maps 目录的地图"}};
  }
  try {
    auto frame = editMapFrame(yaml, map_save_directory_);
    const uint32_t meta_size = static_cast<uint32_t>(frame[1]) |
      (static_cast<uint32_t>(frame[2]) << 8U) |
      (static_cast<uint32_t>(frame[3]) << 16U) |
      (static_cast<uint32_t>(frame[4]) << 24U);
    const auto meta = Json::parse(std::string(frame.begin() + 5, frame.begin() + 5 + meta_size));
    const std::vector<uint8_t> pixels(frame.begin() + 5 + meta_size, frame.end());
    return {{"t", "map_edit"}, {"meta", meta}, {"pixels_b64", base64Encode(pixels)},
      {"virtual_walls", readVirtualWalls(yaml.string())}};
  } catch (const std::exception & ex) {
    return {{"t", "result"}, {"ok", false}, {"message", "地图读取失败: " + std::string(ex.what())}};
  }
  }

Json PickerWebConsoleNode::saveMapEditVirtualWalls(const std::string & name, const Json & walls)
{
  if (!validMapName(name) || !walls.is_array()) {
    return {{"t", "result"}, {"ok", false}, {"message", "地图名或虚拟墙数据无效"}};
  }
  const auto yaml = std::filesystem::path(map_save_directory_) / name / (name + ".yaml");
  if (!std::filesystem::is_regular_file(yaml)) {
    return {{"t", "result"}, {"ok", false}, {"message", "目标地图不存在"}};
  }
  std::string validation_error;
  if (!validateVirtualWalls(walls, validation_error)) {
    return {{"t", "result"}, {"ok", false}, {"message", validation_error}};
  }
  Json normalized = Json::array();
  std::set<uint64_t> ids;
  uint64_t next_id = 1;
  for (const auto & wall : walls) {
    if (!validVirtualWall(wall)) {
      return {{"t", "result"}, {"ok", false}, {"message", "虚拟墙坐标无效"}};
    }
    auto copy = wall;
    uint64_t id = copy.value("id", uint64_t{0});
    if (id == 0 || ids.count(id) != 0U) {
      while (ids.count(next_id) != 0U) ++next_id;
      id = next_id++;
    }
    ids.insert(id);
    if (id >= next_id) next_id = id + 1U;
    copy["id"] = id;
    normalized.push_back(std::move(copy));
  }
  if (!validateVirtualWalls(normalized, validation_error)) {
    return {{"t", "result"}, {"ok", false}, {"message", validation_error}};
  }
  if (!saveVirtualWallsFile(yaml.string(), normalized)) {
    return {{"t", "result"}, {"ok", false}, {"message", "虚拟墙保存失败"}};
  }
  if (selectedMapFile() == std::filesystem::absolute(yaml).lexically_normal().string()) {
    {
      std::lock_guard<std::mutex> lock(virtual_wall_mutex_);
      virtual_walls_ = std::vector<Json>(normalized.begin(), normalized.end());
      next_virtual_wall_id_ = next_id;
      virtual_wall_map_file_ = yaml.string();
    }
    clearCostmaps();
    publishVirtualWalls();
  }
  return {{"t", "result"}, {"ok", true}, {"message", "虚拟墙已保存"},
    {"map_name", name}, {"virtual_walls", normalized}};
  }

Json PickerWebConsoleNode::saveMapEdit(const std::string & name, const std::string & source,
  const std::string & pixels_b64)
{
  if (!validMapName(name) || !validMapName(source) || pixels_b64.empty()) {
    return {{"t", "result"}, {"ok", false}, {"message", "地图名或编辑数据无效"}};
  }
  const auto directory = std::filesystem::path(map_save_directory_);
  const auto target_directory = directory / name;
  const auto source_yaml_candidate = directory / source / (source + ".yaml");
  const auto target_yaml = target_directory / (name + ".yaml");
  const auto target_pgm = target_directory / (name + ".pgm");
  if (!std::filesystem::is_regular_file(source_yaml_candidate)) {
    return {{"t", "result"}, {"ok", false}, {"message", "原地图不存在或不可编辑"}};
  }
  const auto target_route = target_directory / (name + ".geojson");
  if (name != source && std::filesystem::exists(target_directory)) {
    return {{"t", "result"}, {"ok", false}, {"message", "目标地图名称已存在"}};
  }
  const auto decoded = base64Decode(pixels_b64);
  if (!decoded || decoded->empty() || decoded->size() > 4000000U) {
    return {{"t", "result"}, {"ok", false}, {"message", "编辑地图数据无效或过大"}};
  }
  try {
    const auto source_yaml = checkedMapYaml(source_yaml_candidate, directory);
    if (source_yaml.filename() != source_yaml_candidate.filename()) {
      throw std::runtime_error("原地图 YAML 文件名无效");
    }
    const auto source_directory = source_yaml.parent_path();
    const auto source_route = routeFileForMap(source_yaml.string());
    const auto source_walls = virtualWallFileForMap(source_yaml.string());
    const auto target_walls = target_directory / (name + ".virtual_walls.json");
    const auto temp_pgm = target_directory / (name + ".pgm.tmp");
    const auto temp_yaml = target_directory / (name + ".yaml.tmp");
    if (!safeMapSidecarPath(target_pgm) || !safeMapSidecarPath(target_yaml) ||
      !safeMapSidecarPath(temp_pgm) || !safeMapSidecarPath(temp_yaml) ||
      !safeMapSidecarPath(target_route) || !safeMapSidecarPath(target_walls))
    {
      throw std::runtime_error("目标地图资源越过 maps 目录边界");
    }
    std::filesystem::create_directories(target_directory);
    const auto source_frame = editMapFrame(source_yaml, map_save_directory_);
    const uint32_t meta_size = static_cast<uint32_t>(source_frame[1]) |
      (static_cast<uint32_t>(source_frame[2]) << 8U) |
      (static_cast<uint32_t>(source_frame[3]) << 16U) |
      (static_cast<uint32_t>(source_frame[4]) << 24U);
    const auto meta = Json::parse(std::string(
        source_frame.begin() + 5, source_frame.begin() + 5 + meta_size));
    const auto width = meta.at("width").get<uint32_t>();
    const auto height = meta.at("height").get<uint32_t>();
    if (decoded->size() != static_cast<size_t>(width) * height) {
      throw std::runtime_error("像素数量与原图尺寸不一致");
    }
    std::ifstream input(source_yaml);
    if (!input) throw std::runtime_error("无法读取原地图 YAML");
    std::string resolution_line = "resolution: 0.05";
    std::string origin_line = "origin: [0.0, 0.0, 0.0]";
    std::string posegraph_line;
    std::string line;
    while (std::getline(input, line)) {
      if (line.rfind("resolution:", 0U) == 0U) resolution_line = line;
      if (line.rfind("origin:", 0U) == 0U) origin_line = line;
      if (line.rfind("slam_posegraph_file:", 0U) == 0U) posegraph_line = line;
    }
    const auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
    {
      std::ofstream pgm(temp_pgm, std::ios::binary | std::ios::trunc);
      pgm << "P5\n" << width << " " << height << "\n255\n";
      for (const auto value : *decoded) {
        const uint8_t pixel = value < 80U ? 0U : (value > 200U ? 254U : 205U);
        pgm.write(reinterpret_cast<const char *>(&pixel), 1);
      }
      if (!pgm) throw std::runtime_error("无法写入 PGM");
    }
    {
      std::ofstream yaml(temp_yaml, std::ios::trunc);
      yaml << "image: " << name << ".pgm\nmode: trinary\n" << resolution_line << "\n" <<
        origin_line << "\nnegate: 0\noccupied_thresh: 0.65\nfree_thresh: 0.196\n";
      if (!posegraph_line.empty()) yaml << posegraph_line << "\n";
      if (!yaml) throw std::runtime_error("无法写入 YAML");
    }
    if (name == source && std::filesystem::exists(target_pgm)) {
      const auto backup_directory = directory / "_backup";
      const auto backup_pgm = backup_directory / (name + "-" + std::to_string(timestamp) + ".pgm");
      const auto backup_yaml = backup_directory / (name + "-" + std::to_string(timestamp) + ".yaml");
      if (!safeMapSidecarPath(backup_pgm) || !safeMapSidecarPath(backup_yaml)) {
        throw std::runtime_error("地图备份路径越过 maps 目录边界");
      }
      std::filesystem::create_directories(backup_directory);
      std::filesystem::copy_file(target_pgm, backup_pgm);
      std::filesystem::copy_file(target_yaml, backup_yaml);
    }
    std::filesystem::rename(temp_pgm, target_pgm);
    std::filesystem::rename(temp_yaml, target_yaml);
    if (name != source && !source_route.empty() &&
      std::filesystem::is_regular_file(source_route) && safeMapSidecarPath(source_route)) {
      std::filesystem::copy_file(source_route, target_route);
    }
    if (name != source) {
      for (const auto & entry : std::filesystem::directory_iterator(source_directory)) {
        if (entry.path().extension() == ".posegraph" || entry.path().extension() == ".data") {
          if (!safeMapSidecarPath(entry.path())) {
            throw std::runtime_error("位姿图资源越过 maps 目录边界");
          }
          const auto source_sidecar = canonicalPath(entry.path(), "位姿图资源");
          if (source_sidecar.parent_path() != source_directory) {
            throw std::runtime_error("位姿图资源不在原地图目录内");
          }
          const auto target_sidecar = target_directory / source_sidecar.filename();
          if (!safeMapSidecarPath(target_sidecar)) {
            throw std::runtime_error("位姿图目标路径越过 maps 目录边界");
          }
          std::filesystem::copy_file(source_sidecar, target_sidecar);
        }
      }
      if (!source_walls.empty() && std::filesystem::is_regular_file(source_walls) &&
        safeMapSidecarPath(source_walls)) {
        std::filesystem::copy_file(source_walls, target_walls,
          std::filesystem::copy_options::overwrite_existing);
      }
    }
    if (selectedMapFile() == std::filesystem::absolute(target_yaml).lexically_normal().string()) {
      loadStaticMap(target_yaml.string());
      loadVirtualWalls(target_yaml.string());
    }
    return {{"t", "result"}, {"ok", true}, {"message", "地图已保存"}, {"map_name", name}};
  } catch (const std::exception & ex) {
    return {{"t", "result"}, {"ok", false}, {"message", "保存失败: " + std::string(ex.what())}};
  }
  }

Json PickerWebConsoleNode::listMaps()
{
  Json maps = Json::array();
  std::error_code scan_error;
  const auto configured_maps_directory = std::filesystem::path(map_save_directory_);
  if (!std::filesystem::is_directory(configured_maps_directory, scan_error)) {
    return {{"t", "maps"}, {"maps", maps}, {"selected", selectedMapFile()}};
  }
  const auto maps_directory = std::filesystem::weakly_canonical(configured_maps_directory, scan_error);
  if (scan_error) return {{"t", "maps"}, {"maps", maps}, {"selected", selectedMapFile()}};
  for (const auto & entry : std::filesystem::directory_iterator(maps_directory, scan_error)) {
    if (scan_error || !entry.is_directory()) continue;
    try {
      const auto map_directory = canonicalPath(entry.path(), "地图目录");
      if (map_directory.parent_path() != maps_directory || !pathWithin(maps_directory, map_directory)) continue;
      const auto yaml_candidate = map_directory / (map_directory.filename().string() + ".yaml");
      if (!std::filesystem::is_regular_file(yaml_candidate)) continue;
      const auto yaml_path = canonicalPath(yaml_candidate, "地图 YAML");
      if (yaml_path.parent_path() != map_directory) continue;
      std::error_code error;
      std::ifstream yaml(yaml_path);
      std::string line;
      std::string image_name;
      std::string configured_posegraph;
      while (std::getline(yaml, line)) {
        const auto image_key = line.find("image:");
        if (image_key != std::string::npos) {
          image_name = line.substr(image_key + 6U);
          const auto first = image_name.find_first_not_of(" \t\"'");
          const auto last = image_name.find_last_not_of(" \t\"'\r");
          image_name = first == std::string::npos ? "" : image_name.substr(first, last - first + 1U);
        }
        const auto posegraph_key = line.find("slam_posegraph_file:");
        if (posegraph_key != std::string::npos) {
          configured_posegraph = line.substr(posegraph_key + 20U);
          const auto first = configured_posegraph.find_first_not_of(" \t\"'");
          const auto last = configured_posegraph.find_last_not_of(" \t\"'\r");
          configured_posegraph = first == std::string::npos ? "" :
            configured_posegraph.substr(first, last - first + 1U);
        }
      }
      if (image_name.empty()) continue;
      const auto image_path = checkedMapResource(yaml_path, image_name, maps_directory, "地图 PGM");
      const auto size = std::filesystem::file_size(yaml_path, error) +
        std::filesystem::file_size(image_path, error);
      if (error) continue;
      std::string posegraph_file;
      if (!configured_posegraph.empty()) {
        const auto configured_path = std::filesystem::path(configured_posegraph);
        if (configured_path.is_absolute() || hasParentPathComponent(configured_path)) continue;
        const auto base = yaml_path.parent_path() / configured_path;
        if (posegraphExists(base)) {
          const auto posegraph = canonicalPath(base.string() + ".posegraph", "位姿图");
          const auto data = canonicalPath(base.string() + ".data", "位姿图数据");
          if (!pathWithin(maps_directory, posegraph) || !pathWithin(maps_directory, data)) continue;
          posegraph_file = base.string();
        }
      }
      const auto file_time = std::filesystem::last_write_time(yaml_path, error);
      if (error) continue;
      const auto system_time = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        file_time - decltype(file_time)::clock::now() + std::chrono::system_clock::now());
      const auto time = std::chrono::duration_cast<std::chrono::milliseconds>(
        system_time.time_since_epoch()).count();
      maps.push_back({{"name", yaml_path.stem().string()}, {"path", yaml_path.string()},
        {"size_kb", size / 1024U}, {"mtime", time},
        {"posegraph", posegraph_file},
        {"route_file", routeFileForMap(yaml_path.string())},
        {"route_exists", std::filesystem::is_regular_file(routeFileForMap(yaml_path.string()))},
        {"editable", yaml_path.parent_path().parent_path() == maps_directory}});
    } catch (const std::exception & ex) {
      RCLCPP_WARN(get_logger(), "忽略越过地图目录边界的地图条目 %s: %s",
        entry.path().c_str(), ex.what());
    }
  }
  std::sort(maps.begin(), maps.end(), [](const Json & lhs, const Json & rhs) {
    return lhs.value("mtime", int64_t{0}) > rhs.value("mtime", int64_t{0});
  });
  return {{"t", "maps"}, {"maps", maps}, {"selected", selectedMapFile()}};
  }

Json PickerWebConsoleNode::selectMap(const std::string & path)
{
  const auto available = listMaps();
  const auto found = std::find_if(available["maps"].begin(), available["maps"].end(),
    [&path](const Json & map) {return map.value("path", "") == path;});
  if (found == available["maps"].end()) {
    return {{"t", "result"}, {"ok", false}, {"message", "地图不存在或格式无效"}};
  }
  {
    std::lock_guard<std::mutex> lock(map_library_mutex_);
    selected_map_file_ = path;
    selected_posegraph_file_ = found->value("posegraph", "");
  }
  loadRouteNodes(routeFileForMap(path));
  loadStaticMap(path);
  loadVirtualWalls(path);
  return {{"t", "result"}, {"ok", true},
    {"message", "已选择地图: " + found->value("name", "")},
    {"selected_map_file", path},
    {"selected_slam_posegraph_file", found->value("posegraph", "")}};
  }

Json PickerWebConsoleNode::renameMap(const std::string & old_name, const std::string & new_name)
{
  if (!validMapName(old_name) || !validMapName(new_name)) {
    return {{"t", "result"}, {"ok", false}, {"message", "地图名只能包含字母、数字、下划线和短横线"}};
  }
  const std::filesystem::path directory = map_save_directory_;
  const auto old_directory = directory / old_name;
  const auto new_directory = directory / new_name;
  const auto old_yaml = old_directory / (old_name + ".yaml");
  const auto new_yaml = new_directory / (new_name + ".yaml");
  if (!std::filesystem::is_regular_file(old_yaml) || std::filesystem::exists(new_directory)) {
    return {{"t", "result"}, {"ok", false}, {"message", "地图不存在或新名称已被占用"}};
  }
  std::error_code error;
  std::filesystem::rename(old_directory, new_directory, error);
  if (error) return {{"t", "result"}, {"ok", false}, {"message", "重命名地图失败: " + error.message()}};
  const auto old_route = new_directory / (old_name + ".geojson");
  const auto new_route = new_directory / (new_name + ".geojson");
  if (std::filesystem::exists(old_route)) std::filesystem::rename(old_route, new_route, error);
  if (error) return {{"t", "result"}, {"ok", false}, {"message", "重命名路网失败: " + error.message()}};
  const auto old_walls = new_directory / (old_name + ".virtual_walls.json");
  const auto new_walls = new_directory / (new_name + ".virtual_walls.json");
  if (std::filesystem::exists(old_walls)) std::filesystem::rename(old_walls, new_walls, error);
  if (error) return {{"t", "result"}, {"ok", false}, {"message", "重命名虚拟墙文件失败: " + error.message()}};
  {
    std::ifstream input(new_yaml);
    std::string contents((std::istreambuf_iterator<char>(input)), {});
    const auto key = contents.find("image:");
    if (key != std::string::npos) {
      const auto end = contents.find('\n', key);
      contents.replace(key, end == std::string::npos ? contents.size() - key : end - key,
        "image: " + new_name + ".pgm");
      std::ofstream output(new_yaml, std::ios::trunc);
      output << contents;
    }
  }
  const bool selected = selectedMapFile() == std::filesystem::absolute(old_yaml).lexically_normal().string();
  {
    std::lock_guard<std::mutex> lock(map_library_mutex_);
    if (selected) {
      selected_map_file_ = std::filesystem::absolute(new_yaml).lexically_normal().string();
    }
  }
  if (selected) {
    loadStaticMap(new_yaml.string());
    loadVirtualWalls(new_yaml.string());
  }
  return {{"t", "result"}, {"ok", true}, {"message", "地图已重命名"}};
  }

Json PickerWebConsoleNode::deleteMap(const std::string & name)
{
  if (!validMapName(name)) return {{"t", "result"}, {"ok", false}, {"message", "地图名无效"}};
  const std::filesystem::path directory = std::filesystem::path(map_save_directory_) / name;
  const auto yaml = directory / (name + ".yaml");
  const bool selected = selectedMapFile() == std::filesystem::absolute(yaml).lexically_normal().string();
  if (!std::filesystem::is_regular_file(yaml)) {
    return {{"t", "result"}, {"ok", false}, {"message", "只允许删除 maps 目录中的已保存地图"}};
  }
  std::error_code error;
  std::filesystem::remove_all(directory, error);
  if (error) return {{"t", "result"}, {"ok", false}, {"message", "删除地图失败: " + error.message()}};
  if (selected) {
    const auto remaining = listMaps();
    std::string next = remaining["maps"].empty() ? "" : remaining["maps"][0].value("path", "");
    {
      std::lock_guard<std::mutex> lock(map_library_mutex_);
      selected_map_file_ = next;
    }
    loadRouteNodes(routeFileForMap(next));
    loadStaticMap(next);
    loadVirtualWalls(next);
  }
  return {{"t", "result"}, {"ok", true}, {"message", "地图已删除"}};
  }

}  // namespace picker_studio::web_detail
