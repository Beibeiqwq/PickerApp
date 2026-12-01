#include "rfid_node.hpp"
#include "../../picker_car_sensor_node.hpp"
#include <chrono>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <thread>
#include "../../../../common/config/pconfig.hpp"

using namespace std::chrono_literals;

namespace
{
constexpr bool kEnableRfidRawLog = false;
constexpr size_t kMaxDebugHexBytes = 256;

// BIT1=RSSI(0x0002) | BIT2=ANT(0x0004) | BIT4=TIMESTAMP(0x0010) | BIT5=PHASE(0x0020)
constexpr uint16_t kMetadataFlags = 0x0036;

constexpr uint8_t kOption = 0x00;
constexpr uint16_t kSearchFlags = 0x0000;
}

RfidNode::RfidNode(PickerCarSensorNode* pickerCarSensorNode) :
    pickerCarSensorNode_(pickerCarSensorNode),
    serial_port_(nullptr),
    serial_port_name_(PConfig::get_pconfig()->car_rfid_serial_name),
    baud_rate_(PConfig::get_pconfig()->car_rfid_serial_baud_rate),
    running_(false)
{
    latest_tags_.clear();
    rx_buffer_.clear();

    rfid_pub_1_ = pickerCarSensorNode_->create_publisher<std_msgs::msg::String>("/picker_car/rfid_1", 10);
    rfid_pub_2_ = pickerCarSensorNode_->create_publisher<std_msgs::msg::String>("/picker_car/rfid_2", 10);

    // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 开始初始化 EX10 RFID 模块...");

    if (!open_serial()) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 串口打开失败");
        return;
    }

    if (!init_module()) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 模块初始化失败");
        close_serial();
        return;
    }

    running_ = true;
    publish_thread_ = std::thread(&RfidNode::publish_rfid_state_thread, this);
    // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] EX10 RFID 模块初始化完成...");
}

RfidNode::~RfidNode()
{
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] RFID 模块退出...");

    running_ = false;
    if (publish_thread_.joinable()) {
        publish_thread_.join();
    }

    stop_async_inventory();
    close_serial();
}

bool RfidNode::open_serial()
{
    try {
        serial_port_ = std::make_unique<serial::Serial>();

        serial_port_->setPort(serial_port_name_);
        serial_port_->setBaudrate(static_cast<uint32_t>(baud_rate_));

        serial::Timeout timeout = serial::Timeout::simpleTimeout(1000);
        serial_port_->setTimeout(timeout);

        serial_port_->setBytesize(serial::eightbits);
        serial_port_->setParity(serial::parity_none);
        serial_port_->setStopbits(serial::stopbits_one);
        serial_port_->setFlowcontrol(serial::flowcontrol_none);

        serial_port_->open();

        if (!serial_port_->isOpen()) {
            return false;
        }

        serial_port_->flushInput();
        serial_port_->flushOutput();

        // RCLCPP_INFO(pickerCarSensorNode_->get_logger(),
        //             "[Sensor][RFID] 成功打开串口: %s, 波特率: %d, 格式: 8N1, flowcontrol: none",
        //             serial_port_name_.c_str(), baud_rate_);
        return true;
    } catch (const std::exception& e) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 串口异常: %s", e.what());
        return false;
    }
}

void RfidNode::close_serial()
{
    if (serial_port_) {
        try {
            serial_port_->close();
        } catch (const std::exception& e) {
            RCLCPP_WARN(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 关闭串口异常: %s", e.what());
        }
    }
}

bool RfidNode::init_module()
{
    if (!ensure_app_mode()) {
        return false;
    }

    if (!enable_antennas_1_2()) {
        return false;
    }

    if (!start_async_inventory()) {
        return false;
    }

    return true;
}

bool RfidNode::ensure_app_mode()
{
    Ex10Frame rx;
    if (!transact_frame(build_cmd_get_program_layer(), 0x0C, rx, 1000)) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 0x0C 获取当前层失败");
        return false;
    }

    if (rx.status != 0x0000 || rx.data.size() != 1) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 0x0C 返回异常");
        return false;
    }

    const uint8_t program = rx.data[0];
    if (program == 0x12) {
        // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 当前已在 APP 层");
        return true;
    }

    if (program != 0x11) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(),
                     "[Sensor][RFID] 未知运行层 program=0x%02X",
                     program);
        return false;
    }

    // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 当前在 BOOT 层，发送 0x04 进入 APP");

    if (!transact_frame(build_cmd_start_app(), 0x04, rx, 2000)) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 0x04 启动 APP 失败");
        return false;
    }

    if (!transact_frame(build_cmd_get_program_layer(), 0x0C, rx, 1000)) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 进入 APP 后再次 0x0C 失败");
        return false;
    }

    if (rx.status != 0x0000 || rx.data.size() != 1 || rx.data[0] != 0x12) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 模块未成功进入 APP");
        return false;
    }

    // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 已成功进入 APP 层");
    return true;
}

