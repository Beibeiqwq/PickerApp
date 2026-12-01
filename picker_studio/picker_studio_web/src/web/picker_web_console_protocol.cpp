#include "picker_web_console_node_internal.hpp"

namespace picker_studio::web_detail
{

double yawFromQuaternion(const geometry_msgs::msg::Quaternion & q)
{
  return std::atan2(2.0 * (q.w * q.z + q.x * q.y),
    1.0 - 2.0 * (q.y * q.y + q.z * q.z));
}

std::string workspaceRoot()
{
  return ProjectPaths::workspaceRoot().string();
}

std::string loadSecret(const char * value_env, const char * file_env, const char * name)
{
  const char * file_path = std::getenv(file_env);
  if (file_path && *file_path) {
    struct stat file_stat{};
    if (stat(file_path, &file_stat) != 0 || !S_ISREG(file_stat.st_mode) ||
      (file_stat.st_mode & 0777) != 0600)
    {
      throw std::invalid_argument(std::string(name) + " 密钥文件必须是权限为 0600 的普通文件");
    }
    std::ifstream file(file_path);
    if (!file) throw std::invalid_argument(std::string(name) + " 密钥文件无法读取");
    std::string value((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
    if (value.empty()) throw std::invalid_argument(std::string(name) + " 密钥不能为空");
    return value;
  }

  const char * value = std::getenv(value_env);
  if (!value || *value == '\0') {
    throw std::invalid_argument(
      std::string(name) + " 未配置，请设置 " + file_env + " 或受限环境变量 " + value_env);
  }
  std::string secret(value);
  while (!secret.empty() && std::isspace(static_cast<unsigned char>(secret.back()))) secret.pop_back();
  if (secret.empty()) throw std::invalid_argument(std::string(name) + " 密钥不能为空");
  return secret;
}

std::string base64Encode(const std::vector<uint8_t> & data)
{
  static constexpr char table[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve((data.size() + 2U) / 3U * 4U);
  for (size_t i = 0; i < data.size(); i += 3U) {
    const uint32_t a = data[i];
    const uint32_t b = i + 1U < data.size() ? data[i + 1U] : 0U;
    const uint32_t c = i + 2U < data.size() ? data[i + 2U] : 0U;
    const uint32_t value = (a << 16U) | (b << 8U) | c;
    out.push_back(table[(value >> 18U) & 63U]);
    out.push_back(table[(value >> 12U) & 63U]);
    out.push_back(i + 1U < data.size() ? table[(value >> 6U) & 63U] : '=');
    out.push_back(i + 2U < data.size() ? table[value & 63U] : '=');
  }
  return out;
}

std::optional<std::vector<uint8_t>> base64Decode(const std::string & text)
{
  static constexpr unsigned char invalid = 255U;
  static const std::array<unsigned char, 256> values = [] {
    std::array<unsigned char, 256> result{};
    result.fill(255U);
    const char * table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (unsigned int i = 0; i < 64U; ++i) result[static_cast<unsigned char>(table[i])] = i;
    return result;
  }();
  if (text.size() % 4U != 0U) return std::nullopt;
  std::vector<uint8_t> out;
  out.reserve(text.size() / 4U * 3U);
  for (size_t i = 0; i < text.size(); i += 4U) {
    if (values[static_cast<unsigned char>(text[i])] == invalid ||
      values[static_cast<unsigned char>(text[i + 1U])] == invalid) return std::nullopt;
    const uint32_t a = values[static_cast<unsigned char>(text[i])];
    const uint32_t b = values[static_cast<unsigned char>(text[i + 1U])];
    const bool pad_c = text[i + 2U] == '=';
    const bool pad_d = text[i + 3U] == '=';
    if ((!pad_c && values[static_cast<unsigned char>(text[i + 2U])] == invalid) ||
      (!pad_d && values[static_cast<unsigned char>(text[i + 3U])] == invalid) ||
      (pad_c && !pad_d)) return std::nullopt;
    const uint32_t c = pad_c ? 0U : values[static_cast<unsigned char>(text[i + 2U])];
    const uint32_t d = pad_d ? 0U : values[static_cast<unsigned char>(text[i + 3U])];
    const uint32_t value = (a << 18U) | (b << 12U) | (c << 6U) | d;
    out.push_back(static_cast<uint8_t>((value >> 16U) & 255U));
    if (!pad_c) out.push_back(static_cast<uint8_t>((value >> 8U) & 255U));
    if (!pad_d) out.push_back(static_cast<uint8_t>(value & 255U));
  }
  return out;
}

constexpr double kMaxVirtualWallLength = 200.0;
constexpr double kMaxVirtualWallTotalLength = 1000.0;
constexpr size_t kMaxVirtualWallSamples = 100000U;
constexpr double kVirtualWallSampleStep = 0.05;

bool validVirtualWall(const Json & wall)
{
  if (!wall.is_object() || !wall.contains("id")) return false;
  const double x1 = wall.value("x1", std::numeric_limits<double>::quiet_NaN());
  const double y1 = wall.value("y1", std::numeric_limits<double>::quiet_NaN());
  const double x2 = wall.value("x2", std::numeric_limits<double>::quiet_NaN());
  const double y2 = wall.value("y2", std::numeric_limits<double>::quiet_NaN());
  return std::isfinite(x1) && std::isfinite(y1) && std::isfinite(x2) && std::isfinite(y2) &&
         std::abs(x1) <= 10000.0 && std::abs(y1) <= 10000.0 &&
         std::abs(x2) <= 10000.0 && std::abs(y2) <= 10000.0 &&
         std::hypot(x2 - x1, y2 - y1) >= 1e-3 &&
         std::hypot(x2 - x1, y2 - y1) <= kMaxVirtualWallLength;
}

size_t virtualWallSamples(const Json & wall)
{
  const double length = std::hypot(wall.value("x2", 0.0) - wall.value("x1", 0.0),
    wall.value("y2", 0.0) - wall.value("y1", 0.0));
  return std::max<size_t>(2U, static_cast<size_t>(std::ceil(length / kVirtualWallSampleStep)) + 1U);
}

bool validateVirtualWalls(const Json & walls, std::string & error)
{
  if (!walls.is_array() || walls.size() > kMaxVirtualWalls) {
    error = "虚拟墙数量超过限制";
    return false;
  }
  double total_length = 0.0;
  size_t total_samples = 0U;
  for (const auto & wall : walls) {
    if (!validVirtualWall(wall)) {
      error = "虚拟墙坐标无效或单条长度超过限制";
      return false;
    }
    const double length = std::hypot(wall.value("x2", 0.0) - wall.value("x1", 0.0),
      wall.value("y2", 0.0) - wall.value("y1", 0.0));
    total_length += length;
    const auto samples = virtualWallSamples(wall);
    if (samples > kMaxVirtualWallSamples - std::min(total_samples, kMaxVirtualWallSamples)) {
      error = "虚拟墙采样点总数超过限制";
      return false;
    }
    total_samples += samples;
  }
  if (total_length > kMaxVirtualWallTotalLength) {
    error = "虚拟墙总长度超过限制";
    return false;
  }
  return true;
}

std::vector<uint8_t> mapFrame(const nav_msgs::msg::OccupancyGrid & map)
{
  Json meta = {
    {"width", map.info.width}, {"height", map.info.height},
    {"resolution", map.info.resolution},
    {"origin_x", map.info.origin.position.x},
    {"origin_y", map.info.origin.position.y},
    {"origin_yaw", yawFromQuaternion(map.info.origin.orientation)},
    {"frame", map.header.frame_id}
  };
  const auto meta_text = meta.dump();
  std::vector<uint8_t> frame(5U + meta_text.size() + map.data.size());
  frame[0] = 1;
  const auto length = static_cast<uint32_t>(meta_text.size());
  frame[1] = static_cast<uint8_t>(length & 0xffU);
  frame[2] = static_cast<uint8_t>((length >> 8U) & 0xffU);
  frame[3] = static_cast<uint8_t>((length >> 16U) & 0xffU);
  frame[4] = static_cast<uint8_t>((length >> 24U) & 0xffU);
  std::copy(meta_text.begin(), meta_text.end(), frame.begin() + 5);
  for (size_t i = 0; i < map.data.size(); ++i) {
    frame[5U + meta_text.size() + i] = static_cast<uint8_t>(map.data[i]);
  }
  return frame;
}

bool hasParentPathComponent(const std::filesystem::path & path)
{
  for (const auto & component : path) {
    if (component == "..") return true;
  }
  return false;
}

bool pathWithin(const std::filesystem::path & root, const std::filesystem::path & path)
{
  const auto relative = path.lexically_relative(root);
  if (relative.empty() || relative == "." || relative == "..") return false;
  return relative.begin()->string() != "..";
}

std::filesystem::path canonicalPath(const std::filesystem::path & path, const char * description)
{
  std::error_code error;
  const auto result = std::filesystem::canonical(path, error);
  if (error) throw std::runtime_error(std::string(description) + "不在允许的地图目录内");
  return result;
}

std::filesystem::path checkedMapResource(
  const std::filesystem::path & yaml_path, const std::string & resource_name,
  const std::filesystem::path & allowed_root, const char * description)
{
  const std::filesystem::path relative(resource_name);
  if (resource_name.empty() || relative.is_absolute() || hasParentPathComponent(relative)) {
    throw std::runtime_error(std::string(description) + "路径必须是地图目录内的相对路径");
  }
  const auto root = canonicalPath(allowed_root, "地图根目录");
  const auto yaml = canonicalPath(yaml_path, "地图 YAML");
  const auto map_directory = yaml.parent_path();
  if (map_directory.parent_path() != root || !pathWithin(root, map_directory)) {
    throw std::runtime_error("地图 YAML 不在允许的 maps 目录下");
  }
  const auto resource = canonicalPath(map_directory / relative, description);
  if (!pathWithin(root, resource)) {
    throw std::runtime_error(std::string(description) + "越过地图根目录");
  }
  return resource;
}

std::filesystem::path checkedMapYaml(
  const std::filesystem::path & yaml_path, const std::filesystem::path & allowed_root)
{
  const auto root = canonicalPath(allowed_root, "地图根目录");
  const auto yaml = canonicalPath(yaml_path, "地图 YAML");
  const auto map_directory = yaml.parent_path();
  if (map_directory.parent_path() != root || !pathWithin(root, map_directory) ||
    yaml.extension() != ".yaml")
  {
    throw std::runtime_error("地图 YAML 不在允许的 maps 目录下");
  }
  return yaml;
}

std::vector<uint8_t> editMapFrame(
  const std::filesystem::path & yaml_path, const std::filesystem::path & allowed_root,
  bool occupancy)
{
  const auto checked_yaml_path = checkedMapYaml(yaml_path, allowed_root);
  std::ifstream yaml(checked_yaml_path);
  if (!yaml) throw std::runtime_error("无法读取地图 YAML");
  std::string image_name;
  double resolution = 0.05;
  double origin_x = 0.0;
  double origin_y = 0.0;
  double origin_yaw = 0.0;
  double occupied_thresh = 0.65, free_thresh = 0.196;
  int negate = 0;
  std::string line;
  while (std::getline(yaml, line)) {
    std::istringstream stream(line);
    std::string key;
    stream >> key;
    if (key == "image:") {
      stream >> image_name;
      if (!image_name.empty() && (image_name.front() == '\'' || image_name.front() == '"')) {
        image_name.erase(image_name.begin());
        if (!image_name.empty()) image_name.pop_back();
      }
    } else if (key == "resolution:") {
      stream >> resolution;
    } else if (key == "occupied_thresh:") {
      stream >> occupied_thresh;
    } else if (key == "free_thresh:") {
      stream >> free_thresh;
    } else if (key == "negate:") {
      stream >> negate;
    } else if (key == "origin:") {
      const auto begin = line.find('[');
      const auto end = line.find(']', begin);
      if (begin != std::string::npos && end != std::string::npos) {
        auto coordinates = line.substr(begin + 1U, end - begin - 1U);
        std::replace(coordinates.begin(), coordinates.end(), ',', ' ');
        std::istringstream values_stream(coordinates);
        values_stream >> origin_x >> origin_y >> origin_yaw;
      }
    }
  }
  if (image_name.empty() || resolution <= 0.0) throw std::runtime_error("地图 YAML 元数据无效");
  const auto pgm_path = checkedMapResource(checked_yaml_path, image_name, allowed_root, "地图 PGM");
  std::ifstream pgm(pgm_path, std::ios::binary);
  if (!pgm) throw std::runtime_error("地图 PGM 文件不存在");
  const auto token = [&pgm]() {
      std::string value;
      char c = 0;
      while (pgm.get(c)) {
        if (c == '#') { std::string ignored; std::getline(pgm, ignored); continue; }
        if (!std::isspace(static_cast<unsigned char>(c))) { value.push_back(c); break; }
      }
      while (pgm.get(c) && !std::isspace(static_cast<unsigned char>(c))) value.push_back(c);
      if (c == '\r' && pgm.peek() == '\n') pgm.get(c);
      return value;
    };
  if (token() != "P5") throw std::runtime_error("只支持 P5 二进制 PGM 地图");
  const auto width = static_cast<uint32_t>(std::stoul(token()));
  const auto height = static_cast<uint32_t>(std::stoul(token()));
  const auto max_value = std::stoul(token());
  if (width == 0U || height == 0U || max_value == 0U || max_value > 255U ||
    static_cast<uint64_t>(width) * height > 4000000U) {
    throw std::runtime_error("地图尺寸或 PGM 格式不受支持");
  }
  std::vector<uint8_t> pixels(static_cast<size_t>(width) * height);
  pgm.read(reinterpret_cast<char *>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
  if (pgm.gcount() != static_cast<std::streamsize>(pixels.size())) {
    throw std::runtime_error("PGM 像素数据不完整");
  }
  if (occupancy) {
    // PGM 行从顶部开始；OccupancyGrid 行从地图原点开始，必须翻转行序。
    std::vector<uint8_t> cells(pixels.size());
    for (uint32_t y = 0; y < height; ++y) {
      for (uint32_t x = 0; x < width; ++x) {
        const double gray = static_cast<double>(pixels[static_cast<size_t>(y) * width + x]) / max_value;
        const double probability = negate ? gray : 1.0 - gray;
        cells[static_cast<size_t>(height - y - 1U) * width + x] =
          probability > occupied_thresh ? 100U : (probability < free_thresh ? 0U : 255U);
      }
    }
    pixels = std::move(cells);
  } else {
    for (auto & pixel : pixels) {
      const auto gray = static_cast<unsigned int>(pixel) * 255U / max_value;
      pixel = gray < 100U ? 0U : (gray > 220U ? 255U : 128U);
    }
  }
  Json meta = { {"width", width}, {"height", height}, {"resolution", resolution},
    {"origin_x", origin_x}, {"origin_y", origin_y}, {"origin_yaw", origin_yaw},
    {"frame", "map"}, {"name", checked_yaml_path.stem().string()},
    {"map_file", checked_yaml_path.string()} };
  const auto meta_text = meta.dump();
  std::vector<uint8_t> frame(5U + meta_text.size() + pixels.size());
  frame[0] = occupancy ? 1U : 5U;
  const auto length = static_cast<uint32_t>(meta_text.size());
  for (unsigned int i = 0; i < 4U; ++i) frame[1U + i] = static_cast<uint8_t>(length >> (i * 8U));
  std::copy(meta_text.begin(), meta_text.end(), frame.begin() + 5);
  std::copy(pixels.begin(), pixels.end(), frame.begin() + static_cast<std::ptrdiff_t>(5U + meta_text.size()));
  return frame;
}

std::vector<uint8_t> staticMapFrame(
  const std::filesystem::path & yaml_path, const std::filesystem::path & allowed_root)
{
  auto frame = editMapFrame(yaml_path, allowed_root, true);
  frame[0] = 6U;  // 文件底图只用于路网编辑，区别于类型 1 的 ROS /map。
  return frame;
}

bool sameMap(const nav_msgs::msg::OccupancyGrid & lhs, const nav_msgs::msg::OccupancyGrid & rhs)
{
  const auto & a = lhs.info;
  const auto & b = rhs.info;
  return lhs.header.frame_id == rhs.header.frame_id &&
         a.width == b.width && a.height == b.height && a.resolution == b.resolution &&
         a.origin.position.x == b.origin.position.x &&
         a.origin.position.y == b.origin.position.y &&
         a.origin.position.z == b.origin.position.z &&
         a.origin.orientation.x == b.origin.orientation.x &&
         a.origin.orientation.y == b.origin.orientation.y &&
         a.origin.orientation.z == b.origin.orientation.z &&
         a.origin.orientation.w == b.origin.orientation.w && lhs.data == rhs.data;
}

std::vector<uint8_t> occupancyFrame(const nav_msgs::msg::OccupancyGrid & map, uint8_t type)
{
  auto frame = mapFrame(map);
  if (!frame.empty()) frame[0] = type;
  return frame;
}

Json pathJson(const std::optional<nav_msgs::msg::Path> & path)
{
  if (!path) return Json(nullptr);
  Json points = Json::array();
  const size_t stride = std::max<size_t>(1U, path->poses.size() / 600U);
  for (size_t i = 0; i < path->poses.size(); i += stride) {
    const auto & pose = path->poses[i].pose;
    points.push_back(Json::array({pose.position.x, pose.position.y}));
  }
  return Json{{"frame", path->header.frame_id}, {"points", points}};
}

std::vector<uint8_t> scanFrame(
  const sensor_msgs::msg::LaserScan & scan,
  const std::function<std::optional<std::array<double, 6>>(
    const std::string &, const builtin_interfaces::msg::Time &)> & transform_lookup)
{
  std::vector<float> points;
  points.reserve(scan.ranges.size());
  const auto transform = transform_lookup(scan.header.frame_id, scan.header.stamp);
  if (!transform) return {};
  const size_t stride = std::max<size_t>(1U, scan.ranges.size() / 360U);
  for (size_t i = 0; i < scan.ranges.size(); i += stride) {
    const float range = scan.ranges[i];
    if (!std::isfinite(range) || range < scan.range_min || range > scan.range_max) {
      continue;
    }
    const float angle = scan.angle_min + static_cast<float>(i) * scan.angle_increment;
    const double x = range * std::cos(angle);
    const double y = range * std::sin(angle);
    points.push_back(static_cast<float>(
      (*transform)[0] + (*transform)[2] * x + (*transform)[3] * y));
    points.push_back(static_cast<float>(
      (*transform)[1] + (*transform)[4] * x + (*transform)[5] * y));
  }
  std::vector<uint8_t> frame(1U + points.size() * sizeof(float));
  frame[0] = 2;
  if (!points.empty()) {
    std::memcpy(frame.data() + 1, points.data(), points.size() * sizeof(float));
  }
  return frame;
}

}  // namespace picker_studio::web_detail
