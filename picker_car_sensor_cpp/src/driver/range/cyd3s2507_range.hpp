
#ifndef _CYD3S2507_RANGE_H_
#define _CYD3S2507_RANGE_H_

// CYD3S2507 模块测距

// #include "../../../../common/uart/cp_uart.hpp"
#include "../../driver/uart/cp_uart.hpp"

class Cyd3s2507Range : public CPUart
{
public:
    Cyd3s2507Range(const char *port_name, int baud_rate);
    virtual ~Cyd3s2507Range();

    int read_range();

    void set_interval(uint16_t interval); // 设置返回时间间隔 最小值为 33(毫秒)
    void set_hex_output();                // 设为hex格式输出
    void set_string_output();             // 设为字符串格式输出
    void calibration();                   // 校准
    bool is_string_ouput() { return this->is_string_ouput_; }

private:
    // xor8 校验计算
    unsigned char get_xor8(unsigned char *str, unsigned char length);

    uint8_t addr_[4]; // 设备地址
    bool is_string_ouput_;
};

#endif //_CYD3S2507_RANGE_H_