bool RfidNode::enable_antennas_1_2()
{
    Ex10Frame rx;
    if (!transact_frame(build_cmd_enable_ant_1_2(), 0x91, rx, 1000)) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 0x91 使能 1/2 号天线失败");
        return false;
    }

    if (rx.status != 0x0000) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(),
                     "[Sensor][RFID] 0x91 返回错误 status=0x%04X",
                     rx.status);
        return false;
    }

    // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 已使能 1/2 号天线");
    return true;
}

bool RfidNode::start_async_inventory()
{
    Ex10Frame rx;
    if (!transact_frame(build_aa48_start_cmd(), 0xAA, rx, 1500)) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] AA48 启动异步盘存失败");
        return false;
    }

    if (rx.status != 0x0000) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(),
                     "[Sensor][RFID] AA48 返回错误 status=0x%04X",
                     rx.status);
        return false;
    }

    if (rx.data.size() < 12) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] AA48 ACK 长度异常");
        return false;
    }

    // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] AA48 异步盘存已启动");
    return true;
}

bool RfidNode::stop_async_inventory()
{
    if (!serial_port_ || !serial_port_->isOpen()) {
        return false;
    }

    Ex10Frame rx;
    if (!transact_frame(build_aa49_stop_cmd(), 0xAA, rx, 1500)) {
        return false;
    }

    return rx.status == 0x0000;
}

bool RfidNode::send_frame(const std::vector<uint8_t>& frame)
{
    if (!serial_port_ || !serial_port_->isOpen()) {
        return false;
    }

    try {
        const size_t written = serial_port_->write(frame);
        return written == frame.size();
    } catch (const std::exception& e) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 发送异常: %s", e.what());
        return false;
    }
}

bool RfidNode::transact_frame(const std::vector<uint8_t>& tx,
                              uint8_t expected_cmd,
                              Ex10Frame& rx,
                              int timeout_ms)
{
    if (!serial_port_ || !serial_port_->isOpen()) {
        return false;
    }

    rx_buffer_.clear();
    serial_port_->flushInput();

    if (kEnableRfidRawLog) {
        RCLCPP_INFO(pickerCarSensorNode_->get_logger(),
                    "[Sensor][RFID][TX] %s",
                    bytes_to_hex(tx).c_str());
    }

    if (!send_frame(tx)) {
        return false;
    }

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);

    while (std::chrono::steady_clock::now() < deadline) {
        const size_t available = serial_port_->available();
        if (available > 0) {
            std::vector<uint8_t> temp;
            temp.reserve(available);

            const size_t bytes_read = serial_port_->read(temp, available);
            if (bytes_read > 0 && temp.size() >= bytes_read) {
                rx_buffer_.insert(rx_buffer_.end(),
                                  temp.begin(),
                                  temp.begin() + static_cast<long>(bytes_read));
            }
        }

        while (true) {
            auto it = std::find(rx_buffer_.begin(), rx_buffer_.end(), 0xFF);
            if (it == rx_buffer_.end()) {
                rx_buffer_.clear();
                break;
            }

            if (it != rx_buffer_.begin()) {
                rx_buffer_.erase(rx_buffer_.begin(), it);
            }

            if (rx_buffer_.size() < 7) {
                break;
            }

            const uint8_t data_len = rx_buffer_[1];
            const size_t frame_len = static_cast<size_t>(data_len) + 7;

            if (rx_buffer_.size() < frame_len) {
                break;
            }

            if (kEnableRfidRawLog) {
                RCLCPP_INFO(pickerCarSensorNode_->get_logger(),
                            "[Sensor][RFID][RX] %s",
                            bytes_to_hex(rx_buffer_.data(), frame_len).c_str());
            }

            Ex10Frame frame;
            if (!parse_frame(rx_buffer_.data(), frame_len, frame)) {
                rx_buffer_.erase(rx_buffer_.begin());
                continue;
            }

            rx_buffer_.erase(rx_buffer_.begin(),
                             rx_buffer_.begin() + static_cast<long>(frame_len));

            if (frame.command_code != expected_cmd) {
                continue;
            }

            rx = std::move(frame);
            return true;
        }

        std::this_thread::sleep_for(10ms);
    }

    return false;
}

