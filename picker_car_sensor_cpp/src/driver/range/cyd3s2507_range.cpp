#include "cyd3s2507_range.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string>

// #define FRONT_SERIAL_PORT "/dev/ttyCH9344USB8"
// #define FRONT_SERIAL_BAUDRATE 9600    // 串口波特率
#define DATA_LEN 10
#define READ_BUF_SIZE 100 // 读取缓冲区大小

Cyd3s2507Range::Cyd3s2507Range(const char *port_name, int baud_rate) : CPUart(port_name, baud_rate)
{
    addr_[0] = addr_[1] = addr_[2] = addr_[3] = 0x00;
}

Cyd3s2507Range::~Cyd3s2507Range()
{
}

int Cyd3s2507Range::read_range()
{
    unsigned char read_buffer[READ_BUF_SIZE];
    int read_len;

    read_len = this->read(read_buffer, sizeof(read_buffer)); // 从串口读取数据
    if (read_len == -1)
    {
        // perror("car_front_range_read uart_read");
        return -1;
    }

    int distance = -1;
    if (read_len >= DATA_LEN)
    {
        // for(int i=0; i+7<read_len; i++) {
        //     if(read_buffer[i] == 0x5A && read_buffer[i+1] == 0x5A) {
        //         int distance =(read_buffer[i+4]<<8) | read_buffer[i+5];
        //         return distance;
        //     }
        // }

        is_string_ouput_ = false;

        // 先判断是否为字符串输出, 字符串输出一帧数据至少32个字节
        for (int i = 0; read_len - i >= 32; i++)
        {
            // 回车符加冒号判断是否为字符串输出
            if (read_buffer[i] == 0x0D && read_buffer[i + 1] == 0x0A && read_buffer[i + 26] == 0x3A)
            {
                // 是字符串输出
                std::string str_data;
                int char_index = i + 27;
                while (char_index < read_len && read_buffer[char_index] >= 0x30 && read_buffer[char_index] <= 0x39)
                {
                    str_data.push_back(read_buffer[char_index]);
                    char_index++;
                }

                if (!str_data.empty())
                {
                    distance = std::stoi(str_data);
                }

                is_string_ouput_ = true;
                return distance;
            }
        }

        // HEX输出一帧数据为10字节

        int begin_index = -1;
        for (int i = 0; read_len - i >= DATA_LEN; i++)
        {
            uint8_t xor8 = get_xor8(read_buffer + i, DATA_LEN - 1);
            if (xor8 == read_buffer[i + DATA_LEN - 1] && read_buffer[i + 4] == DATA_LEN)
            {
                begin_index = i;
                break;
            }
        }

        if (begin_index < 0)
        {
            return 0;
        }

        // 保存设备地址
        if (addr_[0] == 0x00)
        {
            addr_[0] = read_buffer[begin_index];
            addr_[1] = read_buffer[begin_index + 1];
            addr_[2] = read_buffer[begin_index + 2];
            addr_[3] = read_buffer[begin_index + 3];
        }

        distance = (read_buffer[begin_index + 7] << 8) | read_buffer[begin_index + 8];
    }

    return distance;
}

// 设置返回时间间隔 最小值为 33(毫秒)
void Cyd3s2507Range::set_interval(uint16_t interval)
{
    if (addr_[0] == 0x00 && addr_[1] == 0x00 && addr_[2] == 0x00 && addr_[3] == 0x00)
    {
        return;
    }

    if (interval < 33)
    {
        return;
    }

    uint8_t data[DATA_LEN];

    data[0] = addr_[0];
    data[1] = addr_[1];
    data[2] = addr_[2];
    data[3] = addr_[3];

    data[4] = DATA_LEN; // 长度

    data[5] = 0x13;                     // 命令
    data[6] = 0x00;                     // 地址
    data[7] = (uint8_t)(interval >> 8); // 数据
    data[8] = (uint8_t)interval;        // 数据

    data[DATA_LEN - 1] = get_xor8(data, DATA_LEN - 1);
}

// 设为hex格式输出
void Cyd3s2507Range::set_hex_output()
{
    if (addr_[0] == 0x00 && addr_[1] == 0x00 && addr_[2] == 0x00 && addr_[3] == 0x00)
    {
        return;
    }

    uint8_t data[DATA_LEN];

    data[0] = addr_[0];
    data[1] = addr_[1];
    data[2] = addr_[2];
    data[3] = addr_[3];

    data[4] = DATA_LEN; // 长度

    data[5] = 0x12; // 命令
    data[6] = 0x00; // 地址
    data[7] = 0x00; // 数据
    data[8] = 0x01; // 数据

    data[DATA_LEN - 1] = get_xor8(data, DATA_LEN - 1);
}

// 设为字符串格式输出
void Cyd3s2507Range::set_string_output()
{
    if (addr_[0] == 0x00 && addr_[1] == 0x00 && addr_[2] == 0x00 && addr_[3] == 0x00)
    {
        return;
    }

    uint8_t data[DATA_LEN];

    data[0] = addr_[0];
    data[1] = addr_[1];
    data[2] = addr_[2];
    data[3] = addr_[3];

    data[4] = DATA_LEN; // 长度

    data[5] = 0x12; // 命令
    data[6] = 0x01; // 地址
    data[7] = 0x00; // 数据
    data[8] = 0x02; // 数据

    data[DATA_LEN - 1] = get_xor8(data, DATA_LEN - 1);
}

// 校准
void Cyd3s2507Range::calibration()
{
    if (addr_[0] == 0x00 && addr_[1] == 0x00 && addr_[2] == 0x00 && addr_[3] == 0x00)
    {
        return;
    }

    uint8_t data[DATA_LEN];

    data[0] = addr_[0];
    data[1] = addr_[1];
    data[2] = addr_[2];
    data[3] = addr_[3];

    data[4] = DATA_LEN; // 长度

    data[5] = 0x15; // 命令
    data[6] = 0x00; // 地址
    data[7] = 0x00; // 数据
    data[8] = 0xC1; // 数据

    data[DATA_LEN - 1] = get_xor8(data, DATA_LEN - 1);
}

// xor8 校验计算
unsigned char Cyd3s2507Range::get_xor8(unsigned char *str, unsigned char length)
{
    unsigned char chksum = 0;
    unsigned char i = 0;
    for (i = 0; i < length; i++)
    {
        chksum ^= *str++;
    }
    return chksum;
}