#include "sj101m.hpp"
#include "../../picker_car_sensor_node.hpp"
#include <serial/serial.h>
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstring>
#include <sstream>
#include "../../../../common/config/pconfig.hpp"

// #define SJ101M_SERIAL_PORT "/dev/ttyUSB1"
// #define SJ101M_SERIAL_BAUDRATE 9600

SJ101m::SJ101m(PickerCarSensorNode *pickerCarSensorNode) : 
    pickerCarSensorNode_(pickerCarSensorNode),
    serial_port_(nullptr),
    serial_port_name_(PConfig::get_pconfig()->car_weigh_serial_name),
    baud_rate_(PConfig::get_pconfig()->car_weigh_serial_baud_rate),
    running_(false),
    auto_upload_mode_(false),
    weight(0.0f),
    is_stable(false),
    is_overload(false)
{
    // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][Weigh] 开始初始化称重模块...");
    
    if (open_serial())
    {
        picker_car_weigh_publisher_ = pickerCarSensorNode->create_publisher<std_msgs::msg::Float32>("/picker_car/weigh", 10);
        sj101m_weight_publisher_ = pickerCarSensorNode->create_publisher<picker_interfaces::msg::SJ101MWeight>("/picker_car/sj101m_weight", 10);
        sj101m_log_publisher_ = pickerCarSensorNode->create_publisher<std_msgs::msg::String>("/picker_car/sj101m_log", 50);
        running_ = true;

        // 设置开机不清零
        set_weight_opennc(false);
        worker_thread_ = std::thread(std::bind(&SJ101m::publish_weigh_thread, this));
        
        // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][Weigh] 称重模块初始化完成...");
    }
    else
    {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][Weigh] 小车称重模块初始化失败...");
    }
}

SJ101m::~SJ101m()
{
    running_ = false;
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }

    std::lock_guard<std::mutex> lock(serial_mutex_);
    if (serial_port_) {
        serial_port_->close();
    }
}

bool SJ101m::open_serial()
{
    try {
        serial_port_ = std::make_unique<serial::Serial>(
            serial_port_name_,
            baud_rate_,
            serial::Timeout::simpleTimeout(100),
            serial::eightbits,
            serial::parity_none,
            serial::stopbits_one,
            serial::flowcontrol_none
        );
        
        if (serial_port_->isOpen()) {
            //RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "成功打开称重模块串口: %s", SJ101M_SERIAL_PORT);
            last_send_time_ = std::chrono::steady_clock::now() - std::chrono::milliseconds(20);
            return true;
        } else {
            RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "称重模块串口打开失败");
            return false;
        }
    } catch (const std::exception& e) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "称重模块串口异常: %s", e.what());
        return false;
    }
}

void SJ101m::publish_weigh_thread()
{
    rclcpp::Rate rate(10); // 100ms 查询一次

    while (rclcpp::ok() && running_)
    {
        if (!serial_port_ || !serial_port_->isOpen())
        {
            rate.sleep();
            continue;
        }

        if (auto_upload_mode_)
        {
            std::lock_guard<std::mutex> lock(serial_mutex_);
            for (const auto &line : read_lines_locked(20)) {
                handle_line(line);
            }
        }
        else
        {
            std::string response;
            send_at_command("AT+WEI", response, 120);
        }
        rate.sleep();
    }
}

int SJ101m::test()
{
    std::string response;
    return send_at_command("AT", response, 200) ? 1 : 0;
}

int SJ101m::set_weight_auto(bool value)
{
    std::string response;
    bool ok = send_at_command(std::string("AT+AUTO=") + (value ? "1" : "0"), response, 200);
    if (ok) {
        auto_upload_mode_ = value;
    }
    return ok ? 1 : 0;
}

int SJ101m::set_weight_opennc(bool value)
{
    std::string response;
    return send_at_command(std::string("AT+OPENC=") + (value ? "1" : "0"), response, 200) ? 1 : 0;
}

