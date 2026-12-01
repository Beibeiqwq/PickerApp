#include "yz_uhf.hpp"
#include <cstring>
#include <serial/serial.h>
#include <memory>

YZUhf::YZUhf(const char *port_name, int baud_rate) : 
    serial_port_(nullptr),
    serial_port_name_(port_name),
    baud_rate_(baud_rate)
{
    open_serial();
}

YZUhf::~YZUhf()
{
    if (serial_port_) {
        serial_port_->close();
    }
}

bool YZUhf::open_serial()
{
    try {
        serial_port_ = std::make_unique<serial::Serial>(
            serial_port_name_,
            baud_rate_,
            serial::Timeout::simpleTimeout(1000)
        );
        
        if (serial_port_->isOpen()) {
            return true;
        }
    } catch (const std::exception& e) {
        // 错误处理
    }
    return false;
}

/**
读取rfid标签
epc_id 标签值
rssi 信号强度
*/
int YZUhf::read_id(unsigned char *epc_id, unsigned char& rssi)
{
    if (!serial_port_ || !serial_port_->isOpen()) {
        return 0;
    }
    
    unsigned char buffer[100];
    int result = 0;

    // 直接读取数据
    int bytes_read = serial_port_->read(buffer, sizeof(buffer));
    
    unsigned char frame_buffer[28];
    frame_buffer[0] = 0x00;
    int frame_len = 28;
    
    if (bytes_read > 0)
    {
        for (int i = 0; i < bytes_read; i++)
        {
            if (bytes_read - i >= frame_len)
            {
                if (buffer[i] == 0x52 && buffer[i + 8] == 0x50)
                {
                    memcpy(frame_buffer, buffer + i, frame_len);
                    break;
                }
            }
        }
    }

    if (frame_buffer[0] != 0x00)
    {
        // 检验和
        if (this->caculate_checksum(frame_buffer, frame_len - 1) == frame_buffer[frame_len - 1])
        {
            // 判断是否为EPC标签数据帧
            if (frame_buffer[8] == 0x50 && frame_buffer[10] == 0x01)
            {
                unsigned char epc_len = frame_buffer[11];
                for (int i = 0; i < epc_len; i++)
                {
                    epc_id[i] = frame_buffer[12 + i];
                }

                // 信号强度帧
                if(frame_buffer[24] == 0x05 && frame_buffer[25] == 0x01)
                {
                    rssi = frame_buffer[26];
                }

                result = epc_len; // 返回EPC数据长度
            }
        }
    }

    return result;
}

unsigned char YZUhf::caculate_checksum(unsigned char *buff_ptr, unsigned char len)
{
    unsigned char index = 0;
    unsigned char check_sum = 0;
    for (index = 0; index < len; index++)
    {
        check_sum += buff_ptr[index];
    }
    check_sum = ~check_sum + 1;
    return check_sum;
}