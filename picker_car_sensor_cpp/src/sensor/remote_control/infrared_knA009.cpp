#include "infrared_knA009.hpp"
#include "../../picker_car_sensor_node.hpp"
#include "../../../../common/picker_car_define.h"
#include <serial/serial.h>
#include <thread>
#include <chrono>

#define INFRARED_KNA009_SERIAL_PORT "/dev/ttyCH9344USB5"
#define INFRARED_KNA009_SERIAL_BAUDRATE 9600

InfraredKnA009::InfraredKnA009(PickerCarSensorNode *pickerCarSensorNode) : 
    pickerCarSensorNode_(pickerCarSensorNode),
    serial_port_(nullptr)
{
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][Remote] 开始初始化红外遥控模块...");
    
    if (open_serial())
    {
        picker_car_remote_control_publisher_ = pickerCarSensorNode->create_publisher<std_msgs::msg::UInt8>("/picker_car/remote_control", 10);
        std::thread(std::bind(&InfraredKnA009::publish_remote_control_thread, this)).detach();
        
        RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][Remote] 红外遥控模块初始化完成...");
    }
    else
    {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "小车遥控模块初始化失败");
    }
}

InfraredKnA009::~InfraredKnA009()
{
    if (serial_port_) {
        serial_port_->close();
    }
}

bool InfraredKnA009::open_serial()
{
    try {
        serial_port_ = std::make_unique<serial::Serial>(
            INFRARED_KNA009_SERIAL_PORT,
            INFRARED_KNA009_SERIAL_BAUDRATE,
            serial::Timeout::simpleTimeout(1000)
        );
        
        if (serial_port_->isOpen()) {
            //RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "成功打开红外遥控串口: %s", INFRARED_KNA009_SERIAL_PORT);
            return true;
        } else {
            RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "红外遥控串口打开失败");
            return false;
        }
    } catch (const std::exception& e) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "红外遥控串口异常: %s", e.what());
        return false;
    }
}

void InfraredKnA009::publish_remote_control_thread()
{
    rclcpp::Rate rate(100); // 100Hz

    unsigned int code = 0;
    while (rclcpp::ok())
    {
        if (this->read_code(&code))
        {
            unsigned char value = PICKER_CAR_REMOTE_CONTROL_KEY_UNKNOW;
            switch (code)
            {
            case 0x00BF00FF: // 电源按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_POWER;
                break;
            case 0x00BF02FD: // MENU按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_MENU;
                break;
            case 0x00BF04FB: //+按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_PLUS;
                break;
            case 0x00BF05FA: // 向上按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_UP;
                break;
            case 0x00BF06F9: // 返回按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_RETURN;
                break;
            case 0x00BF08F7: // 向左按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_LEFT;
                break;
            case 0x00BF09F6: // OK按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_OK;
                break;
            case 0x00BF0AF5: // 向右按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_RIGHT;
                break;
            case 0x00BF0CF3: //-按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_MINUS;
                break;
            case 0x00BF0DF2: // 向下按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_DOWN;
                break;
            case 0x00BF0EF1: // 0按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_0;
                break;
            case 0x00BF10EF: // 1按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_1;
                break;
            case 0x00BF11EE: // 2按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_2;
                break;
            case 0x00BF12ED: // 3按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_3;
                break;
            case 0x00BF14EB: // 4按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_4;
                break;
            case 0x00BF15EA: // 5按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_5;
                break;
            case 0x00BF16E9: // 6按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_6;
                break;
            case 0x00BF18E7: // 7按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_7;
                break;
            case 0x00BF19E6: // 8按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_8;
                break;
            case 0x00BF1AE5: // 9按键
                value = PICKER_CAR_REMOTE_CONTROL_KEY_9;
                break;
            }

            if (value != PICKER_CAR_REMOTE_CONTROL_KEY_UNKNOW)
            {
                std_msgs::msg::UInt8 remote_control_value;
                remote_control_value.data = value;
                picker_car_remote_control_publisher_->publish(remote_control_value);
                
                RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "红外遥控按键: 0x%08X -> %d", code, value);
            }
        }

        rate.sleep();
    }
}

int InfraredKnA009::read_code(uint32_t *code)
{
    if (!serial_port_ || !serial_port_->isOpen()) {
        return 0;
    }
    
    uint8_t buffer[8];
    int result = 0;

    *code = 0;

    int bytes_read = serial_port_->read(buffer, sizeof(buffer)); // 从串口读取数据
    
    if (bytes_read >= 7 && buffer[0] == 0xE8 && buffer[1] == 0xDA && buffer[2] == 0x04)
    {
        *code = (buffer[3] << 24) | (buffer[4] << 16) | (buffer[5] << 8) | buffer[6];

        result = 1;
        
        RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), "红外原始数据: %02X %02X %02X %02X %02X %02X %02X", 
                    buffer[0], buffer[1], buffer[2], buffer[3], buffer[4], buffer[5], buffer[6]);
    }
    
    return result;
}