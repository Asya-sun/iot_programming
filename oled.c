#include "oled.h"
#include "ssd1306_font.h"
#include <string.h>
#include <stdlib.h>
#include "hardware/dma.h"
#include "hardware/regs/i2c.h"

#define I2C_PORT i2c0
#define I2C_SDA 4
#define I2C_SCL 5
#define I2C_ADDR 0x3C

// В oled.c
static uint8_t old_fb[1024]; // Копия предыдущего кадра
int dma_chan;

// // Вызывается после отрисовки нового кадра в fb
// void oled_flush_dirty(uint8_t *fb) {
//     int min_x = 128, max_x = 0, min_y = 64, max_y = 0;
    
//     // Ищем, где изменились пиксели
//     for (int y = 0; y < 64; y++) {
//         for (int x = 0; x < 128; x++) {
//             int idx = (y / 8) * 128 + x;
//             int bit = y % 8;
//             uint8_t mask = 1 << bit;
            
//             if ((fb[idx] & mask) != (old_fb[idx] & mask)) {
//                 if (x < min_x) min_x = x;
//                 if (x > max_x) max_x = x;
//                 if (y < min_y) min_y = y;
//                 if (y > max_y) max_y = y;
//             }
//         }
//     }
    
//     if (min_x > max_x) return; // Ничего не изменилось
    
//     // Вычисляем область и отправляем её
//     struct render_area area;
//     area.start_col = min_x;
//     area.end_col = max_x;
//     area.start_page = min_y / 8;
//     area.end_page = max_y / 8;
//     oled_fill_area_buflen(&area);
    
//     oled_render_area(fb, &area);
    
//     // // Сохраняем новый кадр как старый
//     // memcpy(old_fb, fb, sizeof(old_fb));
//     memcpy(old_fb, fb, 1024);
// }


void oled_flush_dirty(uint8_t *fb) {
    int min_x = 128, max_x = 0, min_y = 64, max_y = 0;
    
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 128; x++) {
            int idx = (y / 8) * 128 + x;
            uint8_t mask = 1 << (y % 8);
            
            if ((fb[idx] & mask) != (old_fb[idx] & mask)) {
                if (x < min_x) min_x = x;
                if (x > max_x) max_x = x;
                if (y < min_y) min_y = y;
                if (y > max_y) max_y = y;
            }
        }
    }
    
    if (min_x > max_x) return; // Ничего не изменилось
    
    struct render_area area;
    area.start_col = min_x;
    area.end_col = max_x;
    area.start_page = min_y / 8;
    area.end_page = max_y / 8;
    oled_fill_area_buflen(&area);
    
    oled_render_area(fb, &area);
    memcpy(old_fb, fb, 1024); // Запоминаем, что теперь на экране
}

void oled_send_cmd_list(uint8_t *buf, int num) {
    uint8_t temp_buf[64]; // 1 control + up to 63 cmds
    if (num > 63) num = 63; // safety
    temp_buf[0] = 0x00; // 0x00 = all following bytes are commands
    memcpy(temp_buf + 1, buf, num);
    i2c_write_blocking(I2C_PORT, I2C_ADDR, temp_buf, num + 1, false);
}

void oled_init_dma() {
    dma_chan = dma_claim_unused_channel(true);
}

void oled_send_buf(uint8_t buf[], int buflen) {
    // 0x40 = all following bytes are data
    // We use static buffer to avoid malloc overhead in tight loops
    static uint8_t temp_buf[1025]; 
    temp_buf[0] = 0x40;
    memcpy(temp_buf + 1, buf, buflen);
    i2c_write_blocking(I2C_PORT, I2C_ADDR, temp_buf, buflen + 1, false);
}

