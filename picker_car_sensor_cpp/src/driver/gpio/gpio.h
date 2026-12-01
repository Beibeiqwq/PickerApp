
#ifndef _GPIO_H_
#define _GPIO_H_

#ifdef __cplusplus
extern "C" {
#endif

enum GPIO_PIN_ID
{
    GPIO_PIN_1 = 120,     // CSN  GPIO3_D0  gpiochip3 24
    // GPIO_PIN_2 = 120,  // VCC 5/3.3V
    GPIO_PIN_3 = 493,     // IO00 IO0_0     gpiochip6 0
    GPIO_PIN_4 = 117,     // MISO GPIO3_C5  gpiochip3 21
    GPIO_PIN_5 = 494,     // IO01 IO0_1     gpiochip6 1
    GPIO_PIN_6 = 118,     // MOSI GPIO3_C6  gpiochip3 22
    GPIO_PIN_7 = 503,     // IO12 IO1_2     gpiochip6 10
    GPIO_PIN_8 = 119,     // CLK GPIO3_C7   gpiochip3 23
    GPIO_PIN_9 = 506,     // IO15  IO1_5    gpiochip6 13
    // GPIO_PIN_10 = 120,  // GND
};

int gpio_export(int gpio_id);
int gpio_set_direction_out(int gpio_id);
int gpio_set_direction_in(int gpio_id);
int gpio_set_value_1(int gpio_id);
int gpio_set_value_0(int gpio_id);
int gpio_get_value(int gpio_id);
int gpio_get_value_is_1(int gpio_id);
int gpio_get_value_is_0(int gpio_id);
int gpio_unexport(int gpio_id);

#ifdef __cplusplus
}
#endif/* End of the 'extern "C"' block */

#endif //_GPIO_H_