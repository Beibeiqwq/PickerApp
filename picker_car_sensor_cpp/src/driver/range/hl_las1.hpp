#ifndef _HL_LAS1_H_
#define _HL_LAS1_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include <serial/serial.h>

class HlLas1
{
public:
    HlLas1(const std::string &port_name, uint32_t baud_rate, uint8_t slave_id);
    ~HlLas1();

    bool open(std::string &error);
    void close();
    bool is_ready() const;

    // 返回毫米距离，读取失败时返回 -1。
    int read_range_mm(std::string &error);

    // 修改设备地址，成功后需重新上电，并使用新地址重新创建驱动。
    bool change_slave_id(uint8_t new_slave_id, std::string &error);

    // 修改设备波特率，成功后需重新上电，并使用新波特率重新创建驱动。
    bool change_baud_rate(uint32_t new_baud_rate, std::string &error);

    static uint16_t crc16_modbus(const uint8_t *data, std::size_t length);
    static std::array<uint8_t, 8> make_read_request(uint8_t slave_id);
    static std::array<uint8_t, 8> make_change_slave_id_request(
        uint8_t slave_id, uint8_t new_slave_id);
    static std::array<uint8_t, 8> make_change_baud_rate_request(
        uint8_t slave_id, uint8_t baud_rate_code);

private:
    std::string port_name_;
    uint32_t baud_rate_;
    uint8_t slave_id_;
    serial::Serial serial_;
};

#endif // _HL_LAS1_H_
