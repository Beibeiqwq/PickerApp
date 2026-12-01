

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include "gpio.h"

int gpio_export(int gpio_id) {
    int fd = 0;

    char buffer[256];
    sprintf(buffer, "/sys/class/gpio/export");

    fd = open(buffer, O_WRONLY);
    if(fd < 0) {
        sprintf(buffer, "open gpio %d export error", gpio_id);
        perror(buffer);
        return 0;
    }

    sprintf(buffer, "%d", gpio_id);
    write(fd, buffer, strlen(buffer));
    close(fd);

    return 1;
}

int gpio_set_direction_out(int gpio_id) {
    int fd = 0;

    char buffer[256];
    sprintf(buffer, "/sys/class/gpio/gpio%d/direction", gpio_id);

    fd = open(buffer, O_WRONLY);
    if(fd < 0) {
        sprintf(buffer, "open gpio %d set direction out error", gpio_id);
        perror(buffer);
        return 0;
    }
    
    strcpy(buffer, "out");
    write(fd, buffer, strlen(buffer));
    close(fd);

    return 1;
}

int gpio_set_direction_in(int gpio_id) {
    int fd = 0;

    char buffer[256];
    sprintf(buffer, "/sys/class/gpio/gpio%d/direction", gpio_id);

    fd = open(buffer, O_WRONLY);
    if(fd < 0) {
        sprintf(buffer, "open gpio %d set direction in error", gpio_id);
        perror(buffer);
        return 0;
    }
    
    strcpy(buffer, "in");
    write(fd, buffer, strlen(buffer));
    close(fd);

    return 1;
}

int gpio_set_value_1(int gpio_id) {
    int fd = 0;

    char buffer[256];
    sprintf(buffer, "/sys/class/gpio/gpio%d/value", gpio_id);

    fd = open(buffer, O_WRONLY);
    if(fd < 0) {
        sprintf(buffer, "open gpio %d set value 1 error", gpio_id);
        perror(buffer);
        return 0;
    }
    
    write(fd, "1", 1);
    close(fd);

    return 1;
}

int gpio_set_value_0(int gpio_id) {
    int fd = 0;

    char buffer[256];
    sprintf(buffer, "/sys/class/gpio/gpio%d/value", gpio_id);

    fd = open(buffer, O_WRONLY);
    if(fd < 0) {
        sprintf(buffer, "open gpio %d set value 0 error", gpio_id);
        perror(buffer);
        return 0;
    }
    
    write(fd, "0", 1);
    close(fd);

    return 1;
}

int gpio_get_value(int gpio_id) {
    int fd = 0;

    char buffer[256];
    sprintf(buffer, "/sys/class/gpio/gpio%d/value", gpio_id);

    fd = open(buffer, O_RDONLY | O_NONBLOCK);
    if(fd < 0) {
        sprintf(buffer, "open gpio %d get value error", gpio_id);
        perror(buffer);
        return 0;
    }
    
    int ret = -1;
    int bytes_read = read(fd, buffer, 2);
    if(bytes_read > 0) {
        ret = buffer[0];
    }
    close(fd);

    return ret;
}

int gpio_get_value_is_1(int gpio_id) {
    int ret = gpio_get_value(gpio_id);
    // printf("get value is: %d\n", ret);
    return (ret == '1');
}

int gpio_get_value_is_0(int gpio_id) {
    int ret = gpio_get_value(gpio_id);
    // printf("get value is: %d\n", ret);
    return (ret == '0');
}

int gpio_unexport(int gpio_id) {
    int fd = 0;

    char buffer[256];
    sprintf(buffer, "/sys/class/gpio/unexport");

    fd = open(buffer, O_WRONLY);
    if(fd < 0) {
        sprintf(buffer, "open gpio %d unexport error", gpio_id);
        perror(buffer);
        return 0;
    }

    sprintf(buffer, "%d", gpio_id);
    write(fd, buffer, strlen(buffer));
    close(fd);

    return 1;
}
