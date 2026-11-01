// #include <stdio.h>
// #include "pico/stdlib.h"


// int main()
// {
//     stdio_init_all();

//     while (true) {
//         printf("Hello, world!\n");
//         sleep_ms(1000);
//     }
// }

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/irq.h"
#include "encoder.pio.h"
#include "oled.h"
#include "gpio_ctrl.h"

#define ENC_SW_PIN 16      // Кнопка энкодера
#define ENC_BASE_PIN 17    // База для PIO (займет 17 и 18)

PIO pio = pio0;
uint sm = 0;
uint8_t fb[1024];

// int current_pin = 0;
// int last_enc = 0;
// uint32_t btn_down_time = 0;
// bool btn_pressed = false;
// bool ui_dirty = true;

volatile int current_pin = 0;
int last_enc = 0;
volatile uint32_t btn_down_time = 0;
volatile bool btn_pressed = false;
volatile bool ui_dirty = true;

void encoder_sw_irq(uint gpio, uint32_t events) {
    if (gpio == ENC_SW_PIN) {
        if (events & GPIO_IRQ_EDGE_FALL) {
            btn_down_time = to_ms_since_boot(get_absolute_time());
            btn_pressed = true;
        } 
        else if (events & GPIO_IRQ_EDGE_RISE) {
            if (btn_pressed) {
                uint32_t duration = to_ms_since_boot(get_absolute_time()) - btn_down_time;
                // if (duration < 500) {
                //     // Короткое нажатие - меняем режим
                //     pins[current_pin].mode = (pins[current_pin].mode + 1) % 3;
                //     if (pins[current_pin].mode == MODE_OUT) pins[current_pin].value = 0;
                //     if (pins[current_pin].mode == MODE_PWM) pins[current_pin].value = 50;
                //     gpio_ctrl_apply(current_pin);
                // }
                if (duration < 500) {
                    // Короткое нажатие - меняем режим
                    pins[current_pin].mode = (pins[current_pin].mode + 1) % 3;
                    
                    // Сбрасываем значение в зависимости от нового режима
                    if (pins[current_pin].mode == MODE_IN) {
                        pins[current_pin].value = 0;   // IN ничего не выдает, всегда 0
                    }
                    else if (pins[current_pin].mode == MODE_OUT) {
                        pins[current_pin].value = 0;   // OUT по умолчанию выключен
                    }
                    else if (pins[current_pin].mode == MODE_PWM) {
                        pins[current_pin].value = 50;  // PWM по умолчанию 50%
                    }
                    
                    gpio_ctrl_apply(current_pin);
                }
                else
                {
                    // Долгое нажатие - меняем выбранный пин
                    current_pin = (current_pin + 1) % NUM_PINS;
                }
                ui_dirty = true;
                btn_pressed = false;
            }
        }
    }
}

