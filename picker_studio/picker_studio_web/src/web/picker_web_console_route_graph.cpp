#include "picker_web_console_node_internal.hpp"

namespace picker_studio::web_detail
{

void PickerWebConsoleNode::loadRouteNodes(const std::string & filepath)
{
  std::lock_guard<std::mutex> lock(route_mutex_);
  route_nodes_ = Json::array();
  route_edges_ = Json::array();
  route_document_ = {{"type", "FeatureCollection"}};
  route_dirty_ = false;
  try {
    std::ifstream file(filepath);
    if (!file) return;  // 新地图尚未创建路网，第一次保存时创建同名文件。
    const auto document = Json::parse(file);
    route_document_ = document;
    route_document_.erase("features");
    for (const auto & feature : document.at("features")) {
      const auto geometry = feature.value("geometry", Json::object());
      const auto properties = feature.value("properties", Json::object());
      const auto type = geometry.value("type", "");
      if (type == "Point") {
        const auto & coordinates = geometry.at("coordinates");
        route_nodes_.push_back({
          {"id", properties.at("id")}, {"x", coordinates.at(0)},
          {"y", coordinates.at(1)}, {"name", properties.value("name", "")},
          {"frame", properties.value("frame", "map")}, {"properties", properties}
        });
      } else if (type == "LineString" || type == "MultiLineString") {
        Json points = Json::array();
        const auto coordinates = geometry.value("coordinates", Json::array());
        Json lines = type == "LineString" ? Json::array({coordinates}) : coordinates;
        for (const auto & line : lines) {
          for (const auto & point : line) {
            if (point.is_array() && point.size() >= 2 && point.at(0).is_number() && point.at(1).is_number()) {
              points.push_back({point.at(0), point.at(1)});
            }
          }
        }
        route_edges_.push_back({
            {"id", properties.value("id", 0)},
            {"start_id", properties.value("startid", 0)},
            {"end_id", properties.value("endid", 0)},
            {"points", points}, {"frame", properties.value("frame", "map")},
            {"geometry_type", type}, {"properties", properties}
          });
      }
    }
    // 部分现有 GeoJSON 边只存起终 ID，没有坐标。全部节点加载后补出连线。
    for (auto & edge : route_edges_) {
      if (edge["points"].size() >= 2) continue;
      const auto node_for = [this](int id) {
          return std::find_if(route_nodes_.begin(), route_nodes_.end(),
            [id](const Json & node) { return node.value("id", -1) == id; });
        };
      const auto start = node_for(edge.value("start_id", -1));
      const auto end = node_for(edge.value("end_id", -1));
      if (start != route_nodes_.end() && end != route_nodes_.end()) {
        edge["points"] = {{start->at("x"), start->at("y")}, {end->at("x"), end->at("y")}};
      }
    }
  } catch (const std::exception & ex) {
    RCLCPP_WARN(get_logger(), "Cannot load roadnet nodes from %s: %s",
      filepath.c_str(), ex.what());
  }
  }

std::string PickerWebConsoleNode::routeFileForMap(const std::string & map_file) const
{
  const auto path = std::filesystem::path(map_file);
  if (!mapFileWithinRoot(path)) return {};
  const auto canonical_map = canonicalPath(path, "地图 YAML");
  const auto candidate = canonical_map.parent_path() / (canonical_map.stem().string() + ".geojson");
  if (!safeMapSidecarPath(candidate)) return {};
  return candidate.string();
  }

Json PickerWebConsoleNode::saveRouteGraph()
{
  const auto map_file = selectedMapFile();
  if (!std::filesystem::is_regular_file(map_file)) {
    return {{"t", "result"}, {"ok", false}, {"message", "请先选择配套地图"}};
  }
  const auto filepath = routeFileForMap(map_file);
  if (filepath.empty()) {
    return {{"t", "result"}, {"ok", false}, {"message", "路网文件路径越过地图目录边界"}};
  }
  try {
    const auto parent = std::filesystem::path(filepath).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent);
    std::lock_guard<std::mutex> lock(route_mutex_);
    Json document = route_document_;
    document["type"] = "FeatureCollection";
    document["features"] = Json::array();
    for (const auto & node : route_nodes_) {
      Json properties = node.value("properties", Json::object());
      properties["id"] = node.value("id", 0);
      properties["name"] = node.value("name", "");
      properties["frame"] = node.value("frame", "map");
      document["features"].push_back({
        {"type", "Feature"},
        {"geometry", {{"type", "Point"}, {"coordinates", {node.value("x", 0.0), node.value("y", 0.0)}}}},
        {"properties", properties}
      });
    }
    for (const auto & edge : route_edges_) {
      Json properties = edge.value("properties", Json::object());
      properties["id"] = edge.value("id", 0);
      properties["startid"] = edge.value("start_id", 0);
      properties["endid"] = edge.value("end_id", 0);
      properties["frame"] = edge.value("frame", "map");
      const auto type = edge.value("geometry_type", "LineString");
      const auto points = edge.value("points", Json::array());
      document["features"].push_back({
        {"type", "Feature"},
        {"geometry", {{"type", type}, {"coordinates",
          type == "MultiLineString" ? Json::array({points}) : points}}},
        {"properties", properties}
      });
    }
    const auto temp_file = filepath + ".tmp";
    if (!safeMapSidecarPath(temp_file)) {
      throw std::runtime_error("route graph temporary file is outside the maps directory");
    }
    std::ofstream file(temp_file, std::ios::trunc);
    if (!file) throw std::runtime_error("cannot open route graph for writing");
    file << document.dump(2) << "\n";
    file.close();
    if (!file) throw std::runtime_error("cannot write route graph");
    std::filesystem::rename(temp_file, filepath);
    route_dirty_ = false;
    return {{"t", "result"}, {"ok", true}, {"message", "路网已保存"},
      {"route_file", filepath}, {"route_saved", true}};
  } catch (const std::exception & ex) {
    return {{"t", "result"}, {"ok", false}, {"message", "保存路网失败: " + std::string(ex.what())}};
  }
  }

