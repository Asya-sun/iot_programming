#include "gpio_ctrl.h"

// Здесь задаем физические пины. 
const uint PIN_MAP[NUM_PINS] = {6, 7, 8, 9, 10, 11, 12, 13};

pin_state_t pins[NUM_PINS];

void gpio_ctrl_init() {
    for (int i = 0; i < NUM_PINS; i++) {
        pins[i].mode = MODE_IN;
        pins[i].value = 0;
        gpio_ctrl_apply(i);
    }
}

void gpio_ctrl_apply(int idx) {
    uint pin = PIN_MAP[idx];
    
    gpio_init(pin);

    if (pins[idx].mode == MODE_IN) {
        gpio_set_dir(pin, GPIO_IN);
        gpio_pull_up(pin);
    } 
    else if (pins[idx].mode == MODE_OUT) {
        gpio_set_dir(pin, GPIO_OUT);
        gpio_put(pin, pins[idx].value);
    } 
    else if (pins[idx].mode == MODE_PWM) {
        gpio_set_function(pin, GPIO_FUNC_PWM);
        uint slice = pwm_gpio_to_slice_num(pin);
        uint chan = pwm_gpio_to_channel(pin);
        
        pwm_set_wrap(slice, 1000); 
        pwm_set_chan_level(slice, chan, pins[idx].value * 10);
        pwm_set_enabled(slice, true);
    }
}
