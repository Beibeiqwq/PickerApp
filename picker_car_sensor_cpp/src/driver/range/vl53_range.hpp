
#ifndef _VL53_RANGE_H_
#define _VL53_RANGE_H_

// #include "../../../../common/uart/cp_uart.hpp"
#include "../../driver/uart/cp_uart.hpp"

class Vl53Range : public CPUart
{
public:
    Vl53Range(const char* port_name, int baud_rate);
    virtual ~Vl53Range();

    bool is_uart_model() { return (range_model_ == RM_UART); }
    bool is_modbus_model() { return (range_model_ == RM_MODBUS); }
    bool is_iic_model() { return (range_model_ == RM_IIC); }
    
    int read_range(uint8_t deviceNo);

private:

    enum RANGE_MODEL
    {
        RM_UART,    //串口模式
        RM_MODBUS,  //Modbus模式
        RM_IIC      //IIC模式
    };

    void send_modbus_cmd_get_range(uint8_t deviceNo);
    int modbus_read_range(uint8_t deviceNo);
    uint8_t *modbus_crc(uint8_t data[], uint16_t count, int offset = 0);

    RANGE_MODEL range_model_;
    uint8_t modbus_crc_buffer_[2];
};

#endif //_VL53_RANGE_H_