#include "hl_las1.hpp"

#include <exception>

HlLas1::HlLas1(const std::string &port_name, uint32_t baud_rate, uint8_t slave_id)
    : port_name_(port_name), baud_rate_(baud_rate), slave_id_(slave_id)
{
}

HlLas1::~HlLas1()
{
    close();
}

bool HlLas1::open(std::string &error)
{
    error.clear();
    if (is_ready())
    {
        return true;
    }

    try
    {
        serial_.setPort(port_name_);
        serial_.setBaudrate(baud_rate_);
        serial_.setBytesize(serial::eightbits);
        serial_.setParity(serial::parity_none);
        serial_.setStopbits(serial::stopbits_one);
        serial_.setFlowcontrol(serial::flowcontrol_none);
        serial::Timeout timeout = serial::Timeout::simpleTimeout(100);
        serial_.setTimeout(timeout);
        serial_.open();

        if (!serial_.isOpen())
        {
            error = "串口打开失败";
            return false;
        }
    }
    catch (const std::exception &e)
    {
        error = e.what();
        return false;
    }

    return true;
}

void HlLas1::close()
{
    try
    {
        if (serial_.isOpen())
        {
            serial_.close();
        }
    }
    catch (const std::exception &)
    {
    }
}

bool HlLas1::is_ready() const
{
    return serial_.isOpen();
}

int HlLas1::read_range_mm(std::string &error)
{
    error.clear();
    if (!is_ready())
    {
        error = "串口未打开";
        return -1;
    }

    try
    {
        const auto request = make_read_request(slave_id_);
        serial_.flushInput();

        if (serial_.write(request.data(), request.size()) != request.size())
        {
            error = "Modbus 请求发送不完整";
            return -1;
        }

        std::array<uint8_t, 7> response{};
        std::size_t received = 0;
        while (received < response.size())
        {
            const std::size_t length = serial_.read(
                response.data() + received, response.size() - received);
            if (length == 0)
            {
                break;
            }
            received += length;
        }

        if (received != response.size())
        {
            error = "Modbus 响应长度错误";
            return -1;
        }
        if (response[0] != slave_id_ || response[1] != 0x03 || response[2] != 0x02)
        {
            error = "Modbus 响应地址或功能码错误";
            return -1;
        }

        const uint16_t expected_crc = crc16_modbus(response.data(), response.size() - 2);
        const uint16_t received_crc = static_cast<uint16_t>(response[5]) |
                                      (static_cast<uint16_t>(response[6]) << 8);
        if (received_crc != expected_crc)
        {
            error = "Modbus CRC 校验失败";
            return -1;
        }

        return (static_cast<int>(response[3]) << 8) | response[4];
    }
    catch (const std::exception &e)
    {
        error = e.what();
        close();
        return -1;
    }
}

bool HlLas1::change_slave_id(uint8_t new_slave_id, std::string &error)
{
    error.clear();
    if (new_slave_id < 1 || new_slave_id > 254)
    {
        error = "设备地址必须在 1 到 254 之间";
        return false;
    }
    if (!is_ready())
    {
        error = "串口未打开";
        return false;
    }

    try
    {
        const auto request = make_change_slave_id_request(slave_id_, new_slave_id);
        serial_.flushInput();

        if (serial_.write(request.data(), request.size()) != request.size())
        {
            error = "修改设备地址请求发送不完整";
            return false;
        }

        std::array<uint8_t, 8> response{};
        std::size_t received = 0;
        while (received < response.size())
        {
            const std::size_t length = serial_.read(
                response.data() + received, response.size() - received);
            if (length == 0)
            {
                break;
            }
            received += length;
        }

        if (received != response.size())
        {
            error = "修改设备地址响应长度错误";
            return false;
        }
        if (response != request)
        {
            error = "修改设备地址响应内容错误";
            return false;
        }
    }
    catch (const std::exception &e)
    {
        error = e.what();
        close();
        return false;
    }

    return true;
}

bool HlLas1::change_baud_rate(uint32_t new_baud_rate, std::string &error)
{
    error.clear();

    uint8_t baud_rate_code = 0;
    switch (new_baud_rate)
    {
        case 2400: baud_rate_code = 0x01; break;
        case 4800: baud_rate_code = 0x02; break;
        case 9600: baud_rate_code = 0x03; break;
        case 19200: baud_rate_code = 0x04; break;
        case 38400: baud_rate_code = 0x05; break;
        case 57600: baud_rate_code = 0x06; break;
        case 115200: baud_rate_code = 0x07; break;
        default:
            error = "不支持的波特率";
            return false;
    }

    if (!is_ready())
    {
        error = "串口未打开";
        return false;
    }

    try
    {
        const auto request = make_change_baud_rate_request(slave_id_, baud_rate_code);
        serial_.flushInput();

        if (serial_.write(request.data(), request.size()) != request.size())
        {
            error = "修改波特率请求发送不完整";
            return false;
        }

        std::array<uint8_t, 8> response{};
        std::size_t received = 0;
        while (received < response.size())
        {
            const std::size_t length = serial_.read(
                response.data() + received, response.size() - received);
            if (length == 0)
            {
                break;
            }
            received += length;
        }

        if (received != response.size())
        {
            error = "修改波特率响应长度错误";
            return false;
        }
        if (response != request)
        {
            error = "修改波特率响应内容错误";
            return false;
        }
    }
    catch (const std::exception &e)
    {
        error = e.what();
        close();
        return false;
    }

    return true;
}

uint16_t HlLas1::crc16_modbus(const uint8_t *data, std::size_t length)
{
    uint16_t crc = 0xFFFF;
    for (std::size_t i = 0; i < length; ++i)
    {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
        {
            if ((crc & 0x0001) != 0)
            {
                crc = static_cast<uint16_t>((crc >> 1) ^ 0xA001);
            }
            else
            {
                crc = static_cast<uint16_t>(crc >> 1);
            }
        }
    }
    return crc;
}

std::array<uint8_t, 8> HlLas1::make_read_request(uint8_t slave_id)
{
    std::array<uint8_t, 8> request{
        slave_id,
        0x03,
        0x00,
        0x00,
        0x00,
        0x01,
        0x00,  // 最后两位crc校验
        0x00};

    const uint16_t crc = crc16_modbus(request.data(), 6);
    request[6] = static_cast<uint8_t>(crc & 0xFF);
    request[7] = static_cast<uint8_t>(crc >> 8);
    return request;
}

std::array<uint8_t, 8> HlLas1::make_change_slave_id_request(
    uint8_t slave_id, uint8_t new_slave_id)
{
    std::array<uint8_t, 8> request{
        slave_id,
        0x06,
        0x00,
        0x01,
        0x00,
        new_slave_id,
        0x00,
        0x00};

    const uint16_t crc = crc16_modbus(request.data(), 6);
    request[6] = static_cast<uint8_t>(crc & 0xFF);
    request[7] = static_cast<uint8_t>(crc >> 8);
    return request;
}

std::array<uint8_t, 8> HlLas1::make_change_baud_rate_request(
    uint8_t slave_id, uint8_t baud_rate_code)
{
    std::array<uint8_t, 8> request{
        slave_id,
        0x06,
        0x00,
        0x02,
        0x00,
        baud_rate_code,
        0x00,
        0x00};

    const uint16_t crc = crc16_modbus(request.data(), 6);
    request[6] = static_cast<uint8_t>(crc & 0xFF);
    request[7] = static_cast<uint8_t>(crc >> 8);
    return request;
}
