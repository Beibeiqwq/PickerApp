
#ifndef _DYP_RANGE_H_
#define _DYP_RANGE_H_

// #include "../../../../common/uart/cp_uart.hpp"
#include "../../driver/uart/cp_uart.hpp"

class DYPRange : public CPUart
{
public:
    DYPRange(const char* port_name, int baud_rate);
    virtual ~DYPRange();

    int read_range();
};

#endif //_DYP_RANGE_H_