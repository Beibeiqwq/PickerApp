#pragma once

#include <memory>
#include <thread>
#include <mutex>
#include <atomic>
#include <vector>
#include <string>
#include <cstdint>
#include <optional>

#include <serial/serial.h>
#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/string.hpp>

class PickerCarSensorNode;

struct Ex10Tag
{
    uint8_t antenna_id = 0;

    uint8_t rssi_raw = 0;
    int rssi_dbm = 0;

    uint32_t timestamp_ms = 0;

    uint16_t phase_end_raw = 0;
    uint16_t phase_start_raw = 0;
    double phase_end_deg = 0.0;
    double phase_start_deg = 0.0;

    uint16_t pc = 0;
    std::vector<uint8_t> epc;
    std::string epc_string;
};

struct Ex10Frame
{
    uint8_t header = 0;
    uint8_t data_len = 0;
    uint8_t command_code = 0;
    uint16_t status = 0;
    std::vector<uint8_t> data;
    uint16_t crc = 0;
};

class RfidNode
{
public:
    explicit RfidNode(PickerCarSensorNode* pickerCarSensorNode);
    ~RfidNode();

    void print();

private:
    bool open_serial();
    void close_serial();

    void publish_rfid_state_thread();
    int read_rfid();

    bool init_module();
    bool ensure_app_mode();
    bool enable_antennas_1_2();
    bool start_async_inventory();
    bool stop_async_inventory();

    bool send_frame(const std::vector<uint8_t>& frame);
    bool transact_frame(const std::vector<uint8_t>& tx,
                        uint8_t expected_cmd,
                        Ex10Frame& rx,
                        int timeout_ms);

    std::vector<uint8_t> build_cmd_get_program_layer() const;
    std::vector<uint8_t> build_cmd_start_app() const;
    std::vector<uint8_t> build_cmd_enable_ant_1_2() const;
    std::vector<uint8_t> build_aa48_start_cmd() const;
    std::vector<uint8_t> build_aa49_stop_cmd() const;

    bool parse_frame(const uint8_t* buffer, size_t len, Ex10Frame& frame) const;
    bool parse_async_tag_report(const std::vector<uint8_t>& data, Ex10Tag& tag) const;

    void publish_tag_by_antenna(const Ex10Tag& tag);

    int decode_rssi_dbm(uint8_t raw_rssi) const;
    double phase_to_degree(uint16_t raw_phase) const;

    uint16_t read_be16(const uint8_t* p) const;
    uint32_t read_be32(const uint8_t* p) const;

    uint16_t calc_frame_crc(const uint8_t* msgbuf, uint8_t msglen) const;
    uint8_t calc_subcrc_sum_low8(const std::vector<uint8_t>& subcmd_code_and_data) const;

    std::string bytes_to_hex(const uint8_t* data, size_t len) const;
    std::string bytes_to_hex(const std::vector<uint8_t>& data) const;
    std::string epc_to_string(const std::vector<uint8_t>& epc) const;

private:
    PickerCarSensorNode* pickerCarSensorNode_;

    std::unique_ptr<serial::Serial> serial_port_;
    std::string serial_port_name_;
    int baud_rate_;

    std::atomic<bool> running_;
    std::thread publish_thread_;

    rclcpp::Publisher<std_msgs::msg::String>::SharedPtr rfid_pub_1_;
    rclcpp::Publisher<std_msgs::msg::String>::SharedPtr rfid_pub_2_;

    mutable std::mutex data_mutex_;
    std::vector<uint8_t> rx_buffer_;

    std::vector<Ex10Tag> latest_tags_;

    uint8_t last_command_code_ = 0;
    uint16_t last_status_ = 0;

    uint64_t total_frames_ = 0;
    uint64_t valid_frames_ = 0;
    uint64_t error_frames_ = 0;
};