void oled_send_buf_dma(uint8_t *data, size_t len) {
    if (len == 0) return;
    
    // 1. Отправляем байт управления (0x40), но НЕ закрываем шину (nostop = true)
    uint8_t ctrl = 0x40;
    i2c_write_blocking(I2C_PORT, I2C_ADDR, &ctrl, 1, true);

    // 2. Настраиваем DMA для отправки всех байт КРОМЕ последнего
    if (len > 1) {
        dma_channel_config c = dma_channel_get_default_config(dma_chan);
        channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
        channel_config_set_read_increment(&c, true);
        channel_config_set_write_increment(&c, false);
        channel_config_set_dreq(&c, i2c_get_dreq(I2C_PORT, true));

        dma_channel_configure(
            dma_chan, &c,
            &i2c_get_hw(I2C_PORT)->data_cmd, // Куда писать
            data,                            // Откуда читать
            len - 1,                         // Сколько байт
            true                             // Запустить сразу
        );
        
        // Ждём завершения DMA
        dma_channel_wait_for_finish_blocking(dma_chan);
        
        // ПРОВЕРКА НА ОШИБКУ: если I2C подавился, выходим, чтобы не висеть
        if (i2c_get_hw(I2C_PORT)->status & I2C_IC_STATUS_TX_ABRT_BITS) {
            i2c_get_hw(I2C_PORT)->clr_tx_abrt = 1; // Сбрасываем ошибку
            return;
        }
    }

    // 3. Последний байт отправляем вручную с флагом STOP
    while (!(i2c_get_hw(I2C_PORT)->status & I2C_IC_STATUS_TFNF_BITS)) tight_loop_contents();
    i2c_get_hw(I2C_PORT)->data_cmd = data[len - 1] | I2C_IC_DATA_CMD_STOP_BITS;

    // 4. Ждём завершения транзакции
    while (i2c_get_hw(I2C_PORT)->status & I2C_IC_STATUS_MST_ACTIVITY_BITS) tight_loop_contents();
}

// // Отправка данных через DMA (с ручной отправкой STOP на последнем байте)
// void oled_send_buf_dma(uint8_t *data, size_t len) {
//     if (len == 0) return;
    
//     i2c_hw_t *i2c_hw = i2c_get_hw(I2C_PORT);

//     // 1. Отправляем START + Адрес + Байт управления (0x40 = данные)
//     i2c_hw->enable = 0;
//     i2c_hw->tar = I2C_ADDR;
//     i2c_hw->enable = 1;

//     while (!(i2c_hw->status & I2C_IC_STATUS_TFNF_BITS)) tight_loop_contents();
//     i2c_hw->data_cmd = I2C_IC_DATA_CMD_RESTART_BITS; // START
//     i2c_hw->data_cmd = (I2C_ADDR << 1) | 0;          // Адрес + WRITE
    
//     while (!(i2c_hw->status & I2C_IC_STATUS_TFNF_BITS)) tight_loop_contents();
//     i2c_hw->data_cmd = 0x40; // Control byte (следующие байты - данные)

//     // 2. Настраиваем DMA для отправки всех байт КРОМЕ последнего
//     if (len > 1) {
//         dma_channel_config c = dma_channel_get_default_config(dma_chan);
//         channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
//         channel_config_set_read_increment(&c, true);
//         channel_config_set_write_increment(&c, false);
//         channel_config_set_dreq(&c, i2c_get_dreq(I2C_PORT, true));

//         dma_channel_configure(
//             dma_chan, &c,
//             &i2c_hw->data_cmd, // Куда писать
//             data,              // Откуда читать
//             len - 1,           // Сколько байт (len - 1)
//             true               // Старт
//         );

//         // Ждём завершения DMA
//         dma_channel_wait_for_finish_blocking(dma_chan);
//     }

//     // 3. Последний байт отправляем вручную с флагом STOP
//     while (!(i2c_hw->status & I2C_IC_STATUS_TFNF_BITS)) tight_loop_contents();
//     i2c_hw->data_cmd = data[len - 1] | I2C_IC_DATA_CMD_STOP_BITS;

//     // 4. Ждём, пока I2C закончит передачу
//     while (i2c_hw->status & I2C_IC_STATUS_MST_ACTIVITY_BITS) tight_loop_contents();
// }

void oled_init() {
    i2c_init(I2C_PORT, 400 * 1000);
    gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA);
    gpio_pull_up(I2C_SCL);

    uint8_t cmds[] = {
        0xAE, // Display OFF
        0x20, 0x00, // Horizontal addressing mode
        0x40, // Start line 0
        0xA1, // Segment remap
        0xA8, 0x3F, // Multiplex ratio 64
        0xC8, // COM scan direction
        0xD3, 0x00, // Display offset
        0xD5, 0x80, // Clock div
        0xD9, 0xF1, // Pre-charge
        0xDA, 0x12, // COM pins
        0xDB, 0x40, // VCOMH
        0x81, 0xCF, // Contrast
        0xA4, // Entire display ON
        0xA6, // Normal display
        0x8D, 0x14, // Charge pump ON (CRUCIAL)
        0xAF  // Display ON
    };
    oled_send_cmd_list(cmds, sizeof(cmds));

    oled_init_dma(); // Инициализируем DMA
    memset(old_fb, 0, 1024); 
    memset(old_fb, 0, 1024); // Сбрасываем старый буфер
}