Json PickerWebConsoleNode::addRouteNode(double x, double y, const std::string & name)
{
  if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 10000.0 || std::abs(y) > 10000.0) {
    return {{"t", "result"}, {"ok", false}, {"message", "节点坐标无效"}};
  }
  std::lock_guard<std::mutex> lock(route_mutex_);
  uint16_t id = 0;
  for (const auto & node : route_nodes_) id = std::max<uint16_t>(id, node.value("id", 0));
  if (!route_nodes_.empty()) ++id;
  route_nodes_.push_back({{"id", id}, {"x", x}, {"y", y}, {"name", name}, {"frame", "map"}});
  route_dirty_ = true;
  return {{"t", "result"}, {"ok", true}, {"message", "已添加路网节点"}, {"node_id", id}};
  }

Json PickerWebConsoleNode::addRouteEdge(uint16_t start_id, uint16_t end_id)
{
  if (start_id == end_id) return {{"t", "result"}, {"ok", false}, {"message", "不能连接同一个节点"}};
  std::lock_guard<std::mutex> lock(route_mutex_);
  const auto find_node = [this](uint16_t id) {
    return std::find_if(route_nodes_.begin(), route_nodes_.end(), [id](const Json & n) { return n.value("id", -1) == id; });
  };
  if (find_node(start_id) == route_nodes_.end() || find_node(end_id) == route_nodes_.end()) {
    return {{"t", "result"}, {"ok", false}, {"message", "节点不存在"}};
  }
  for (const auto & edge : route_edges_) {
    if (edge.value("start_id", 0) == start_id && edge.value("end_id", 0) == end_id) {
      return {{"t", "result"}, {"ok", false}, {"message", "连接已存在"}};
    }
  }
  uint16_t id = 0;
  for (const auto & edge : route_edges_) id = std::max<uint16_t>(id, edge.value("id", 0));
  if (!route_edges_.empty()) ++id;
  const auto & start = *find_node(start_id);
  const auto & end = *find_node(end_id);
  route_edges_.push_back({{"id", id}, {"start_id", start_id}, {"end_id", end_id},
    {"points", {{start.value("x", 0.0), start.value("y", 0.0)}, {end.value("x", 0.0), end.value("y", 0.0)}}}, {"frame", "map"}});
  route_dirty_ = true;
  return {{"t", "result"}, {"ok", true}, {"message", "已连接路网节点"}, {"edge_id", id}};
  }

Json PickerWebConsoleNode::deleteRouteNode(uint16_t id)
{
  std::lock_guard<std::mutex> lock(route_mutex_);
  const auto old_size = route_nodes_.size();
  route_nodes_.erase(std::remove_if(route_nodes_.begin(), route_nodes_.end(), [id](const Json & n) { return n.value("id", 0) == id; }), route_nodes_.end());
  route_edges_.erase(std::remove_if(route_edges_.begin(), route_edges_.end(), [id](const Json & e) { return e.value("start_id", 0) == id || e.value("end_id", 0) == id; }), route_edges_.end());
  if (route_nodes_.size() != old_size) route_dirty_ = true;
  return {{"t", "result"}, {"ok", route_nodes_.size() != old_size}, {"message", route_nodes_.size() != old_size ? "节点已删除" : "节点不存在"}};
  }

