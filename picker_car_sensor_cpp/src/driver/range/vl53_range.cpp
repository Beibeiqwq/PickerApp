#include "vl53_range.hpp"
#include <stdio.h>
#include <stdlib.h>

// #define FRONT_SERIAL_PORT "/dev/ttyCH9344USB8"
// #define FRONT_SERIAL_BAUDRATE 9600    // 串口波特率
#define READ_BUF_SIZE 16 // 读取缓冲区大小

Vl53Range::Vl53Range(const char *port_name, int baud_rate) : CPUart(port_name, baud_rate),
                                                             range_model_(RM_MODBUS)
{
}

Vl53Range::~Vl53Range()
{
}
int Vl53Range::read_range(uint8_t deviceNo)
{
    if (is_modbus_model())
    {
        send_modbus_cmd_get_range(deviceNo);
        return modbus_read_range(deviceNo);
    }

    return -1;
}

int Vl53Range::modbus_read_range(uint8_t deviceNo)
{

    unsigned char read_buffer[READ_BUF_SIZE];
    int read_len;

    read_len = this->read(read_buffer, sizeof(read_buffer)); // 从串口读取数据
    if (read_len < 0)
    {
        // perror("car_front_range_read uart_read");
        return -1;
    }

    int distance = -1;
    if (read_len >= 7)
    {
        // for(int i=0; i+7<read_len; i++) {
        //     if(read_buffer[i] == 0x5A && read_buffer[i+1] == 0x5A) {
        //         int distance =(read_buffer[i+4]<<8) | read_buffer[i+5];
        //         return distance;
        //     }
        // }

        // printf("小车前测距：");
        // for(int i=0;i<read_len;i++) {
        //     printf("0x%02X ", read_buffer[i]);
        // }
        // printf("\n");

        for (int i = 0; i + 6 < read_len; i++)
        {
            if (read_buffer[i] == deviceNo)
            {
                uint8_t *crc = modbus_crc(read_buffer + i, 5);
                if (crc[0] == read_buffer[i + 5] && crc[1] == read_buffer[i + 6])
                {
                    distance = (read_buffer[i + 3] << 8) | read_buffer[i + 4];
                }
            }
        }
    }

    return distance;
}

void Vl53Range::send_modbus_cmd_get_range(uint8_t deviceNo)
{
    uint8_t sendBuffer[8];

    sendBuffer[0] = deviceNo; // 设备编号
    sendBuffer[1] = 0x03;      // 命令码

    sendBuffer[2] = 0x00;
    sendBuffer[3] = 0x34;

    sendBuffer[4] = 0x00;
    sendBuffer[5] = 0x01;

    uint8_t *crc = modbus_crc(sendBuffer, 6);
    sendBuffer[6] = crc[0]; // CRC校验高字节
    sendBuffer[7] = crc[1]; // CRC校验低字节

    this->write(sendBuffer, sizeof(sendBuffer));
}

uint8_t *Vl53Range::modbus_crc(uint8_t data[], uint16_t count, int offset)
{
    int wCrc = 0x0000FFFF;
    uint8_t *CRC = this->modbus_crc_buffer_;

    for (int i = 0; i < count; i++)
    {
        wCrc ^= ((data[i + offset]) & 0xFF);
        for (int j = 0; j < 8; j++)
        {
            if ((wCrc & 0x00000001) == 1)
            {
                wCrc >>= 1;
                wCrc ^= 0x0000A001; // 异或多项式
            }
            else
            {
                wCrc >>= 1;
            }
        }
    }

    CRC[1] = (uint8_t)((wCrc & 0x0000FF00) >> 8); // CRC低位
    CRC[0] = (uint8_t)(wCrc & 0x000000FF);        // CRC高位

    return CRC;
}