void oled_fill_area_buflen(struct render_area *area) {
    area->buflen = (area->end_col - area->start_col + 1) * (area->end_page - area->start_page + 1);
}

// void oled_render_area(uint8_t *buf, struct render_area *area) {
//     uint8_t cmds[] = {
//         0x21, area->start_col, area->end_col,
//         0x22, area->start_page, area->end_page
//     };
//     oled_send_cmd_list(cmds, sizeof(cmds));
//     oled_send_buf(buf, area->buflen);
// }

void oled_render_area(uint8_t *fb, struct render_area *area) {
    // 1. Отправляем команды, задающие окно
    uint8_t cmds[] = {
        0x21, area->start_col, area->end_col,
        0x22, area->start_page, area->end_page
    };
    oled_send_cmd_list(cmds, sizeof(cmds));

    // // 2. Собираем нужные байты в правильном порядке
    // static uint8_t temp_buf[1025]; 
    // temp_buf[0] = 0x40; // Байт данных
    // int idx = 1;
    
    // // Идём по страницам (y) и столбцам (x) нашего прямоугольника
    // for (int p = area->start_page; p <= area->end_page; p++) {
    //     for (int c = area->start_col; c <= area->end_col; c++) {
    //         temp_buf[idx++] = fb[p * 128 + c];
    //     }
    // }

    // // 3. Отправляем
    // i2c_write_blocking(I2C_PORT, I2C_ADDR, temp_buf, idx, false);

       // Собираем данные для этого окна
    static uint8_t temp_buf[1025];
    int idx = 0;
    for (int p = area->start_page; p <= area->end_page; p++) {
        for (int c = area->start_col; c <= area->end_col; c++) {
            temp_buf[idx++] = fb[p * 128 + c];
        }
    }
    
    // Отправляем через DMA!
    oled_send_buf_dma(temp_buf, idx);
}

void oled_render_full(uint8_t *buf) {
    struct render_area area = {0, 127, 0, 7, 1024};
    oled_render_area(buf, &area);
    memcpy(old_fb, buf, 1024);
}

void oled_clear() {
    uint8_t buf[1024];
    memset(buf, 0, 1024);
    oled_render_full(buf);
}

void oled_set_pixel(uint8_t *buf, int x, int y, bool on) {
    if (x < 0 || x >= 128 || y < 0 || y >= 64) return;
    int idx = (y / 8) * 128 + x;
    if (on) buf[idx] |= (1 << (y % 8));
    else    buf[idx] &= ~(1 << (y % 8));
}

void oled_draw_line(uint8_t *buf, int x0, int y0, int x1, int y1, bool on) {
    int dx = abs(x1-x0), sx = x0<x1 ? 1 : -1;
    int dy = -abs(y1-y0), sy = y0<y1 ? 1 : -1;
    int err = dx+dy, e2;
    while (1) {
        oled_set_pixel(buf, x0, y0, on);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2*err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static int get_font_idx(char ch) {
    if (ch >= 'A' && ch <= 'Z') return ch - 'A' + 1;
    if (ch >= '0' && ch <= '9') return ch - '0' + 27;
    return 0; // space
}

void oled_write_char(uint8_t *buf, int16_t x, int16_t y, char ch) {
    if (x > 120 || y > 56) return;
    y = y / 8; // Force to page boundary
    if (ch >= 'a' && ch <= 'z') ch -= 32; // to Upper
    int idx = get_font_idx(ch);
    int fb_idx = y * 128 + x;
    for (int i = 0; i < 8; i++) {
        buf[fb_idx++] = font[idx * 8 + i];
    }
}

void oled_write_string(uint8_t *buf, int16_t x, int16_t y, const char *str) {
    while (*str) {
        oled_write_char(buf, x, y, *str++);
        x += 8;
    }
}
