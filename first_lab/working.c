#include <stdint.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/gpio.h"

#define COUNT_BUTTONS 4

// SPI + 74HC595
#define SPI_PORT   spi1
#define PIN_SCK    10    // -> SHCP (SRCLK)  пин 11 на 595
#define PIN_MOSI   11    // -> DS   (SER)    пин 14 на 595
#define PIN_LATCH  2     // -> STCP (RCLK)   пин 12 на 595, дёргаем вручную

// Катоды цифр
#define NUM_D1 4
#define NUM_D2 5
#define NUM_D3 6
#define NUM_D4 7

// Кнопки
#define BTN1 0
#define BTN2 1
#define BTN3 12
#define BTN4 13

const uint8_t BUTTONS[COUNT_BUTTONS] = { BTN1, BTN2, BTN3, BTN4 };
const uint8_t NUMS[COUNT_BUTTONS]    = { NUM_D1, NUM_D2, NUM_D3, NUM_D4 };

const uint8_t DIGIT_MASKS[10] = {
    0b00111111, 0b00000110, 0b01011011, 0b01001111, 0b01100110,
    0b01101101, 0b01111101, 0b00000111, 0b01111111, 0b01101111
};

volatile uint8_t  states[COUNT_BUTTONS]        = { 0, 0, 0, 0 };
volatile uint32_t last_press_ms[COUNT_BUTTONS] = { 0, 0, 0, 0 };

void digits_off(void) {
    for (int i = 0; i < COUNT_BUTTONS; ++i) gpio_put(NUMS[i], 1);
}

void write_register(uint8_t value) {
    gpio_put(PIN_LATCH, 0);
    spi_write_blocking(SPI_PORT, &value, 1);
    gpio_put(PIN_LATCH, 1);
}

void show_digit(int position, uint8_t digit) {
    digits_off();
    write_register(DIGIT_MASKS[digit]);
    gpio_put(NUMS[position], 0);
    sleep_us(2000);
    gpio_put(NUMS[position], 1);
}

void show_screen(void) {
    for (int i = 0; i < COUNT_BUTTONS; ++i) show_digit(i, states[i]);
}

void init_screen(void) {
    spi_init(SPI_PORT, 1000 * 1000);
    spi_set_format(SPI_PORT, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);

    gpio_set_function(PIN_SCK,  GPIO_FUNC_SPI);
    gpio_set_function(PIN_MOSI, GPIO_FUNC_SPI);

    gpio_init(PIN_LATCH);
    gpio_set_dir(PIN_LATCH, GPIO_OUT);
    gpio_put(PIN_LATCH, 0);

    for (int i = 0; i < COUNT_BUTTONS; ++i) {
        gpio_init(NUMS[i]);
        gpio_set_dir(NUMS[i], GPIO_OUT);
    }

    digits_off();
    write_register(0);
}

void button_isr(uint gpio, uint32_t events) {
    uint32_t now = to_ms_since_boot(get_absolute_time());

    for (int i = 0; i < COUNT_BUTTONS; ++i) {
        if (gpio == BUTTONS[i]) {
            if (now - last_press_ms[i] >= 150) {
                last_press_ms[i] = now;
                states[i] = (states[i] + 1) % 10;
            };
            break;
        }
    }
}

void init_buttons(void) {
    for (int i = 0; i < COUNT_BUTTONS; ++i) {
        gpio_init(BUTTONS[i]);
        gpio_set_dir(BUTTONS[i], GPIO_IN);
        gpio_pull_up(BUTTONS[i]);
    }

    gpio_set_irq_enabled_with_callback(
        BUTTONS[0], GPIO_IRQ_EDGE_FALL, true, &button_isr);

    for (int i = 1; i < COUNT_BUTTONS; ++i) {
        gpio_set_irq_enabled(BUTTONS[i], GPIO_IRQ_EDGE_FALL, true);
    }
}

int main(void) {
    init_buttons();
    init_screen();

    while (true) {
        show_screen();
    }
}
