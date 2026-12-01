#ifndef H56_COULOMETER_HPP
#define H56_COULOMETER_HPP

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/battery_state.hpp"
#include <serial/serial.h>
#include <memory>
#include <thread>
#include <atomic>
#include <mutex>

class PickerCarSensorNode;

class H56Coulometer
{
public:
    H56Coulometer(PickerCarSensorNode* pickerCarSensorNode);
    ~H56Coulometer();

    int read_battery();           // 读取电池数据
    void print();                 // 打印电池信息

    // 电池数据成员
    float battery_percentage;               // 电量百分比
    float temperature;                      // 温度 (°C)
    float voltage;                          // 电压 (V)
    float electric_current;                 // 电流 (A)
    float power;                            // 功率 (W)
    float accumulated_electrical_energy;    // 累计电能 (kWh)
    float accumulated_charging_energy;      // 累计充电电能 (kWh)
    float discharge_electrical_energy;      // 放电电能 (kWh)
    unsigned int capacity;                  // 标称容量 (mAh)
    unsigned int adjust_capacity;           // 修正标称容量 (mAh)
    unsigned int charge;                    // 剩余容量 (mAh)
    unsigned int accumulated_charging_capacity;    // 累计充电容量 (mAh)
    unsigned int accumulated_discharge_capacity;   // 累计放电容量 (mAh)
    unsigned int remaining_time_for_charging_and_discharging; // 充放电剩余时间 (秒)
    unsigned int accumulated_discharge_time;       // 累计放电时间 (秒)
    unsigned int accumulated_running_time;         // 累计运行时间 (秒)
    unsigned short number_of_cycles;               // 充放电循环次数
    unsigned short alarm_status;                   // 报警状态
    unsigned short power_supply_status;            // 充放电状态 (1:放电, 2:充电, 其他:静止)
    unsigned short charging_mode;                  // 充电模式 (1:手动, 2:自动)

private:
    bool open_serial();                      // 打开串口
    void close_serial();                     // 关闭串口
    void publish_battery_state_thread();     // 电池状态发布线程

    // ROS2相关
    PickerCarSensorNode* pickerCarSensorNode_;
    rclcpp::Publisher<sensor_msgs::msg::BatteryState>::SharedPtr picker_car_battery_publisher_;
    
    // 串口相关
    std::unique_ptr<serial::Serial> serial_port_;
    std::string serial_port_name_;
    int baud_rate_;
    
    // 线程控制
    std::thread publish_thread_;
    std::atomic<bool> running_;
    std::mutex data_mutex_;
    
    // 统计数据
    unsigned long total_frames_;
    unsigned long valid_frames_;
    unsigned long error_frames_;
};

#endif // H56_COULOMETER_HPP