void update_ui() {
    memset(fb, 0, sizeof(fb));
    
    char buf[32];
    sprintf(buf, "PIN %d | MODE: %s", PIN_MAP[current_pin],
        pins[current_pin].mode == MODE_IN ? "IN" : 
        pins[current_pin].mode == MODE_OUT ? "OUT" : "PWM");
    oled_write_string(fb, 0, 0, buf);
    
    oled_draw_line(fb, 0, 10, 127, 10, true);

    for (int i = 0; i < NUM_PINS; i++) {
        int x = (i % 2) * 64;
        int y = 16 + (i / 2) * 8;
        
        const char* m = pins[i].mode == MODE_IN ? "IN" : (pins[i].mode == MODE_OUT ? "OUT" : "PWM");
        
        // Читаем реальное состояние пина в режиме IN
        int display_val = pins[i].value;
        if (pins[i].mode == MODE_IN) {
            display_val = gpio_get(PIN_MAP[i]);
        }

        if (pins[i].mode == MODE_PWM) {
            sprintf(buf, "%d:%s %d%%", PIN_MAP[i], m, display_val);
        } else {
            sprintf(buf, "%d:%s %d", PIN_MAP[i], m, display_val);
        }

        if (i == current_pin) {
            for(int dx=0; dx<64; dx++) {
                for(int dy=0; dy<8; dy++) oled_set_pixel(fb, x+dx, y+dy, true);
            }
        }
        
        oled_write_string(fb, x, y, buf);
        
        if (i == current_pin) {
            for(int dx=0; dx<64; dx++) {
                for(int dy=0; dy<8; dy++) {
                    int idx = ((y+dy)/8)*128 + x+dx;
                    fb[idx] ^= (1 << ((y+dy)%8));
                }
            }
        }
    }

    int val = pins[current_pin].value;
    if (pins[current_pin].mode == MODE_OUT) val *= 100;
    if (pins[current_pin].mode == MODE_IN) val = gpio_get(PIN_MAP[current_pin]) * 100;
    
    int bar_w = (val * 120) / 100;
    oled_draw_line(fb, 4, 58, 124, 58, true);
    for (int i = 4; i < 4 + bar_w; i++) {
        oled_draw_line(fb, i, 55, i, 61, true);
    }

    oled_flush_dirty(fb); // <--- ИСПОЛЬЗУЕМ НАШУ DMA-ОТПРАВКУ!
    ui_dirty = false;
}


// void update_ui() {
//     memset(fb, 0, sizeof(fb)); // Очищаем буфер в памяти
    
//     char buf[32];
//     // Верхняя строка
//     sprintf(buf, "PIN %d | MODE: %s", PIN_MAP[current_pin],
//         pins[current_pin].mode == MODE_IN ? "IN" : 
//         pins[current_pin].mode == MODE_OUT ? "OUT" : "PWM");
//     oled_write_string(fb, 0, 0, buf);
    
//     // Линия-разделитель
//     oled_draw_line(fb, 0, 10, 127, 10, true);

//     // Сетка пинов
//     for (int i = 0; i < NUM_PINS; i++) {
//         int x = (i % 2) * 64;
//         // int y = 16 + (i / 2) * 10;
//         int y = 16 + (i / 2) * 8;
        
//         const char* m = pins[i].mode == MODE_IN ? "IN" : (pins[i].mode == MODE_OUT ? "OUT" : "PWM");
        
//         if (pins[i].mode == MODE_PWM) {
//             sprintf(buf, "%d:%s %d%%", PIN_MAP[i], m, pins[i].value); // <--- ИСПРАВЛЕНО
//         } else {
//             sprintf(buf, "%d:%s %d", PIN_MAP[i], m, pins[i].value);   // <--- ИСПРАВЛЕНО
//         }
        
//         // тут лучше вставить, чтобы реальное занчение выводилось
//         // говно пример
//         // Вместо старого:
//         // sprintf(buf, "%d:%s %d", PIN_MAP[i], m, pins[i].value);

//         // // Сделай так:
//         // int display_val = pins[i].value;
//         // if (pins[i].mode == MODE_IN) {
//         //     display_val = gpio_get(PIN_MAP[i]); // Читаем реальный сигнал с пина!
//         // }

//         // if (pins[i].mode == MODE_PWM) {
//         //     sprintf(buf, "%d:%s %d%%", PIN_MAP[i], m, display_val);
//         // } else {
//         //     sprintf(buf, "%d:%s %d", PIN_MAP[i], m, display_val);
//         // }

//         // Выделяем текущий пин инверсией (рисуем фон)
//         if (i == current_pin) {
//             for(int dx=0; dx<64; dx++) {
//                 for(int dy=0; dy<8; dy++) {
//                     oled_set_pixel(fb, x+dx, y+dy, true);
//                 }
//             }
//             // Рисуем текст инвертированно (черным по белому)
//             // В нашем шрифте биты - это пиксели. Нам надо инвертировать вывод.
//             // Простой способ: временно поменять местами 0 и 1 в буфере
//             for(int dx=0; dx<64; dx++) {
//                 for(int dy=0; dy<8; dy++) {
//                     int idx = ((y+dy)/8)*128 + x+dx;
//                     fb[idx] ^= (1 << ((y+dy)%8)); // XOR инвертирует бит
//                 }
//             }
//             // Но текст мы рисуем поверх, поэтому XOR не сработает.
//             // Просто нарисуем текст, он перезапишет фон.
//             // Ой, а фон-то белый. Значит текст должен быть прозрачным.
//             // Проще: нарисуем текст, а потом XOR'ом инвертируем весь блок.
//         }
//         oled_write_string(fb, x, y, buf);
        