std::vector<uint8_t> RfidNode::build_cmd_get_program_layer() const
{
    std::vector<uint8_t> frame = {0xFF, 0x00, 0x0C};
    const uint16_t crc = calc_frame_crc(frame.data(), static_cast<uint8_t>(frame.size()));
    frame.push_back(static_cast<uint8_t>((crc >> 8) & 0xFF));
    frame.push_back(static_cast<uint8_t>(crc & 0xFF));
    return frame;
}

std::vector<uint8_t> RfidNode::build_cmd_start_app() const
{
    std::vector<uint8_t> frame = {0xFF, 0x00, 0x04};
    const uint16_t crc = calc_frame_crc(frame.data(), static_cast<uint8_t>(frame.size()));
    frame.push_back(static_cast<uint8_t>((crc >> 8) & 0xFF));
    frame.push_back(static_cast<uint8_t>(crc & 0xFF));
    return frame;
}

std::vector<uint8_t> RfidNode::build_cmd_enable_ant_1_2() const
{
    std::vector<uint8_t> frame = {
        0xFF,
        0x05,
        0x91,
        0x02,
        0x01, 0x01,
        0x02, 0x02
    };

    const uint16_t crc = calc_frame_crc(frame.data(), static_cast<uint8_t>(frame.size()));
    frame.push_back(static_cast<uint8_t>((crc >> 8) & 0xFF));
    frame.push_back(static_cast<uint8_t>(crc & 0xFF));
    return frame;
}

std::vector<uint8_t> RfidNode::build_aa48_start_cmd() const
{
    std::vector<uint8_t> data;

    const uint8_t marker[] = {0x4D,0x6F,0x64,0x75,0x6C,0x65,0x74,0x65,0x63,0x68};
    data.insert(data.end(), std::begin(marker), std::end(marker));

    data.push_back(0xAA);
    data.push_back(0x48);

    data.push_back(static_cast<uint8_t>((kMetadataFlags >> 8) & 0xFF));
    data.push_back(static_cast<uint8_t>(kMetadataFlags & 0xFF));
    data.push_back(kOption);
    data.push_back(static_cast<uint8_t>((kSearchFlags >> 8) & 0xFF));
    data.push_back(static_cast<uint8_t>(kSearchFlags & 0xFF));

    std::vector<uint8_t> subcmd_code_and_data = {
        0xAA, 0x48,
        static_cast<uint8_t>((kMetadataFlags >> 8) & 0xFF),
        static_cast<uint8_t>(kMetadataFlags & 0xFF),
        kOption,
        static_cast<uint8_t>((kSearchFlags >> 8) & 0xFF),
        static_cast<uint8_t>(kSearchFlags & 0xFF)
    };
    data.push_back(calc_subcrc_sum_low8(subcmd_code_and_data));

    data.push_back(0xBB);

    std::vector<uint8_t> frame;
    frame.push_back(0xFF);
    frame.push_back(static_cast<uint8_t>(data.size()));
    frame.push_back(0xAA);
    frame.insert(frame.end(), data.begin(), data.end());

    const uint16_t crc = calc_frame_crc(frame.data(), static_cast<uint8_t>(frame.size()));
    frame.push_back(static_cast<uint8_t>((crc >> 8) & 0xFF));
    frame.push_back(static_cast<uint8_t>(crc & 0xFF));

    return frame;
}

std::vector<uint8_t> RfidNode::build_aa49_stop_cmd() const
{
    std::vector<uint8_t> data;

    const uint8_t marker[] = {0x4D,0x6F,0x64,0x75,0x6C,0x65,0x74,0x65,0x63,0x68};
    data.insert(data.end(), std::begin(marker), std::end(marker));

    data.push_back(0xAA);
    data.push_back(0x49);

    std::vector<uint8_t> subcmd_code_and_data = {0xAA, 0x49};
    data.push_back(calc_subcrc_sum_low8(subcmd_code_and_data));

    data.push_back(0xBB);

    std::vector<uint8_t> frame;
    frame.push_back(0xFF);
    frame.push_back(static_cast<uint8_t>(data.size()));
    frame.push_back(0xAA);
    frame.insert(frame.end(), data.begin(), data.end());

    const uint16_t crc = calc_frame_crc(frame.data(), static_cast<uint8_t>(frame.size()));
    frame.push_back(static_cast<uint8_t>((crc >> 8) & 0xFF));
    frame.push_back(static_cast<uint8_t>(crc & 0xFF));

    return frame;
}

