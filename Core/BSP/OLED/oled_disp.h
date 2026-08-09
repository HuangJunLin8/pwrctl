/**
 * oled_disp.h -- SSD1306 OLED display driver
 *
 * Ported from OLED_IIC reference project (WS51F6240 / C51), adapted for STM32F030.
 *
 * Provides:
 *   - Frame buffer (OLED_WIDTH * OLED_PAGES bytes)
 *   - Pixel-level drawing API
 *   - Font string rendering (via font.c decoder)
 *
 * Supports:
 *   - SSD1306  0.49" 64x32 OLED (register-compatible with SSD1315)
 */

#ifndef OLED_DISP_H
#define OLED_DISP_H

#include <stdint.h>
#include "font.h"

// Display dimensions — adjust these for your specific OLED panel
#define OLED_WIDTH   64
#define OLED_HEIGHT  32
#define OLED_PAGES   (OLED_HEIGHT / 8)   // 4 pages

// 列地址起始偏移: SSD1306 内部 RAM 共 128 列, 不同 64x32 模组的玻璃接法不同:
//   - 接中间 64 列 (RAM 列 32~95) 的模组需要偏移 32 (多数 SSD1315 0.49寸屏)
//   - 接左边 64 列 (RAM 列 0~63) 的模组需要偏移 0
// 若显示内容左右偏移或花屏, 改成 0 试一下。
#define OLED_COL_OFFSET  32


// ------------------------------ Control functions ---------------------------------

// Initialize OLED: hardware reset, send init commands, clear frame buffer
void OLED_Init(void);

// Flush frame buffer to display via I2C
void OLED_Flush(void);

// Clear frame buffer (fill with 0)
void OLED_Clear(void);


// ---------------------------- Basic drawing functions -------------------------------

// Set/clear single pixel
void OLED_SetPixel(uint8_t x, uint8_t y, uint8_t on);

// Draw horizontal line segment (also used by font decoder)
void OLED_DrawHLine(uint8_t x, uint8_t y, uint8_t len, uint8_t on);

// Draw vertical line segment
void OLED_DrawVLine(uint8_t x, uint8_t y, uint8_t len, uint8_t on);

// Draw filled rectangle
void OLED_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t on);

// Draw 1-pixel rectangle frame
void OLED_DrawFrame(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t on);


// ---------------------------- Advanced drawing functions -------------------------------

// Draw arbitrary line (Bresenham algorithm)
void OLED_DrawLine(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t on);

// Draw filled rounded rectangle
void OLED_DrawRoundedBox(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t r, uint8_t on);

// Draw rounded rectangle frame
void OLED_DrawRoundedFrame(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t r, uint8_t on);


// ---------------------------- Text display -------------------------------

// Set current font
void OLED_SetFont(const uint8_t *font_buf);

// Draw ASCII text at (x, y)
void OLED_DrawASCII(uint8_t x, uint8_t y, const char *str);

// Draw UTF8 text at (x, y)
void OLED_DrawUTF8(uint8_t x, uint8_t y, const char *str);

#endif // OLED_DISP_H