//         if (i == current_pin) {
//              // Инвертируем весь блок, включая текст (текст станет черным на белом)
//              for(int dx=0; dx<64; dx++) {
//                 for(int dy=0; dy<8; dy++) {
//                     int idx = ((y+dy)/8)*128 + x+dx;
//                     fb[idx] ^= (1 << ((y+dy)%8));
//                 }
//             }
//         }
//     }

//     // Прогресс-бар для выбранного пина
//     int val = pins[current_pin].value;
//     if (pins[current_pin].mode == MODE_OUT) val *= 100;
//     int bar_w = (val * 120) / 100;
//     oled_draw_line(fb, 4, 58, 124, 58, true);
//     for (int i = 4; i < 4 + bar_w; i++) {
//         oled_draw_line(fb, i, 55, i, 61, true);
//     }

//     // oled_render_full(fb); // Пока шлем весь буфер (1024 байта)
//     oled_flush_dirty(fb);
//     ui_dirty = false;
// }

int main() {
    stdio_init_all();
    sleep_ms(1000);

    // 1. I2C + OLED
    oled_init();
    oled_clear();

    // 2. GPIO
    gpio_ctrl_init();

    // 3. Энкодер
    uint offset = pio_add_program(pio, &quadrature_encoder_program);
    quadrature_encoder_program_init(pio, sm, ENC_BASE_PIN, 0);
    last_enc = quadrature_encoder_get_count(pio, sm);

    // Кнопка
    gpio_init(ENC_SW_PIN);
    gpio_set_dir(ENC_SW_PIN, GPIO_IN);
    gpio_pull_up(ENC_SW_PIN);
    gpio_set_irq_enabled_with_callback(ENC_SW_PIN, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true, &encoder_sw_irq);

    update_ui();

    while (1) {
        // Читаем энкодер
        int new_enc = quadrature_encoder_get_count(pio, sm);
        int delta = new_enc - last_enc;
        
        // if (delta != 0) {
        //     last_enc = new_enc;
            
        //     // Меняем значение текущего пина
        //     if (pins[current_pin].mode == MODE_OUT) {
        //         if (delta > 0) pins[current_pin].value = 1;
        //         else pins[current_pin].value = 0;
        //     } 
        //     else if (pins[current_pin].mode == MODE_PWM) {
        //         pins[current_pin].value += delta;
        //         if (pins[current_pin].value > 100) pins[current_pin].value = 100;
        //         if (pins[current_pin].value < 0) pins[current_pin].value = 0;
        //     }
            
        //     gpio_ctrl_apply(current_pin);
        //     ui_dirty = true;
        // }
        if (delta != 0) {
            last_enc = new_enc;
            
            // Меняем значение текущего пина (только если это не IN)
            if (pins[current_pin].mode == MODE_OUT) {
                if (delta > 0) pins[current_pin].value = 1;
                else pins[current_pin].value = 0;
                gpio_ctrl_apply(current_pin);
                ui_dirty = true;
            } 
            else if (pins[current_pin].mode == MODE_PWM) {
                pins[current_pin].value += delta;
                if (pins[current_pin].value > 100) pins[current_pin].value = 100;
                if (pins[current_pin].value < 0) pins[current_pin].value = 0;
                gpio_ctrl_apply(current_pin);
                ui_dirty = true;
            }
            // Если MODE_IN, мы просто ничего не делаем при вращении энкодера
        }

        // Если состояние изменилось - перерисовываем экран
        if (ui_dirty) {
            update_ui();
        }

        sleep_ms(10);
    }
}