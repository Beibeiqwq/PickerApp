#include "dyp_range.hpp"
#include <stdio.h>
#include <stdlib.h>

// #define FRONT_SERIAL_PORT "/dev/ttyCH9344USB8"
// #define FRONT_SERIAL_BAUDRATE 9600    // 串口波特率
#define READ_BUF_SIZE 16        // 读取缓冲区大小

DYPRange::DYPRange(const char* port_name, int baud_rate) :
    CPUart(port_name, baud_rate)
{

}

DYPRange::~DYPRange()
{
    
}

int DYPRange::read_range()
{
    unsigned char read_buffer[READ_BUF_SIZE];
    int read_len;

    for (int i = 0; i < 5; i++)
    {
        read_len = this->read(read_buffer, sizeof(read_buffer)); // 从串口读取数据
        if (read_len > 0)
        {
            break;
        }
    }

    int distance = -1;

    if (read_len > 0)
    {
        // for(int i=0; i+7<read_len; i++) {
        //     if(read_buffer[i] == 0x5A && read_buffer[i+1] == 0x5A) {
        //         int distance =(read_buffer[i+4]<<8) | read_buffer[i+5];
        //         return distance;
        //     }
        // }

        // printf("测距：");
        // for(int i=0;i<read_len;i++) {
        //     printf("0x%02X ", read_buffer[i]);
        // }
        // printf("\n");

        // 深圳电应普科技 DYP-R01
        for (int i = 0; i + 3 < read_len; i++)
        {
            if (read_buffer[i] == 0xFF)
            {
                // 校验和验证
                int sum = (read_buffer[i] + read_buffer[i + 1] + read_buffer[i + 2]) & 0xFF;
                if (sum == read_buffer[i + 3])
                {
                    distance = (read_buffer[i + 1] << 8) | read_buffer[i + 2];
                }
            }
        }
    }
    // else
    // {
    //     printf("未获取到测距数据\n");
    // }

    return distance;
}