void RfidNode::publish_rfid_state_thread()
{
    while (rclcpp::ok() && running_) {
        read_rfid();
        std::this_thread::sleep_for(20ms);
    }
}

int RfidNode::read_rfid()
{
    if (!serial_port_ || !serial_port_->isOpen()) {
        return 0;
    }

    try {
        const size_t available = serial_port_->available();
        if (available == 0) {
            return 0;
        }

        std::vector<uint8_t> temp;
        temp.reserve(available);

        const size_t bytes_read = serial_port_->read(temp, available);
        if (bytes_read == 0 || temp.size() < bytes_read) {
            return 0;
        }

        rx_buffer_.insert(rx_buffer_.end(),
                          temp.begin(),
                          temp.begin() + static_cast<long>(bytes_read));

        while (true) {
            auto it = std::find(rx_buffer_.begin(), rx_buffer_.end(), 0xFF);
            if (it == rx_buffer_.end()) {
                rx_buffer_.clear();
                return 0;
            }

            if (it != rx_buffer_.begin()) {
                rx_buffer_.erase(rx_buffer_.begin(), it);
            }

            if (rx_buffer_.size() < 7) {
                return 0;
            }

            const uint8_t data_len = rx_buffer_[1];
            const size_t frame_len = static_cast<size_t>(data_len) + 7;

            if (rx_buffer_.size() < frame_len) {
                return 0;
            }

            if (kEnableRfidRawLog) {
                RCLCPP_INFO(pickerCarSensorNode_->get_logger(),
                            "\n[Sensor][RFID][RAW]\n%s",
                            bytes_to_hex(rx_buffer_.data(),
                                         std::min(frame_len, kMaxDebugHexBytes)).c_str());
            }

            total_frames_++;

            Ex10Frame frame;
            if (!parse_frame(rx_buffer_.data(), frame_len, frame)) {
                error_frames_++;
                rx_buffer_.erase(rx_buffer_.begin());
                continue;
            }

            rx_buffer_.erase(rx_buffer_.begin(),
                             rx_buffer_.begin() + static_cast<long>(frame_len));

            {
                std::lock_guard<std::mutex> lock(data_mutex_);
                last_command_code_ = frame.command_code;
                last_status_ = frame.status;
            }

            if (frame.status != 0x0000) {
                error_frames_++;
                continue;
            }

            if (frame.command_code != 0xAA) {
                error_frames_++;
                continue;
            }

            if (frame.data.size() == 12) {
                valid_frames_++;
                continue;
            }

            if (frame.data.size() == 6 &&
                frame.data[0] == 0x58 && frame.data[1] == 0x54 &&
                frame.data[2] == 0x53 && frame.data[3] == 0x4A) {
                valid_frames_++;
                continue;
            }

            Ex10Tag tag;
            if (!parse_async_tag_report(frame.data, tag)) {
                error_frames_++;
                continue;
            }

            {
                std::lock_guard<std::mutex> lock(data_mutex_);
                latest_tags_.clear();
                latest_tags_.push_back(tag);
            }

            publish_tag_by_antenna(tag);

            valid_frames_++;

            std::ostringstream oss;
            oss << "\n[Sensor][RFID]";
            oss << "\nant=" << static_cast<unsigned int>(tag.antenna_id);
            oss << "\nepc=" << tag.epc_string;
           // oss << "\nrssi=" << tag.rssi_dbm << " dBm";
           // oss << "\ntimestamp_ms=" << tag.timestamp_ms;
           // oss << "\nphase_start_raw=0x" << std::hex << std::uppercase << tag.phase_start_raw << std::dec;
            //oss << "\nphase_start_deg=" << tag.phase_start_deg;
            //oss << "\nphase_end_raw=0x" << std::hex << std::uppercase << tag.phase_end_raw << std::dec;
           // oss << "\nphase_end_deg=" << tag.phase_end_deg;

            //RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "%s", oss.str().c_str());
            return 1;
        }
    } catch (const std::exception& e) {
        error_frames_++;
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][RFID] 读取异常: %s", e.what());
    }

    return 0;
}

