

#include "yz_uhf_left.hpp"
#include "../../picker_car_sensor_node.hpp"

#define YZ_UHF_LEFT_SERIAL_PORT "/dev/ttyCH9344USB16"
#define YZ_UHF_LEFT_SERIAL_BAUDRATE 115200 // 串口波特率

YZUhfLeft::YZUhfLeft(PickerCarSensorNode *pickerCarSensorNode) : pickerCarSensorNode_(pickerCarSensorNode),
                                                           yzUhf_(YZ_UHF_LEFT_SERIAL_PORT, YZ_UHF_LEFT_SERIAL_BAUDRATE)
{
    if (yzUhf_.open_serial())
    {
        // 小车左侧RFID卡
        picker_car_rfid_left_publisher_ = pickerCarSensorNode->create_publisher<std_msgs::msg::String>("/picker_car/rfid_left", 10);
        std::thread(std::bind(&YZUhfLeft::publish_rfid_left_thread, this)).detach();
    }
    else
    {
        printf("小车左RFID模块初始化失败\n");
    }
}

YZUhfLeft::~YZUhfLeft()
{
}

void YZUhfLeft::publish_rfid_left_thread()
{
    rclcpp::Rate rate(5); // 5Hz

    std::string value;
    unsigned char id[50];
    unsigned char rssi = 0;
    char szTmp[3];

    while (rclcpp::ok())
    {
        int id_len = this->yzUhf_.read_id(id, rssi);
        if (id_len > 0)
        {
            value = "";
            for (int i = 0; i < id_len; i++)
            {
                sprintf(szTmp, "%02X", id[i]);
                value += szTmp;
            }

            value += ",";

            // 信号强度
            sprintf(szTmp, "%d", rssi);
            value += szTmp;

            printf("左RFID: %s\n", value.c_str());

            std_msgs::msg::String msg;
            msg.data = value;
            picker_car_rfid_left_publisher_->publish(msg);
        }

        rate.sleep();
    }
}
