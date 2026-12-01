#ifndef SJ101M_HPP
#define SJ101M_HPP

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/float32.hpp"
#include "std_msgs/msg/string.hpp"
#include "picker_interfaces/msg/sj101_m_weight.hpp"
#include <serial/serial.h>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class PickerCarSensorNode;

struct SJ101mWeightFrame
{
    std::string raw;
    float weight;
    bool stable;
    bool overload;
    bool valid;
};

class SJ101m
{
public:
    SJ101m(PickerCarSensorNode *pickerCarSensorNode);
    ~SJ101m();

    int test();
    int set_weight_auto(bool value);
    int set_weight_opennc(bool value);
    int get_weight();
    int read_weight();
    int parse_weight(uint8_t read_buffer[]);
    bool execute_command(const std::string &command, const std::vector<std::string> &args, std::string &response);

private:
    bool open_serial();
    void publish_weigh_thread();
    bool send_at_command(const std::string &at_command, std::string &response, int timeout_ms = 200);
    std::vector<std::string> read_lines_locked(int timeout_ms);
    void handle_line(const std::string &line);
    bool parse_weight_line(const std::string &line, SJ101mWeightFrame &frame);
    void publish_weight(const SJ101mWeightFrame &frame);
    void publish_log(const std::string &text);
    std::string build_at_command(const std::string &command, const std::vector<std::string> &args, bool &ok);

    PickerCarSensorNode *pickerCarSensorNode_;
    std::unique_ptr<serial::Serial> serial_port_;
    std::string serial_port_name_;
    int baud_rate_;

    rclcpp::Publisher<std_msgs::msg::Float32>::SharedPtr picker_car_weigh_publisher_;
    rclcpp::Publisher<picker_interfaces::msg::SJ101MWeight>::SharedPtr sj101m_weight_publisher_;
    rclcpp::Publisher<std_msgs::msg::String>::SharedPtr sj101m_log_publisher_;

    std::thread worker_thread_;
    std::atomic_bool running_;
    std::atomic_bool auto_upload_mode_;
    std::mutex serial_mutex_;
    std::string rx_buffer_;
    std::chrono::steady_clock::time_point last_send_time_;

public:
    float weight;
    bool is_stable;
    bool is_overload;
};

#endif // SJ101M_HPP
