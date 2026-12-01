#include "rfid_modbus.hpp"
#include <cstring>
#include <vector>

RfidModbus::RfidModbus(const char *port_name, int baud_rate, unsigned char slave_addr)
    : serial_port_(nullptr),
      serial_port_name_(port_name),
      baud_rate_(baud_rate),
      slave_addr_(slave_addr)
{
    open_serial();
}

RfidModbus::~RfidModbus()
{
    close_serial();
}

bool RfidModbus::open_serial()
{
    try
    {
        serial_port_ = std::make_unique<serial::Serial>(
            serial_port_name_,
            baud_rate_,
            serial::Timeout::simpleTimeout(1000));

        if (serial_port_ && serial_port_->isOpen())
        {
            return true;
        }
    }
    catch (const std::exception &e)
    {
        // 可根据需要增加日志打印
    }

    return false;
}

void RfidModbus::close_serial()
{
    if (serial_port_ && serial_port_->isOpen())
    {
        serial_port_->close();
    }
}

int RfidModbus::read_id(unsigned char *epc_id, unsigned char &epc_len)
{
    if (!serial_port_ || !serial_port_->isOpen())
    {
        return 0;
    }

    epc_len = 0;

    // 先清空串口缓存，避免历史数据干扰
    serial_port_->flushInput();
    serial_port_->flushOutput();

    // 发送 Modbus 读命令
    // if (!send_read_cmd())
    // {
    //     return 0;
    // }

    // 读取返回数据
    unsigned char buffer[256];
    std::memset(buffer, 0, sizeof(buffer));

    size_t bytes_read = serial_port_->read(buffer, sizeof(buffer));
    if (bytes_read < 5)
    {
        return 0;
    }

    // 在接收缓冲里查找合法帧
    for (size_t i = 0; i < bytes_read; ++i)
    {
        if (buffer[i] != slave_addr_)
        {
            continue;
        }

        if (i + 5 > bytes_read)
        {
            break;
        }

        // 功能码必须是 0x03
        if (buffer[i + 1] != 0x03)
        {
            continue;
        }

        unsigned char byte_count = buffer[i + 2];
        int full_len = 3 + byte_count + 2; // 地址+功能码+字节数 + 数据 + CRC16

        if (i + full_len > bytes_read)
        {
            continue;
        }

        int ret = parse_epc_frame(buffer + i, full_len, epc_id, epc_len);
        if (ret == 1)
        {
            return 1;
        }
    }

    return 0;
}

bool RfidModbus::send_read_cmd(unsigned short reg_addr, unsigned short reg_num)
{
    if (!serial_port_ || !serial_port_->isOpen())
    {
        return false;
    }

    unsigned char cmd[8];
    cmd[0] = slave_addr_;                  // 站号
    cmd[1] = 0x03;                         // 读保持寄存器
    cmd[2] = (reg_addr >> 8) & 0xFF;       // 寄存器地址高字节
    cmd[3] = reg_addr & 0xFF;              // 寄存器地址低字节
    cmd[4] = (reg_num >> 8) & 0xFF;        // 寄存器数量高字节
    cmd[5] = reg_num & 0xFF;               // 寄存器数量低字节

    unsigned short crc = calc_crc16(cmd, 6);
    cmd[6] = crc & 0xFF;                   // Modbus CRC 低字节在前
    cmd[7] = (crc >> 8) & 0xFF;            // 高字节在后

    size_t bytes_written = serial_port_->write(cmd, 8);
    return bytes_written == 8;
}

int RfidModbus::parse_epc_frame(const unsigned char *frame, int frame_len, unsigned char *epc_id, unsigned char &epc_len)
{
    if (!frame || frame_len < 5)
    {
        return 0;
    }

    // 基本帧校验
    if (frame[0] != slave_addr_ || frame[1] != 0x03)
    {
        return 0;
    }

    unsigned char byte_count = frame[2];
    if (frame_len != (3 + byte_count + 2))
    {
        return 0;
    }

    // CRC 校验
    unsigned short crc_calc = calc_crc16(frame, frame_len - 2);
    unsigned short crc_recv = (unsigned short)frame[frame_len - 2] |
                              ((unsigned short)frame[frame_len - 1] << 8);

    if (crc_calc != crc_recv)
    {
        return 0;
    }

    // 示例：
    // 01 03 0E 00 01 11 22 33 44 FF FF FF 55 66 77 88 CRC CRC
    //
    // 其中 0E 表示后面有 14 个数据字节
    // 数据区前 2 字节是标签签约值/状态，后 12 字节是 EPC
    //
    // EPC 从 frame[5] 开始，长度 = byte_count - 2
    if (byte_count < 2)
    {
        return 0;
    }

    epc_len = byte_count - 2;
    for (int i = 0; i < epc_len; ++i)
    {
        epc_id[i] = frame[5 + i];
    }

    return 1;
}

unsigned short RfidModbus::calc_crc16(const unsigned char *data, int len)
{
    unsigned short crc = 0xFFFF;

    for (int i = 0; i < len; ++i)
    {
        crc ^= data[i];
        for (int j = 0; j < 8; ++j)
        {
            if (crc & 0x0001)
            {
                crc >>= 1;
                crc ^= 0xA001;
            }
            else
            {
                crc >>= 1;
            }
        }
    }

    return crc;
}