bool RfidNode::parse_frame(const uint8_t* buffer, size_t len, Ex10Frame& frame) const
{
    if (buffer == nullptr || len < 7) {
        return false;
    }

    if (buffer[0] != 0xFF) {
        return false;
    }

    frame.header = buffer[0];
    frame.data_len = buffer[1];
    frame.command_code = buffer[2];
    frame.status = read_be16(buffer + 3);

    if (len != static_cast<size_t>(frame.data_len) + 7) {
        return false;
    }

    const size_t data_pos = 5;
    const size_t crc_pos = len - 2;

    frame.data.assign(buffer + data_pos, buffer + crc_pos);
    frame.crc = read_be16(buffer + crc_pos);

    const uint16_t calc_crc = calc_frame_crc(buffer, static_cast<uint8_t>(len - 2));
    if (frame.crc != calc_crc) {
        return false;
    }

    return true;
}

bool RfidNode::parse_async_tag_report(const std::vector<uint8_t>& data, Ex10Tag& tag) const
{
    if (data.size() < 2 + 1 + 2 + 2) {
        return false;
    }

    size_t pos = 0;
    const uint16_t metadata_flags = read_be16(data.data() + pos);
    pos += 2;

    if (metadata_flags & 0x0001) {
        if (pos + 1 > data.size()) return false;
        pos += 1;
    }

    if (metadata_flags & 0x0002) {
        if (pos + 1 > data.size()) return false;
        tag.rssi_raw = data[pos++];
        tag.rssi_dbm = decode_rssi_dbm(tag.rssi_raw);
    }

    if (metadata_flags & 0x0004) {
        if (pos + 1 > data.size()) return false;
        tag.antenna_id = data[pos++];
    }

    if (metadata_flags & 0x0008) {
        if (pos + 3 > data.size()) return false;
        pos += 3;
    }

    if (metadata_flags & 0x0010) {
        if (pos + 4 > data.size()) return false;
        tag.timestamp_ms = read_be32(data.data() + pos);
        pos += 4;
    }

    if (metadata_flags & 0x0020) {
        if (pos + 2 > data.size()) return false;
        tag.phase_end_raw = read_be16(data.data() + pos);
        tag.phase_end_deg = phase_to_degree(tag.phase_end_raw);
        pos += 2;
    }

    if (metadata_flags & 0x0040) {
        if (pos + 1 > data.size()) return false;
        pos += 1;
    }

    if (metadata_flags & 0x0080) {
        if (pos + 2 > data.size()) return false;
        const uint16_t tag_data_len_bits = read_be16(data.data() + pos);
        pos += 2;

        const size_t tag_data_len_bytes = (tag_data_len_bits + 7) / 8;
        if (pos + tag_data_len_bytes > data.size()) return false;
        pos += tag_data_len_bytes;
    }

    if (pos + 1 > data.size()) return false;
    const uint8_t epc_len_bytes = data[pos++];
    if (epc_len_bytes < 4) {
        return false;
    }

    if (pos + 2 > data.size()) return false;
    tag.pc = read_be16(data.data() + pos);
    pos += 2;

    const size_t epc_bytes = static_cast<size_t>(epc_len_bytes) - 2 - 2;
    if (pos + epc_bytes + 2 > data.size()) {
        return false;
    }

    tag.epc.assign(data.begin() + static_cast<long>(pos),
                   data.begin() + static_cast<long>(pos + epc_bytes));
    tag.epc_string = epc_to_string(tag.epc);
    pos += epc_bytes;

    const uint16_t tail = read_be16(data.data() + pos);
    pos += 2;

    if (metadata_flags & 0x0020) {
        tag.phase_start_raw = tail;
        tag.phase_start_deg = phase_to_degree(tag.phase_start_raw);
    }

    return pos == data.size();
}