Json PickerWebConsoleNode::deleteRouteEdge(uint16_t id)
{
  std::lock_guard<std::mutex> lock(route_mutex_);
  const auto old_size = route_edges_.size();
  route_edges_.erase(std::remove_if(route_edges_.begin(), route_edges_.end(), [id](const Json & e) { return e.value("id", 0) == id; }), route_edges_.end());
  if (route_edges_.size() != old_size) route_dirty_ = true;
  return {{"t", "result"}, {"ok", route_edges_.size() != old_size}, {"message", route_edges_.size() != old_size ? "连接已删除" : "连接不存在"}};
  }

Json PickerWebConsoleNode::adjustRouteClearance(
  const std::vector<uint16_t> & ids, const double left_target, const double right_target,
  const std::string & priority, const std::string & wall_source)
{
  if (!std::isfinite(left_target) || !std::isfinite(right_target) ||
    left_target < 0.0 || right_target < 0.0 || left_target > 20.0 || right_target > 20.0)
  {
    return {{"t", "result"}, {"ok", false}, {"message", "目标距离必须在 0 到 20 米之间"}};
  }
  if (ids.empty()) return {{"t", "result"}, {"ok", false}, {"message", "请先选择节点"}};
  if (priority != "left" && priority != "right") {
    return {{"t", "result"}, {"ok", false}, {"message", "优先侧无效"}};
  }
  if (wall_source != "actual" && wall_source != "virtual") {
    return {{"t", "result"}, {"ok", false}, {"message", "墙体来源无效"}};
  }

  std::lock_guard<std::mutex> route_lock(route_mutex_);
  std::optional<nav_msgs::msg::OccupancyGrid> map;
  if (wall_source == "actual") {
    std::lock_guard<std::mutex> data_lock(data_mutex_);
    if (route_map_frame_cache_.size() < 5U || route_map_frame_cache_[0] != 6U) {
      return {{"t", "result"}, {"ok", false}, {"message", "静态地图尚未加载"}};
    }
    const auto & frame = route_map_frame_cache_;
    const uint32_t length = static_cast<uint32_t>(frame[1]) |
      (static_cast<uint32_t>(frame[2]) << 8U) |
      (static_cast<uint32_t>(frame[3]) << 16U) |
      (static_cast<uint32_t>(frame[4]) << 24U);
    if (5U + length > frame.size()) {
      return {{"t", "result"}, {"ok", false}, {"message", "静态地图数据无效"}};
    }
    const auto meta = Json::parse(std::string(
      reinterpret_cast<const char *>(frame.data() + 5), length));
    map.emplace();
    map->info.width = meta.value("width", 0U);
    map->info.height = meta.value("height", 0U);
    map->info.resolution = meta.value("resolution", 0.0);
    map->info.origin.position.x = meta.value("origin_x", 0.0);
    map->info.origin.position.y = meta.value("origin_y", 0.0);
    const double yaw = meta.value("origin_yaw", 0.0);
    tf2::Quaternion q;
    q.setRPY(0.0, 0.0, yaw);
    map->info.origin.orientation.x = q.x();
    map->info.origin.orientation.y = q.y();
    map->info.origin.orientation.z = q.z();
    map->info.origin.orientation.w = q.w();
    const auto pixels = frame.begin() + 5 + length;
    map->data.assign(pixels, frame.end());
    if (map->info.width == 0U || map->info.height == 0U || map->info.resolution <= 0.0 ||
      map->data.size() < static_cast<size_t>(map->info.width) * map->info.height)
    {
      return {{"t", "result"}, {"ok", false}, {"message", "静态地图尺寸无效"}};
    }
  }
  const auto virtual_walls = virtualWallsJson();

  const auto find_node = [this](uint16_t id) {
      return std::find_if(route_nodes_.begin(), route_nodes_.end(),
        [id](const Json & node) { return node.value("id", -1) == id; });
    };
  const auto point_for = [this, &find_node](uint16_t id) -> std::optional<std::array<double, 2>> {
      const auto it = find_node(id);
      if (it == route_nodes_.end()) return std::nullopt;
      return std::array<double, 2>{it->value("x", 0.0), it->value("y", 0.0)};
    };
  auto cell_occupied = [&map](double x, double y) {
    if (!map) return false;
      const auto & info = map->info;
      const double dx = x - info.origin.position.x;
      const double dy = y - info.origin.position.y;
      const double yaw = yawFromQuaternion(info.origin.orientation);
      const double mx = (std::cos(yaw) * dx + std::sin(yaw) * dy) / info.resolution;
      const double my = (-std::sin(yaw) * dx + std::cos(yaw) * dy) / info.resolution;
      const int ix = static_cast<int>(std::floor(mx));
      const int iy = static_cast<int>(std::floor(my));
      if (ix < 0 || iy < 0 || ix >= static_cast<int>(info.width) || iy >= static_cast<int>(info.height)) {
        return false;
      }
      return map->data[static_cast<size_t>(iy) * info.width + static_cast<size_t>(ix)] >= 100;
    };
  const auto ray_distance = [&cell_occupied, &map](double x, double y, double dx, double dy) {
    if (!map) return -1.0;
      constexpr double max_distance = 20.0;
      const double step = std::max(0.5 * map->info.resolution, 1e-3);
      for (double d = step; d <= max_distance; d += step) {
        if (cell_occupied(x + dx * d, y + dy * d)) return d;
      }
      return -1.0;
    };
  const auto fit_wall_distance = [&cell_occupied, &ray_distance, &map](
    double x, double y, double fx, double fy, double nx, double ny) {
      constexpr double corridor_half_length = 1.5;
      constexpr double max_lateral_distance = 20.0;
      if (!map) return -1.0;
      const double sample_step = std::max(2.0 * map->info.resolution, 0.05);
      const double ray_step = std::max(0.5 * map->info.resolution, 1e-3);
      std::vector<std::array<double, 2>> samples;
      for (double along = -corridor_half_length; along <= corridor_half_length + 1e-6;
        along += sample_step)
      {
        const double sx = x + fx * along;
        const double sy = y + fy * along;
        for (double lateral = ray_step; lateral <= max_lateral_distance; lateral += ray_step) {
          if (cell_occupied(sx + nx * lateral, sy + ny * lateral)) {
            samples.push_back({along, lateral});
            break;
          }
        }
      }
      if (samples.size() < 2U) return -1.0;

      const auto fit = [](const std::vector<std::array<double, 2>> & points) {
          double sum_x = 0.0, sum_y = 0.0, sum_xx = 0.0, sum_xy = 0.0;
          for (const auto & point : points) {
            sum_x += point[0]; sum_y += point[1];
            sum_xx += point[0] * point[0]; sum_xy += point[0] * point[1];
          }
          const double n = static_cast<double>(points.size());
          const double denominator = n * sum_xx - sum_x * sum_x;
          if (std::abs(denominator) < 1e-9) return std::array<double, 2>{0.0, sum_y / n};
          const double slope = (n * sum_xy - sum_x * sum_y) / denominator;
          return std::array<double, 2>{slope, (sum_y - slope * sum_x) / n};
        };
      auto coefficients = fit(samples);
      std::vector<std::array<double, 2>> inliers;
      const double residual_limit = std::max(0.12, 2.0 * map->info.resolution);
      for (const auto & point : samples) {
        if (std::abs(point[1] - (coefficients[0] * point[0] + coefficients[1])) <= residual_limit) {
          inliers.push_back(point);
        }
      }
      if (inliers.size() >= 2U) coefficients = fit(inliers);
      const double distance = coefficients[1] / std::sqrt(1.0 + coefficients[0] * coefficients[0]);
      return distance > 0.0 ? distance : -1.0;
    };
  const auto virtual_wall_distance = [&virtual_walls](double x, double y, double dx, double dy) {
      constexpr double max_distance = 20.0;
      double best = -1.0;
      for (const auto & wall : virtual_walls) {
        const double ax = wall.value("x1", 0.0), ay = wall.value("y1", 0.0);
        const double bx = wall.value("x2", 0.0), by = wall.value("y2", 0.0);
        const double sx = bx - ax, sy = by - ay;
        const double denominator = dx * sy - dy * sx;
        if (std::abs(denominator) < 1e-9) continue;
        const double qx = ax - x, qy = ay - y;
        const double distance = (qx * sy - qy * sx) / denominator;
        const double along = (qx * dy - qy * dx) / denominator;
        if (distance >= 0.0 && distance <= max_distance && along >= 0.0 && along <= 1.0 &&
          (best < 0.0 || distance < best)) best = distance;
      }
      return best;
    };

  std::size_t adjusted = 0U;
  std::vector<uint16_t> skipped;
  Json adjustment_details = Json::array();
  for (const auto id : ids) {
    const auto node_it = find_node(id);
    if (node_it == route_nodes_.end()) { skipped.push_back(id); continue; }
    std::vector<std::array<double, 2>> neighbors;
    for (const auto & edge : route_edges_) {
      const int start = edge.value("start_id", -1);
      const int end = edge.value("end_id", -1);
      if (start == id) {
        if (const auto p = point_for(static_cast<uint16_t>(end))) neighbors.push_back(*p);
      } else if (end == id) {
        if (const auto p = point_for(static_cast<uint16_t>(start))) neighbors.push_back(*p);
      }
    }
    if (neighbors.empty() || neighbors.size() > 2U) { skipped.push_back(id); continue; }
    const double x = node_it->value("x", 0.0), y = node_it->value("y", 0.0);
    double vx = 0.0, vy = 0.0;
    if (neighbors.size() == 1U) {
      vx = neighbors[0][0] - x; vy = neighbors[0][1] - y;
    } else {
      vx = neighbors[1][0] - neighbors[0][0]; vy = neighbors[1][1] - neighbors[0][1];
    }
    const double norm = std::hypot(vx, vy);
    if (norm < 1e-6) { skipped.push_back(id); continue; }
    vx /= norm; vy /= norm;
    const double lx = -vy, ly = vx, rx = vy, ry = -vx;
    const auto distance_for = [&](double dx, double dy, double nx, double ny) {
        if (wall_source == "virtual") return virtual_wall_distance(x, y, dx, dy);
        const double fitted = fit_wall_distance(x, y, vx, vy, nx, ny);
        return fitted > 0.0 ? fitted : ray_distance(x, y, nx, ny);
      };
    const double left_now = [&]() {
        return distance_for(lx, ly, lx, ly);
      }();
    const double right_now = [&]() {
        return distance_for(rx, ry, rx, ry);
      }();
    const double current = priority == "left" ? left_now : right_now;
    const double target = priority == "left" ? left_target : right_target;
    if (current < 0.0) { skipped.push_back(id); continue; }
    // 正方向指向对应一侧的墙；向墙靠近会降低该侧距离。
    const double shift = current - target;
    node_it->at("x") = x + (priority == "left" ? lx : rx) * shift;
    node_it->at("y") = y + (priority == "left" ? ly : ry) * shift;
    adjustment_details.push_back({
        {"id", id}, {"before_x", x}, {"before_y", y},
        {"after_x", node_it->value("x", x)}, {"after_y", node_it->value("y", y)},
        {"current_distance", current}, {"target_distance", target}, {"shift", shift}});
    ++adjusted;
  }
  for (auto & edge : route_edges_) {
    const auto start = find_node(static_cast<uint16_t>(edge.value("start_id", 0)));
    const auto end = find_node(static_cast<uint16_t>(edge.value("end_id", 0)));
    if (start != route_nodes_.end() && end != route_nodes_.end()) {
      const Json start_point = {start->value("x", 0.0), start->value("y", 0.0)};
      const Json end_point = {end->value("x", 0.0), end->value("y", 0.0)};
      auto & points = edge["points"];
      if (!points.is_array() || points.size() < 2U) {
        points = Json::array({start_point, end_point});
      } else {
        points[0] = start_point;
        points[points.size() - 1U] = end_point;
      }
    }
  }
  if (adjusted > 0U) route_dirty_ = true;
  std::string message = "已调整 " + std::to_string(adjusted) + " 个节点";
  if (!skipped.empty()) message += "，跳过 " + std::to_string(skipped.size()) + " 个节点（方向或占用栅格不可用）";
  return {{"t", "result"}, {"ok", adjusted > 0U}, {"message", message},
    {"route_adjusted", adjusted}, {"route_adjustments", adjustment_details},
    {"route_nodes", route_nodes_}, {"route_edges", route_edges_}};
  }

void PickerWebConsoleNode::sendRouteGoal(uint16_t goal_id)
{
  RoadNetNavigate::Goal goal;
  goal.goal_id = goal_id;
  goal.use_start_id = false;
  goal.travel_distance_m = 0.0F;
  route_client_->async_send_goal(goal);
  }

Json PickerWebConsoleNode::routeQueueJson()
{
  std::lock_guard<std::mutex> lock(queue_mutex_);
  Json queue = Json::array();
  for (const auto id : route_queue_) queue.push_back(id);
  return queue;
  }

void PickerWebConsoleNode::dispatchNextQueuedGoal()
{
  if (!route_client_->action_server_is_ready() || route_active_.load()) return;
  uint16_t next = 0;
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (route_queue_.empty()) return;
    next = route_queue_.front();
    route_queue_.erase(route_queue_.begin());
  }
  sendRouteGoal(next);
  }

}  // namespace picker_studio::web_detail
