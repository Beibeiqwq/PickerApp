#ifndef RFID_MODBUS_HPP
#define RFID_MODBUS_HPP

#include <memory>
#include <serial/serial.h>

class RfidModbus
{
public:
    RfidModbus(const char *port_name, int baud_rate, unsigned char slave_addr = 0x01);
    ~RfidModbus();

public:
    bool open_serial();
    void close_serial();

    /**
     * 读取 RFID 标签 EPC
     * @param epc_id 输出的 EPC 数据
     * @param epc_len 输出 EPC 长度（字节）
     * @return 成功返回 1，失败返回 0
     */
    int read_id(unsigned char *epc_id, unsigned char &epc_len);

private:
    /**
     * 发送 Modbus 读寄存器命令
     * 默认读取图中示例地址：0x004B，数量：0x0007
     */
    bool send_read_cmd(unsigned short reg_addr = 0x004B, unsigned short reg_num = 0x0007);

    /**
     * 解析 Modbus 返回帧
     */
    int parse_epc_frame(const unsigned char *frame, int frame_len, unsigned char *epc_id, unsigned char &epc_len);

    /**
     * Modbus CRC16 计算
     */
    unsigned short calc_crc16(const unsigned char *data, int len);

private:
    std::unique_ptr<serial::Serial> serial_port_;
    const char *serial_port_name_;
    int baud_rate_;
    unsigned char slave_addr_;
};

#endif
