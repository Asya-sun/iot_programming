#ifndef __OLED_H__
#define __OLED_H__

#include <stdint.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

#define OLED_W 128
#define OLED_H 64
#define OLED_PAGES 8

// Структура для "грязного" прямоугольника (пригодится для DMA и dirty rects)
struct render_area {
    uint8_t start_col;
    uint8_t end_col;
    uint8_t start_page;
    uint8_t end_page;
    int buflen;
};

void oled_init();
void oled_init_dma(); 
void oled_clear();
void oled_render_area(uint8_t *buf, struct render_area *area);
void oled_render_full(uint8_t *buf);
void oled_fill_area_buflen(struct render_area *area);

// Графика
void oled_set_pixel(uint8_t *buf, int x, int y, bool on);
void oled_draw_line(uint8_t *buf, int x0, int y0, int x1, int y1, bool on);
void oled_write_char(uint8_t *buf, int16_t x, int16_t y, char ch);
void oled_write_string(uint8_t *buf, int16_t x, int16_t y, const char *str);

void oled_flush_dirty(uint8_t *fb);

#endif      /* __OLED_H__ */