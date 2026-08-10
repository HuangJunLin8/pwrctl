/**
 * SSD1306.c — SSD1306 64x32 OLED 显示驱动实现
 *
 * 架构:
 *   u8g2 软件 I2C (bit-bang) → 全帧缓冲 (64x32 / 8 = 256 字节)
 *   所有绘制先写入缓冲, OLED_Flush() → u8g2_SendBuffer 送屏
 *
 * 硬件引脚 (GPIOB):
 *   PB5 = OLED_RST (推挽输出, 低有效复位)
 *   PB6 = OLED_SCL (开漏输出)
 *   PB7 = OLED_SDA (开漏输出)
 *
 * 延时: 基于 TIM17 (Prescaler=47, 1MHz 计数), 见 main.c delay_us
 */

#include "i2c.h"
#include "u8g2.h"
#include "main.h"  /* delay_us / TIM17_Delay_Init 声明在 main.h */

// -------------------- 底层: GPIO 与延时回调 --------------------

// 硬件 I2C 字节回调
uint8_t u8x8_byte_hw_i2c(u8x8_t *u8x8,
                            uint8_t msg,
                            uint8_t arg_int,
                            void *arg_ptr)
{
    static uint8_t buffer[128];
    static uint16_t buf_idx;

    uint8_t *data;

    switch(msg)
    {
        case U8X8_MSG_BYTE_SEND:
            data = (uint8_t *)arg_ptr;
            while(arg_int--)
            {
                if(buf_idx < sizeof(buffer))
                {
                    buffer[buf_idx++] = *data;
                }
                data++;
            }
            break;

        case U8X8_MSG_BYTE_INIT:
            break;

        case U8X8_MSG_BYTE_SET_DC:
            break;

        case U8X8_MSG_BYTE_START_TRANSFER:
            buf_idx = 0;
            break;

        case U8X8_MSG_BYTE_END_TRANSFER:
            if(buf_idx)
            {
                HAL_I2C_Master_Transmit(
                    &hi2c1,
                    u8x8_GetI2CAddress(u8x8),
                    buffer,
                    buf_idx,
                    100
                );
            }
            break;

        default:
            return 0;
    }

    return 1;
}


/**
 * u8g2 软件 I2C 底层回调
 * 实现复位脉冲 / I2C 时钟与数据引脚 / 各类延时
 */
uint8_t u8x8_gpio_and_delay(u8x8_t *u8x8,
                             uint8_t msg,
                             uint8_t arg_int,
                             void *arg_ptr)
{
    switch (msg)
    {
        case U8X8_MSG_GPIO_AND_DELAY_INIT:
            /* 启动 TIM17 微秒延时定时器 (需先 MX_TIM17_Init) */
            TIM17_Delay_Init();
            break;

        case U8X8_MSG_DELAY_MILLI:
            HAL_Delay(arg_int);
            break;

        case U8X8_MSG_DELAY_10MICRO:
            delay_us(arg_int * 10);
            break;

        case U8X8_MSG_DELAY_100NANO:
            __NOP();
            break;

        case U8X8_MSG_DELAY_I2C:
            /* I2C bit-bang 延时, 约 100kHz */
            delay_us(arg_int);
            break;

        case U8X8_MSG_GPIO_RESET:
            /* u8g2 初始化时发高-低-高脉冲复位 SSD1306 (RST=PB5, 低有效) */
            HAL_GPIO_WritePin(OLED_RST_GPIO_Port, OLED_RST_Pin, arg_int);
            break;

        default:
            break;
    }
    return 1;
}

// -------------------- u8g2 显示对象 --------------------

static u8g2_t canvasBuffer;

// -------------------- 控制函数 --------------------

/**
 * 初始化 u8g2 并复位屏幕
 *
 * setup 指定 SSD1306 64x32 全帧缓冲, 旋转 180°, 软件 I2C 收发
 */
void OLED_Init(void)
{
    u8g2_Setup_ssd1306_i2c_64x32_1f_f(
        &canvasBuffer,
        U8G2_R2,   /* 屏幕旋转 180°, 若不想旋转改回 U8G2_R0 */
        u8x8_byte_hw_i2c,
        u8x8_gpio_and_delay
    );

    u8g2_InitDisplay(&canvasBuffer);
    u8g2_SetPowerSave(&canvasBuffer, 0);

    u8g2_ClearBuffer(&canvasBuffer);

    u8g2_SetFontMode(&canvasBuffer, 1);
    u8g2_SetFontDirection(&canvasBuffer, 0);
    u8g2_SetFont(&canvasBuffer, u8g2_font_wqi8);
    u8g2_SetFontPosTop(&canvasBuffer);  /* y坐标改为字符顶部，y=0即在屏幕最顶部 */
}

/**
 * 清空显示缓冲 (需再调用 OLED_Flush 才生效)
 */
void OLED_Clear(void)
{
    u8g2_ClearBuffer(&canvasBuffer);
}

/**
 * 将显示缓冲内容刷到屏幕
 */
void OLED_Flush(void)
{
    u8g2_SendBuffer(&canvasBuffer);
}


// ----------------------------------- 基本绘图函数 --------------------------------------

/**
 * 设置/清除单个像素
 *
 * @param x   x 坐标 (0-63)
 * @param y   y 坐标 (0-31)
 * @param on  1=点亮, 0=熄灭
 */
void OLED_SetPixel(uint8_t x, uint8_t y, uint8_t on)
{
    u8g2_SetDrawColor(&canvasBuffer, on);
    u8g2_DrawPixel(&canvasBuffer, x, y);
    u8g2_SetDrawColor(&canvasBuffer, 1);
}


