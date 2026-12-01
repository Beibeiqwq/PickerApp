#include "cp_uart.hpp"
#include <algorithm>
#include <string.h>
#include <unistd.h>
#include <rclcpp/rclcpp.hpp>
#include <chrono>
#include <thread>

using namespace std::chrono_literals;

CPUart::CPUart()
{

}

CPUart::CPUart(const char *port_name, int baudrate)
{
    this->init(port_name, baudrate);
}

CPUart::~CPUart()
{
    std::lock_guard<std::mutex> lock(serial_mutex_);
    if (serial_ && serial_->isOpen()) {
        try {
            serial_->close();
        } catch (const std::exception& e) {
            // 忽略关闭时的异常
        }
    }
}

void CPUart::init(const char *port_name, int baudrate)
{
    this->port_name_ = port_name;
    this->baudrate_ = baudrate;

    try {
        // 使用ROS serial库创建串口对象
        // 配置参数：8数据位，无校验，1停止位，无流控制
        serial::Timeout timeout = serial::Timeout::simpleTimeout(100); // 100ms超时
        
        serial_ = std::make_unique<serial::Serial>(
            port_name_,
            baudrate_,
            timeout,
            serial::eightbits,    // 8数据位
            serial::parity_none,  // 无校验
            serial::stopbits_one, // 1停止位
            serial::flowcontrol_none // 无流控制
        );
        
        if (serial_->isOpen()) {
            // 保持原代码的注释风格，可以添加日志
            // cout << "串口打开成功！" << endl;
        } else {
            // cerr << "串口打开失败！" << endl;
            // return -1;
        }
    } catch (const std::exception& e) {
        // 可选：添加错误日志
        // cerr << "串口异常: " << e.what() << endl;
    }
}

// 写入全部数据 - 保持原接口
int CPUart::write(const uint8_t *data, int length)
{
    std::lock_guard<std::mutex> lock(serial_mutex_);
    
    if (!serial_ || !serial_->isOpen()) {
        return -1;
    }
    
    try {
        size_t bytes_written = serial_->write(data, length);
        return static_cast<int>(bytes_written);
    } catch (const std::exception& e) {
        return -1;
    }
}

// 读取缓冲区全部数据 - 保持原行为（尝试20次，每次等待1ms）
int CPUart::read(uint8_t *buffer, int length)
{
    if (!buffer || length <= 0) {
        return -1;
    }
    
    char read_buffer[READ_BUFFER_SIZE];
    
    for (int i = 0; i < 20; i++) {
        {
            std::lock_guard<std::mutex> lock(serial_mutex_);

            if (!serial_ || !serial_->isOpen()) {
                return -1;
            }

            try {
                const size_t bytes_available = serial_->available();

                if (bytes_available > 0) {
                    const size_t bytes_to_read = std::min(
                        bytes_available,
                        std::min(READ_BUFFER_SIZE, static_cast<size_t>(length)));
                    const size_t bytes_read = serial_->read(
                        reinterpret_cast<uint8_t*>(read_buffer), bytes_to_read);

                    if (bytes_read > 0) {
                        memcpy(buffer, read_buffer, bytes_read);
                        return static_cast<int>(bytes_read);
                    }
                }
            } catch (const std::exception&) {
                return -1;
            }
        }

        usleep(1 * 1000); // 等待1ms
    }
    
    return 0; // 超时无数据（原代码返回-1，但超时应该是正常情况）
}

bool CPUart::is_ready()
{
    std::lock_guard<std::mutex> lock(serial_mutex_);
    return serial_ && serial_->isOpen();
}
