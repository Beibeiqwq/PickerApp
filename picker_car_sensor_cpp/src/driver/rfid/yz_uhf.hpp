#ifndef YZ_UHF_HPP
#define YZ_UHF_HPP

#include <serial/serial.h>
#include <memory>
#include <string>

class YZUhf
{
public:
    YZUhf(const char *port_name, int baud_rate);
    ~YZUhf();

    int read_id(unsigned char *epc_id, unsigned char& rssi);
    unsigned char caculate_checksum(unsigned char *buff_ptr, unsigned char len);
    bool open_serial();

private:
    
    std::unique_ptr<serial::Serial> serial_port_;
    std::string serial_port_name_;
    int baud_rate_;
};

#endif // YZ_UHF_HPP