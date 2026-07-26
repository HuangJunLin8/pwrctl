/**
 * oled_disp.h -- SSD1306/SSD1315 OLED display driver
 *
 * Ported from OLED_IIC reference project (WS51F6240 / C51), adapted for STM32F030.
 *
 * Provides:
 *   - Frame buffer (OLED_WIDTH * OLED_PAGES bytes)
 *   - Pixel-level drawing API
 *   - Font string rendering (via font.c decoder)
 *
 * Supports:
 *   - SSD1306  (0.42" / 0.69" / 0.96" OLED)
 *   - SSD1315  (register-compatible with SSD1306)
 */

#ifndef OLED_DISP_H
#define OLED_DISP_H

#include <stdint.h>
#include "font.h"

// Display dimensions — adjust these for your specific OLED panel
#define OLED_WIDTH   96
#define OLED_HEIGHT  16
#define OLED_PAGES   ((OLED_HEIGHT + 7) / 8)  // 2 pages for 16-pixel height

// Debug: init step counter — watch in debugger (0=not started, 99=done)
extern volatile int g_oled_init_step;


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
