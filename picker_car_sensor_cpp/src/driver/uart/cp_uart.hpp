#ifndef _CP_UART_H_
#define _CP_UART_H_

#include <serial/serial.h>
#include <cstdint>
#include <string>
#include <memory>
#include <mutex>

class CPUart
{
public:
    CPUart();
    CPUart(const char *port_name, int baudrate);
    ~CPUart();

    void init(const char *port_name, int baudrate);

    // 写入全部数据
    int write(const uint8_t *data, int length);
    
    // 读取缓冲区全部数据（保持原行为：尝试20次，每次等待1ms）
    int read(uint8_t *buffer, int length);
    
    // 检查串口是否就绪
    bool is_ready();

private:
    // ROS serial库对象
    std::unique_ptr<serial::Serial> serial_;
    std::mutex serial_mutex_;
    
    // 配置参数
    std::string port_name_;
    int baudrate_;
    
    // 读取缓冲区
    static constexpr size_t READ_BUFFER_SIZE = 1024;
};

#endif //_CP_UART_H_
