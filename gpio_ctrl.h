#ifndef GPIO_CTRL_H
#define GPIO_CTRL_H

#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"

#define NUM_PINS 8

extern const uint PIN_MAP[NUM_PINS];

typedef enum { MODE_IN, MODE_OUT, MODE_PWM } pin_mode_t;

typedef struct {
    pin_mode_t mode;
    int value; // 0..1 for OUT, 0..100 for PWM
} pin_state_t;

void gpio_ctrl_init();
void gpio_ctrl_apply(int idx);

extern pin_state_t pins[NUM_PINS];

#endif