/**
 * 绘制水平线段
 *
 * @param x   起始 x 坐标
 * @param y   起始 y 坐标
 * @param len 像素长度
 * @param on  1=点亮, 0=熄灭
 */
void OLED_DrawHLine(uint8_t x, uint8_t y, uint8_t len, uint8_t on)
{
    u8g2_SetDrawColor(&canvasBuffer, on);
    u8g2_DrawHLine(&canvasBuffer, x, y, len);
    u8g2_SetDrawColor(&canvasBuffer, 1);
}


/**
 * 绘制垂直线段
 *
 * @param x   起始 x 坐标
 * @param y   起始 y 坐标
 * @param len 像素长度
 * @param on  1=点亮, 0=熄灭
 */
void OLED_DrawVLine(uint8_t x, uint8_t y, uint8_t len, uint8_t on)
{
    u8g2_SetDrawColor(&canvasBuffer, on);
    u8g2_DrawVLine(&canvasBuffer, x, y, len);
    u8g2_SetDrawColor(&canvasBuffer, 1);
}


/**
 * 绘制填充矩形区域
 *
 * @param x   左上角 x 坐标
 * @param y   左上角 y 坐标
 * @param w   矩形宽度
 * @param h   矩形高度
 * @param on  1=点亮, 0=熄灭
 */
void OLED_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t on)
{
    u8g2_SetDrawColor(&canvasBuffer, on);
    u8g2_DrawBox(&canvasBuffer, x, y, w, h);
    u8g2_SetDrawColor(&canvasBuffer, 1);
}


/**
 * 绘制矩形边框 (1 像素宽)
 *
 * @param x   左上角 x 坐标
 * @param y   左上角 y 坐标
 * @param w   矩形宽度
 * @param h   矩形高度
 * @param on  1=点亮, 0=熄灭
 */
void OLED_DrawFrame(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t on)
{
    u8g2_SetDrawColor(&canvasBuffer, on);
    u8g2_DrawFrame(&canvasBuffer, x, y, w, h);
    u8g2_SetDrawColor(&canvasBuffer, 1);
}


// ----------------------------------- 高级绘图函数 --------------------------------------

/**
 * 绘制任意角度线段 (Bresenham算法, 由 u8g2 实现)
 *
 * @param x0  起始 x 坐标
 * @param y0  起始 y 坐标
 * @param x1  结束 x 坐标
 * @param y1  结束 y 坐标
 * @param on  1=点亮, 0=熄灭
 */
void OLED_DrawLine(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t on)
{
    u8g2_SetDrawColor(&canvasBuffer, on);
    u8g2_DrawLine(&canvasBuffer, x0, y0, x1, y1);
    u8g2_SetDrawColor(&canvasBuffer, 1);
}


/**
 * 绘制填充圆角矩形
 *
 * @param x   左上角 x 坐标
 * @param y   左上角 y 坐标
 * @param w   矩形宽度
 * @param h   矩形高度
 * @param r   圆角半径
 * @param on  1=点亮, 0=熄灭
 */
void OLED_DrawRoundedBox(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t r, uint8_t on)
{
    u8g2_SetDrawColor(&canvasBuffer, on);
    u8g2_DrawRBox(&canvasBuffer, x, y, w, h, r);
    u8g2_SetDrawColor(&canvasBuffer, 1);
}


/**
 * 绘制圆角矩形框
 *
 * @param x   左上角 x 坐标
 * @param y   左上角 y 坐标
 * @param w   矩形宽度
 * @param h   矩形高度
 * @param r   圆角半径
 * @param on  1=点亮, 0=熄灭
 */
void OLED_DrawRoundedFrame(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t r, uint8_t on)
{
    u8g2_SetDrawColor(&canvasBuffer, on);
    u8g2_DrawRFrame(&canvasBuffer, x, y, w, h, r);
    u8g2_SetDrawColor(&canvasBuffer, 1);
}


// ---------------------- 文字显示 -------------------------


/**
 * 设置 OLED 当前字体
 *
 * @param font_buf u8g2 字体数据指针, 如 u8g2_font_6x10_tf
 */
void OLED_SetFont(const uint8_t *font_buf)
{
    u8g2_SetFont(&canvasBuffer, font_buf);
}


/**
 * 绘制英文字符串
 *
 * @param x    起始 x 坐标
 * @param y    起始 y 坐标
 * @param str  字符串内容
 */
void OLED_DrawASCII(uint8_t x, uint8_t y, const char *str)
{
    u8g2_DrawStr(&canvasBuffer, x, y, str);
}


/**
 * 绘制中文 (UTF-8) 字符串
 *
 * @param x    起始 x 坐标
 * @param y    起始 y 坐标
 * @param str  字符串内容
 */
void OLED_DrawUTF8(uint8_t x, uint8_t y, const char *str)
{
    u8g2_DrawUTF8(&canvasBuffer, x, y, str);
}



// ----------------------------------- 测试调试API --------------------------------------
void OLED_TestFillLine(void) {
    uint8_t x;
    uint8_t y;

    OLED_Flush();

    while(1) {

        // 逐行填充白色
        for(y = 0; y < 32; y++)
        {
            for(x = 0; x < 64; x++)
            {
                OLED_SetPixel(x, y, 1);
            }
            OLED_Flush();
        }

        // 逐行填充黑色
        for(y = 0; y < 32; y++) {
            for(x = 0; x < 64; x++)
            {
                OLED_SetPixel(x, y, 0);
            }
            OLED_Flush();
        }
    }
}