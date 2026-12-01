

#include "yz_uhf_right.hpp"
#include "../../picker_car_sensor_node.hpp"

#define YZ_UHF_RIGHT_SERIAL_PORT "/dev/ttyCH9344USB17"
#define YZ_UHF_RIGHT_SERIAL_BAUDRATE 115200 // 串口波特率

YZUhfRight::YZUhfRight(PickerCarSensorNode *pickerCarSensorNode) : pickerCarSensorNode_(pickerCarSensorNode),
                                                             yzUhf_(YZ_UHF_RIGHT_SERIAL_PORT, YZ_UHF_RIGHT_SERIAL_BAUDRATE)
{
    if (yzUhf_.open_serial())
    {
        // 小车右侧RFID卡
        picker_car_rfid_right_publisher_ = pickerCarSensorNode->create_publisher<std_msgs::msg::String>("/picker_car/rfid_right", 10);
        std::thread(std::bind(&YZUhfRight::publish_rfid_right_thread, this)).detach();
    }
    else
    {
        printf("小车右RFID模块初始化失败\n");
    }
}

YZUhfRight::~YZUhfRight()
{
}

void YZUhfRight::publish_rfid_right_thread()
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

            printf("右RFID: %s\n", value.c_str());

            std_msgs::msg::String msg;
            msg.data = value;
            picker_car_rfid_right_publisher_->publish(msg);
        }

        rate.sleep();
    }
}
