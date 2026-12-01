#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <deque>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>
#include <rcl_interfaces/msg/log.hpp>

namespace picker_studio::web_detail
{

using Json = nlohmann::json;

struct RosLogBatch
{
  Json message = Json::object();
  uint64_t next_sequence{0};
  bool should_send{false};
};

class RosLogBuffer
{
public:
  static constexpr size_t kMaxEntries = 2000U;
  static constexpr size_t kBatchEntries = 50U;
  static constexpr size_t kBatchBytes = 64U * 1024U;

  void append(const rcl_interfaces::msg::Log & log)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    Json entry = {
      {"sequence", ++next_sequence_},
      {"stamp", timestamp(log.stamp.sec, log.stamp.nanosec)},
      {"level", levelName(log.level)},
      {"level_value", log.level},
      {"logger", bounded(log.name, 512U)},
      {"message", bounded(log.msg, 8192U)},
      {"file", bounded(log.file, 512U)},
      {"function", bounded(log.function, 512U)},
      {"line", log.line}
    };
    entries_.push_back(std::move(entry));
    while (entries_.size() > kMaxEntries) entries_.pop_front();
  }

  RosLogBatch since(uint64_t after_sequence) const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    RosLogBatch result;
    const uint64_t latest = next_sequence_;
    result.next_sequence = after_sequence;
    if (entries_.empty() || after_sequence >= latest) return result;

    const uint64_t oldest = entries_.front().value("sequence", latest);
    // Sequence zero is the initial synchronization cursor, so it starts at the
    // oldest retained entry without reporting those retained entries as lost.
    const bool reset = after_sequence != 0U && after_sequence + 1U < oldest;
    if (reset) {
      result.message = {
        {"t", "ros_logs"},
        {"reset", true},
        {"latest_sequence", latest},
        {"dropped_count", oldest - after_sequence - 1U},
        {"entries", Json::array()}
      };
      result.next_sequence = oldest - 1U;
      result.should_send = true;
      return result;
    }

    const uint64_t first_sequence = after_sequence + 1U;
    Json entries = Json::array();
    uint64_t last_sequence = after_sequence;
    for (const auto & entry : entries_) {
      const auto sequence = entry.value("sequence", uint64_t{0});
      if (sequence < first_sequence) continue;
      if (entries.size() >= kBatchEntries) break;

      entries.push_back(entry);
      Json candidate = {
        {"t", "ros_logs"},
        {"reset", reset},
        {"latest_sequence", latest},
        {"dropped_count", reset ? oldest - after_sequence - 1U : 0U},
        {"entries", entries}
      };
      if (candidate.dump().size() > kBatchBytes) {
        entries.erase(entries.size() - 1U);
        if (entries.empty()) return result;
        break;
      }
      last_sequence = sequence;
    }
    if (entries.empty()) return result;

    result.message = {
      {"t", "ros_logs"},
      {"reset", reset},
      {"latest_sequence", latest},
      {"dropped_count", reset ? oldest - after_sequence - 1U : 0U},
      {"entries", std::move(entries)}
    };
    result.next_sequence = last_sequence;
    result.should_send = true;
    return result;
  }

  size_t size() const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return entries_.size();
  }

private:
  static std::string bounded(const std::string & value, size_t max_bytes)
  {
    if (value.size() <= max_bytes) return value;
    size_t end = max_bytes;
    // If the first omitted byte is a UTF-8 continuation byte, back up to the
    // beginning of the code point so the stored string remains valid UTF-8.
    while (end > 0U && end < value.size() &&
      (static_cast<unsigned char>(value[end]) & 0xc0U) == 0x80U) --end;
    return value.substr(0U, end);
  }

  static std::string timestamp(int32_t sec, uint32_t nanosec)
  {
    std::time_t raw = static_cast<std::time_t>(sec);
    std::tm utc{};
    if (gmtime_r(&raw, &utc) == nullptr) return "";
    std::ostringstream output;
    output << std::put_time(&utc, "%Y-%m-%dT%H:%M:%S") << '.'
           << std::setfill('0') << std::setw(9) << nanosec << 'Z';
    return output.str();
  }

  static const char * levelName(uint8_t level)
  {
    switch (level) {
      case rcl_interfaces::msg::Log::DEBUG: return "DEBUG";
      case rcl_interfaces::msg::Log::INFO: return "INFO";
      case rcl_interfaces::msg::Log::WARN: return "WARN";
      case rcl_interfaces::msg::Log::ERROR: return "ERROR";
      case rcl_interfaces::msg::Log::FATAL: return "FATAL";
      default: return "UNKNOWN";
    }
  }

  mutable std::mutex mutex_;
  std::deque<Json> entries_;
  uint64_t next_sequence_{0};
};

}  // namespace picker_studio::web_detail
