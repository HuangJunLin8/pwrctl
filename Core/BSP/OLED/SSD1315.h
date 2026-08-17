/**
 * oled_disp.h -- SSD1306/SSD1315 OLED display driver
 *
 * Provides:
 *   - Frame buffer (OLED_WIDTH * OLED_PAGES bytes)
 *   - Pixel-level drawing API
 *   - Font string rendering (via font.c decoder)
 *
 * Supports:
 *   - 0.42 OLED (SSD1306、SSD1315)
 */

#ifndef OLED_DISP_H
#define OLED_DISP_H

#include <stdint.h>
#include "font.h"

// Display dimensions — adjust these for your specific OLED panel
#define OLED_WIDTH   64
#define OLED_HEIGHT  32
#define OLED_PAGES   (OLED_HEIGHT / 8)   // 4 pages


// ------------------------------ Control functions ---------------------------------

// 初始化
void OLED_Init(void);

// 刷屏
void OLED_Flush(void);

// 清屏
void OLED_Clear(void);


// ---------------------------- 基本绘图函数 -------------------------------

// 绘制单像素
void OLED_SetPixel(uint8_t x, uint8_t y, uint8_t on);

// 绘制水平线
void OLED_DrawHLine(uint8_t x, uint8_t y, uint8_t len, uint8_t on);

// 绘制垂直线段
void OLED_DrawVLine(uint8_t x, uint8_t y, uint8_t len, uint8_t on);

// 绘制填充矩形
void OLED_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t on);

// 绘制一像素矩形框
void OLED_DrawFrame(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t on);


// ---------------------------- 高级绘图函数 -------------------------------

// 绘制任意角度线段 (Bresenham)
void OLED_DrawLine(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t on);

// 绘制填充圆角矩形
void OLED_DrawRoundedBox(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t r, uint8_t on);

// 绘制圆角矩形框
void OLED_DrawRoundedFrame(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t r, uint8_t on);

// 设置全局字体
void OLED_SetFont(const uint8_t *font_buf);

// 绘制英文文字
void OLED_DrawASCII(uint8_t x, uint8_t y, const char *str);

// 获取当前字体字符串宽度 (像素)
uint8_t OLED_GetStrWidth(const char *str);

// 绘制中文文字
void OLED_DrawUTF8(uint8_t x, uint8_t y, const char *str);




// ---------------------------- 字符处理显示 ----------------------------

// 绘制自适应3位数小数 (x.xx/xx.x)
void Draw3Float(uint8_t x,uint8_t y,float value);

// 显示无符号整数 (0~999, 去掉前导零)
void DrawUInt(uint8_t x, uint8_t y, uint16_t val);


// ---------------------------- 测试调试API ----------------------------

// 刷屏测试
void OLED_TestFillLine(void);

#endif // OLED_DISP_H