int SJ101m::get_weight()
{
    std::string response;
    return send_at_command("AT+WEI", response, 200) ? 1 : 0;
}

int SJ101m::read_weight()
{
    std::lock_guard<std::mutex> lock(serial_mutex_);
    for (const auto &line : read_lines_locked(100)) {
        SJ101mWeightFrame frame;
        if (parse_weight_line(line, frame)) {
            publish_weight(frame);
            return 1;
        }
        handle_line(line);
    }
    return 0;
}

int SJ101m::parse_weight(uint8_t read_buffer[])
{
    if (!read_buffer) {
        return 0;
    }

    SJ101mWeightFrame frame;
    if (parse_weight_line(reinterpret_cast<const char *>(read_buffer), frame)) {
        publish_weight(frame);
        return 1;
    }

    return 0;
}

bool SJ101m::execute_command(const std::string &command, const std::vector<std::string> &args, std::string &response)
{
    bool build_ok = false;
    const std::string at_command = build_at_command(command, args, build_ok);
    if (!build_ok) {
        response = "不支持的命令或参数不合法: " + command;
        publish_log("ERROR: " + response);
        return false;
    }

    if (at_command == "AT+AUTO=0") {
        auto_upload_mode_ = false;
    }

    const bool ok = send_at_command(at_command, response, 300);
    if (ok && at_command == "AT+AUTO=1") {
        auto_upload_mode_ = true;
    }
    return ok;
}

bool SJ101m::send_at_command(const std::string &at_command, std::string &response, int timeout_ms)
{
    std::lock_guard<std::mutex> lock(serial_mutex_);
    response.clear();

    if (!serial_port_ || !serial_port_->isOpen()) {
        response = "串口未打开";
        publish_log("ERROR: " + response);
        return false;
    }

    const auto now = std::chrono::steady_clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_send_time_);
    if (elapsed.count() < 20) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20 - elapsed.count()));
    }

    const std::string data = at_command + "\r\n";
    try {
        const size_t written = serial_port_->write(reinterpret_cast<const uint8_t *>(data.data()), data.size());
        last_send_time_ = std::chrono::steady_clock::now();
        publish_log("TX: " + at_command);
        if (written != data.size()) {
            response = "串口写入不完整";
            publish_log("ERROR: " + response);
            return false;
        }
    } catch (const std::exception &e) {
        response = std::string("串口写入异常: ") + e.what();
        publish_log("ERROR: " + response);
        return false;
    }

    bool got_response = false;
    bool command_ok = true;
    std::ostringstream oss;
    for (const auto &line : read_lines_locked(timeout_ms)) {
        handle_line(line);
        if (oss.tellp() > 0) {
            oss << "\n";
        }
        oss << line;
        got_response = true;
        if (line == "ERROR" || line == "UNREADY") {
            command_ok = false;
        }
    }

    response = oss.str();
    if (!got_response) {
        response = "命令已发送，未收到返回";
        return false;
    }
    return command_ok;
}

