#include "h56_coulometer.hpp"
#include "../../picker_car_sensor_node.hpp"
#include <chrono>
#include "../../../../common/config/pconfig.hpp"

using namespace std::chrono_literals;

// #define H56_COULOMETER_SERIAL_PORT "/dev/ttyCH9344USB1"
// #define H56_COULOMETER_SERIAL_BAUDRATE 9600

H56Coulometer::H56Coulometer(PickerCarSensorNode* pickerCarSensorNode) : 
    pickerCarSensorNode_(pickerCarSensorNode),
    serial_port_(nullptr),
    serial_port_name_(PConfig::get_pconfig()->car_battery_serial_name),
    baud_rate_(PConfig::get_pconfig()->car_battery_serial_baud_rate),
    running_(false),
    total_frames_(0),
    valid_frames_(0),
    error_frames_(0)
{
    // 初始化数据成员
    battery_percentage = 0.0f;
    temperature = 0.0f;
    voltage = 0.0f;
    electric_current = 0.0f;
    power = 0.0f;
    accumulated_electrical_energy = 0.0f;
    accumulated_charging_energy = 0.0f;
    discharge_electrical_energy = 0.0f;
    capacity = 0;
    adjust_capacity = 0;
    charge = 0;
    accumulated_charging_capacity = 0;
    accumulated_discharge_capacity = 0;
    remaining_time_for_charging_and_discharging = 0;
    accumulated_discharge_time = 0;
    accumulated_running_time = 0;
    number_of_cycles = 0;
    alarm_status = 0;
    power_supply_status = 0;
    charging_mode = 0;
    
    // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][Battery] 开始初始化电池模块...");
    
    if (open_serial())
    {
        // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][Battery] 串口打开成功，创建电池状态发布器...");
        
        picker_car_battery_publisher_ = pickerCarSensorNode->create_publisher<sensor_msgs::msg::BatteryState>(
            "/picker_car/battery_state", 10);
        
        running_ = true;
        publish_thread_ = std::thread(&H56Coulometer::publish_battery_state_thread, this);
        
        // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][Battery] 电池模块初始化完成...");
    }
    else
    {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "电池库仑计模块初始化失败 - 串口打开失败");
    }
}

H56Coulometer::~H56Coulometer()
{
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][Battery] 电池模块退出...");
    
    running_ = false;
    if (publish_thread_.joinable()) {
        publish_thread_.join();
    }
    
    close_serial();
}

bool H56Coulometer::open_serial()
{
    try {
        serial_port_ = std::make_unique<serial::Serial>(
            serial_port_name_,
            baud_rate_,
            serial::Timeout::simpleTimeout(1000)
        );
        
        if (serial_port_->isOpen()) {
            //RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "成功打开电池串口: %s, 波特率: %d", 
            //           serial_port_name_.c_str(), baud_rate_);
            return true;
        } else {
            RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "电池串口打开失败");
            return false;
        }
    } catch (const std::exception& e) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "电池串口异常: %s", e.what());
        return false;
    }
}

void H56Coulometer::close_serial()
{
    if (serial_port_) {
        try {
            serial_port_->close();
            RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), "电池串口已关闭");
        } catch (const std::exception& e) {
            RCLCPP_WARN(pickerCarSensorNode_->get_logger(), "关闭电池串口异常: %s", e.what());
        }
    }
}

void H56Coulometer::publish_battery_state_thread()
{
    //RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "电池状态发布线程启动");
    
    while (rclcpp::ok() && running_)
    {
        // 读取电池库仑计数据
        if (read_battery()) {
            sensor_msgs::msg::BatteryState battery_state;
            
            // 设置时间戳
            battery_state.header.stamp = pickerCarSensorNode_->now();
            battery_state.header.frame_id = "battery_link";
            
            // 填充电池数据
            battery_state.voltage = this->voltage;
            battery_state.temperature = this->temperature;
            battery_state.current = this->electric_current;
            battery_state.charge = this->charge;
            battery_state.capacity = this->capacity;
            battery_state.percentage = this->battery_percentage / 10.0f; // 转换为0-1范围
            
            // 设置电池状态
            battery_state.power_supply_status = static_cast<uint8_t>(this->power_supply_status);
            battery_state.power_supply_health = static_cast<uint8_t>(this->alarm_status);
            
            // 设置其他ROS2标准字段
            battery_state.power_supply_technology = sensor_msgs::msg::BatteryState::POWER_SUPPLY_TECHNOLOGY_LION;
            battery_state.present = true;
            
            // 发布电池状态
            picker_car_battery_publisher_->publish(battery_state);
            
            RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), 
                        "电池状态发布 - 电压:%.2fV, 电流:%.2fA, 电量:%.1f%%, 温度:%.1f°C", 
                        voltage, electric_current, battery_percentage, temperature);
        }
        
        // 每10秒读取一次
        std::this_thread::sleep_for(1s);
    }
    
    //RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "电池状态发布线程退出");
}

