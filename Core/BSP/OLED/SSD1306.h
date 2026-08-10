/**
 * SSD1306.h — SSD1306 64x32 OLED 显示抽象层 (基于 u8g2)
 *
 * 提供:
 *   - 与 WS51-OLED oled_disp 一致的标准绘图 API
 *   - 基于 u8g2 软件 I2C + 全帧缓冲, 绘制后需 OLED_Flush() 送屏
 *   - 像素级 / 图形 / 文字绘制接口
 */

#ifndef OLED_U8G2_SSD1306_H
#define OLED_U8G2_SSD1306_H

#include "stdint.h"


// 显示尺寸
#define OLED_WIDTH   64
#define OLED_HEIGHT  32



// ------------------------------ 控制函数 ---------------------------------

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

// 绘制中文文字
void OLED_DrawUTF8(uint8_t x, uint8_t y, const char *str);



// ----------------------------------- 测试调试API --------------------------------------

// 刷屏测试
void OLED_TestFillLine(void);

#endif // OLED_U8G2_SSD1306_H