std::vector<std::string> SJ101m::read_lines_locked(int timeout_ms)
{
    std::vector<std::string> lines;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);

    while (std::chrono::steady_clock::now() < deadline && running_)
    {
        try {
            const size_t available = serial_port_ ? serial_port_->available() : 0;
            if (available > 0) {
                std::string data = serial_port_->read(available);
                rx_buffer_.append(data);

                size_t pos = std::string::npos;
                while ((pos = rx_buffer_.find("\r\n")) != std::string::npos) {
                    std::string line = rx_buffer_.substr(0, pos);
                    rx_buffer_.erase(0, pos + 2);
                    if (!line.empty()) {
                        lines.push_back(line);
                    }
                }

                if (!lines.empty()) {
                    break;
                }
            }
        } catch (const std::exception &e) {
            publish_log(std::string("ERROR: 串口读取异常: ") + e.what());
            break;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    return lines;
}

void SJ101m::handle_line(const std::string &line)
{
    publish_log("RX: " + line);

    SJ101mWeightFrame frame;
    if (parse_weight_line(line, frame)) {
        publish_weight(frame);
    }
}

bool SJ101m::parse_weight_line(const std::string &line, SJ101mWeightFrame &frame)
{
    if (line.rfind("ST", 0) != 0) {
        return false;
    }

    const size_t comma1 = line.find(',');
    if (comma1 == std::string::npos || comma1 <= 2) {
        return false;
    }
    const size_t comma2 = line.find(',', comma1 + 1);
    if (comma2 == std::string::npos) {
        return false;
    }

    const std::string weight_text = line.substr(2, comma1 - 2);
    const std::string stable_text = line.substr(comma1 + 1, comma2 - comma1 - 1);
    const std::string overload_text = line.substr(comma2 + 1);

    try {
        frame.raw = line;
        frame.weight = std::stof(weight_text);
        frame.stable = stable_text == "1";
        frame.overload = overload_text == "1";
        frame.valid = true;
        return true;
    } catch (const std::exception &) {
        return false;
    }
}

void SJ101m::publish_weight(const SJ101mWeightFrame &frame)
{
    weight = frame.weight;
    is_stable = frame.stable;
    is_overload = frame.overload;

    if (picker_car_weigh_publisher_) {
        std_msgs::msg::Float32 msg;
        msg.data = is_stable ? weight : -weight;
        picker_car_weigh_publisher_->publish(msg);
    }

    if (sj101m_weight_publisher_) {
        picker_interfaces::msg::SJ101MWeight msg;
        msg.raw = frame.raw;
        msg.weight = frame.weight;
        msg.stable = frame.stable;
        msg.overload = frame.overload;
        msg.valid = frame.valid;
        sj101m_weight_publisher_->publish(msg);
    }

    RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), "称重数据: %.2f, 稳定: %d, 超载: %d",
                 weight, is_stable, is_overload);
}

void SJ101m::publish_log(const std::string &text)
{
    if (sj101m_log_publisher_) {
        std_msgs::msg::String msg;
        msg.data = text;
        sj101m_log_publisher_->publish(msg);
    }
}

std::string SJ101m::build_at_command(const std::string &command, const std::vector<std::string> &args, bool &ok)
{
    std::string cmd = command;
    std::transform(cmd.begin(), cmd.end(), cmd.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    ok = true;

    if (cmd == "AT") return "AT";
    if (cmd == "VERSION") return "AT+VERSION?";
    if (cmd == "ZERO") return "AT+ZERO";
    if (cmd == "WEI") return "AT+WEI";
    if (cmd == "AD") return "AT+AD";
    if (cmd == "CALW") return "AT+CALW";
    if (cmd == "CAL?") return "AT+CAL?";
    if (cmd == "AUTO?") return "AT+AUTO?";
    if (cmd == "OPENC?") return "AT+OPENC?";
    if (cmd == "FILTER?") return "AT+FILTER?";
    if (cmd == "PRINTX?") return "AT+PRINTX?";
    if (cmd == "SPEED?") return "AT+SPEED?";
    if (cmd == "TIMES?") return "AT+TIMES?";

    if (cmd == "AUTO" || cmd == "OPENC" || cmd == "FILTER" || cmd == "PRINTX" || cmd == "SPEED" || cmd == "TIMES") {
        if (args.size() != 1 || args[0].empty()) {
            ok = false;
            return "";
        }
        return "AT+" + cmd + "=" + args[0];
    }

    if (cmd == "CAL") {
        if (args.size() != 4 || args[0].empty() || args[1].empty() || args[2].empty() || args[3].empty()) {
            ok = false;
            return "";
        }
        return "AT+CAL=" + args[0] + "," + args[1] + "," + args[2] + "," + args[3];
    }

    if (cmd.rfind("AT", 0) == 0) {
        return cmd;
    }

    ok = false;
    return "";
}