int H56Coulometer::read_battery()
{
    if (!serial_port_ || !serial_port_->isOpen()) {
        return 0;
    }
    
    try {
        // 发送Modbus查询命令
        uint8_t query_cmd[] = {0x01, 0x04, 0x00, 0x00, 0x00, 0x32, 0x71, 0xDF};
        size_t bytes_written = serial_port_->write(query_cmd, sizeof(query_cmd));
        
        if (bytes_written != sizeof(query_cmd)) {
            RCLCPP_WARN(pickerCarSensorNode_->get_logger(), "发送命令不完整");
            error_frames_++;
            return 0;
        }
        
        // 等待响应
        //std::this_thread::sleep_for(std::chrono::milliseconds(200));
        
        // 读取响应数据 - 像JY901一样直接读取
        uint8_t buffer[256];
        int bytes_read = serial_port_->read(buffer, sizeof(buffer));
        
        if (bytes_read > 0) {
            // RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), "读取到 %d 字节电池数据", bytes_read);
            
            // // 打印原始数据用于调试
            // std::stringstream hex_stream;
            // hex_stream << "电池原始数据: ";
            // for (int i = 0; i < std::min(bytes_read, 30); i++) {
            //     hex_stream << std::hex << std::setw(2) << std::setfill('0') 
            //               << static_cast<int>(buffer[i]) << " ";
            // }
            // if (bytes_read > 30) hex_stream << "...";
            // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "%s", hex_stream.str().c_str());
            
            if (bytes_read > 67) {
                // 解析电池数据
                this->battery_percentage = 1.0 * ((buffer[3] << 8) | buffer[4]);
                this->temperature = 0.1f * ((buffer[5] << 8) | buffer[6]);
                this->voltage = 0.01f * ((buffer[7] << 8) | buffer[8]);
                this->electric_current = 0.01f * ((buffer[9] << 8) | buffer[10]);
                this->power = 0.1f * ((buffer[11] << 24) | (buffer[12] << 16) | 
                                      (buffer[13] << 8) | buffer[14]);
                
                this->capacity = (buffer[27] << 24) | (buffer[28] << 16) | 
                                (buffer[29] << 8) | buffer[30];
                this->charge = (buffer[35] << 24) | (buffer[36] << 16) | 
                              (buffer[37] << 8) | buffer[38];
                this->alarm_status = (buffer[61] << 8) | buffer[62];
                this->power_supply_status = (buffer[63] << 8) | buffer[64];
                
                total_frames_++;
                valid_frames_++;
                return 1;
            } else {
                error_frames_++;
                RCLCPP_WARN(pickerCarSensorNode_->get_logger(), "电池响应数据长度不足: %d字节", bytes_read);
            }
        } else {
            RCLCPP_WARN(pickerCarSensorNode_->get_logger(), "无电池响应数据");
            error_frames_++;
        }
        
    } catch (const std::exception& e) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "读取电池数据异常: %s", e.what());
        error_frames_++;
    }
    
    return 0;
}

void H56Coulometer::print()
{
    std::lock_guard<std::mutex> lock(data_mutex_);
    
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "------------电池信息--------------");
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "电量百分比: %.1f%%", this->battery_percentage);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "温度: %.1f°C", this->temperature);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "电压: %.2fV", this->voltage);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "电流: %.2fA", this->electric_current);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "功率: %.1fW", this->power);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "标称容量: %dmAh", this->capacity);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "剩余容量: %dmAh", this->charge);
    
    std::string status_str;
    switch(this->power_supply_status) {
        case 1: status_str = "放电"; break;
        case 2: status_str = "充电"; break;
        default: status_str = "静止"; break;
    }
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "充放电状态: %s", status_str.c_str());
    
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "报警状态: %d", this->alarm_status);
}