void RfidNode::publish_tag_by_antenna(const Ex10Tag& tag)
{
    std_msgs::msg::String msg;
    std::ostringstream oss;
    oss << "epc=" << tag.epc_string
        << ",rssi=" << tag.rssi_dbm
        << ",timestamp_ms=" << tag.timestamp_ms
        << ",phase_start=" << tag.phase_start_deg
        << ",phase_end=" << tag.phase_end_deg;
    msg.data = oss.str();

    if (tag.antenna_id == 1) {
        if (rfid_pub_1_) {
            rfid_pub_1_->publish(msg);
        }
    } else if (tag.antenna_id == 2) {
        if (rfid_pub_2_) {
            rfid_pub_2_->publish(msg);
        }
    }
}

int RfidNode::decode_rssi_dbm(uint8_t raw_rssi) const
{
    return static_cast<int8_t>(raw_rssi);
}

double RfidNode::phase_to_degree(uint16_t raw_phase) const
{
    return static_cast<double>(raw_phase & 0x0FFF) * 360.0 / 4096.0;
}

uint16_t RfidNode::read_be16(const uint8_t* p) const
{
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t RfidNode::read_be32(const uint8_t* p) const
{
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

uint16_t RfidNode::calc_frame_crc(const uint8_t* msgbuf, uint8_t msglen) const
{
    uint16_t calcCrc = 0xFFFF;
    uint8_t xorFlag = 0;

    for (uint8_t i = 1; i < msglen; ++i) {
        for (int dcdBit = 7; dcdBit >= 0; --dcdBit) {
            xorFlag = static_cast<uint8_t>(calcCrc >> 15);
            calcCrc = static_cast<uint16_t>((calcCrc << 1) | ((msgbuf[i] >> dcdBit) & 0x01));
            if (xorFlag) {
                calcCrc ^= 0x1021;
            }
        }
    }

    return calcCrc;
}

uint8_t RfidNode::calc_subcrc_sum_low8(const std::vector<uint8_t>& subcmd_code_and_data) const
{
    uint32_t sum = 0;
    for (uint8_t b : subcmd_code_and_data) {
        sum += b;
    }
    return static_cast<uint8_t>(sum & 0xFF);
}

std::string RfidNode::bytes_to_hex(const uint8_t* data, size_t len) const
{
    if (data == nullptr || len == 0) {
        return "";
    }

    std::ostringstream oss;
    for (size_t i = 0; i < len; ++i) {
        if (i != 0) {
            oss << " ";
        }
        oss << std::hex << std::setw(2) << std::setfill('0')
            << std::nouppercase
            << static_cast<unsigned int>(data[i]);
    }
    return oss.str();
}

std::string RfidNode::bytes_to_hex(const std::vector<uint8_t>& data) const
{
    return bytes_to_hex(data.data(), data.size());
}

std::string RfidNode::epc_to_string(const std::vector<uint8_t>& epc) const
{
    std::ostringstream oss;
    for (uint8_t b : epc) {
        oss << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
            << static_cast<unsigned int>(b);
    }
    return oss.str();
}

void RfidNode::print()
{
    std::lock_guard<std::mutex> lock(data_mutex_);

    std::ostringstream oss;
    oss << "\n------------ RFID信息 --------------";
    oss << "\n最后命令码: 0x"
        << std::hex << std::setw(2) << std::setfill('0')
        << static_cast<unsigned int>(last_command_code_) << std::dec;
    oss << "\n最后状态码: 0x"
        << std::hex << std::setw(4) << std::setfill('0')
        << last_status_ << std::dec;
    oss << "\n累计总帧数: " << static_cast<unsigned long>(total_frames_);
    oss << "\n有效帧数: " << static_cast<unsigned long>(valid_frames_);
    oss << "\n错误帧数: " << static_cast<unsigned long>(error_frames_);

    if (!latest_tags_.empty()) {
        oss << "\n最新标签数量: " << latest_tags_.size();
        for (size_t i = 0; i < latest_tags_.size(); ++i) {
            oss << "\n";
            oss << "\nTag[" << i << "]";
            oss << "\nant=" << static_cast<unsigned int>(latest_tags_[i].antenna_id);
            oss << "\nepc=" << latest_tags_[i].epc_string;
            oss << "\nrssi=" << latest_tags_[i].rssi_dbm << " dBm";
            oss << "\ntimestamp_ms=" << latest_tags_[i].timestamp_ms;
            oss << "\nphase_start_deg=" << latest_tags_[i].phase_start_deg;
            oss << "\nphase_end_deg=" << latest_tags_[i].phase_end_deg;
        }
    } else {
        oss << "\n当前无标签数据";
    }

    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "%s", oss.str().c_str());
}
