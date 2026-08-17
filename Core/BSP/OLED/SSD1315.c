/**
 * oled_disp.c -- SSD1315 OLED 64x32 OLED 显示驱动实现
 *
 * 架构:
 *   软件 I2C (bit-bang) → 全帧缓冲 (64x32 / 8 = 256 字节)
 *   所有绘制先写入缓冲, OLED_Flush() 送屏
 *
 * 硬件引脚 (GPIOB):
 *   PB5 = OLED_RST (推挽输出, 低有效复位)
 *   PB6 = OLED_SCL (开漏输出)
 *   PB7 = OLED_SDA (开漏输出)
 *
 * 延时: 基于 TIM17 (Prescaler=47, 1MHz 计数), 见 main.c delay_us
 */

#include "SSD1315.h"
#include "OLED_i2c.h"
#include "main.h"

// -------------------- Frame buffer --------------------

// OLED 缓冲区
static uint8_t g_oled_fb[OLED_WIDTH * OLED_PAGES];

// 全局字体句柄
static font_t g_font;

// -------------------- Internal helpers --------------------

/**
 * Send a single-byte command to SSD1306/SSD1315
 *
 * Control byte = 0x00 tells the controller the following bytes are commands.
 */
static void oled_write_cmd(uint8_t cmd)
{
    OLED_I2C_Send(OLED_I2C_ADDR, OLED_CTRL_CMD, &cmd, 1);
}


/**
 * Hardware reset the OLED via RST pin (PB5)
 *
 * Sequence: RST low (10ms) -> RST high (10ms) -> ready
 */
static void oled_hardware_reset(void)
{
    // Pull RST low
    HAL_GPIO_WritePin(OLED_RST_GPIO_Port, OLED_RST_Pin, GPIO_PIN_RESET);
    HAL_Delay(10);

    // Release RST high
    HAL_GPIO_WritePin(OLED_RST_GPIO_Port, OLED_RST_Pin, GPIO_PIN_SET);
    HAL_Delay(10);
}


// -------------------- 控制函数 --------------------

/**
 * 初始化 OLED 并复位屏幕
 *
 * setup 指定 SSD1306 64x32 全帧缓冲, 旋转 180°, 软件 I2C 收发
 */
void OLED_Init(void)
{

    // 硬件复位
    oled_hardware_reset();

    // 关闭显示
    oled_write_cmd(0xAE);

    // 设置显示时钟分频和振荡频率
    oled_write_cmd(0xD5);
    oled_write_cmd(0x80);

    // SSD1315 0.49寸 64×32 OLED
    // 设置复用率，32行COM输出
    oled_write_cmd(0xA8);
    oled_write_cmd(0x1F);

    // 设置显示偏移
    oled_write_cmd(0xD3);
    oled_write_cmd(0x00);

    // 设置起始显示行
    oled_write_cmd(0x40);

    // 开启电荷泵
    // 3.3V供电时需要开启
    oled_write_cmd(0x8D);
    oled_write_cmd(0x14);

    // 设置寻址模式
    // 0x02: Page Addressing Mode（页寻址）
    // 必须与下方 OLED_Flush 的逐页写列地址方式一致；
    // SSD1315 对寻址模式执行严格，若用水平模式(0x00)接收页定位命令会花屏
    oled_write_cmd(0x20);
    oled_write_cmd(0x02);

    // 设置列地址映射
    // A0: 不镜像 (原 A1 左右镜像, 取反后配合 C0 实现 180° 旋转)
    oled_write_cmd(0xA0);

    // 设置COM扫描方向
    // C0: 正常扫描 (原 C8 上下翻转, 取反后配合 A0 实现 180° 旋转)
    oled_write_cmd(0xC0);

    // 设置COM引脚硬件配置
    oled_write_cmd(0xDA);
    oled_write_cmd(0x12);

    // 设置显示对比度
    // 数值越大亮度越高
    oled_write_cmd(0x81);
    oled_write_cmd(0xCF);

    // 设置预充电周期
    oled_write_cmd(0xD9);
    oled_write_cmd(0x22);

    // 设置VCOMH电压等级
    oled_write_cmd(0xDB);
    oled_write_cmd(0x00);

    // 关闭滚动功能
    oled_write_cmd(0x2E);

    // 显示内容跟随显存RAM
    // 不使用全亮模式
    oled_write_cmd(0xA4);

    // 正常显示
    // 不反色
    oled_write_cmd(0xA6);

    // 开启显示
    oled_write_cmd(0xAF);

    // 清空显存缓冲区
    // SSD1315 64×32:
    // 64列 × 4页 = 256字节 (i不能用 uint8 否则溢出)
    uint32_t i;
    for(i = 0; i < sizeof(g_oled_fb); i++)
    {
        g_oled_fb[i] = 0x00;
    }

    // 初始化默认字体
    Font_Init(&g_font);
    Font_SetType(&g_font, FONT_DSDigital16B);
}


/**
 *
 * 清空显示缓冲 (需再调用 OLED_Flush 才生效)
 */
void OLED_Clear(void)
{
    uint32_t i;
    for (i = 0; i < sizeof(g_oled_fb); i++) {
        g_oled_fb[i] = 0x00;
    }
}


/**
 * 将显示缓冲内容刷到屏幕
 */
void OLED_Flush(void)
{
    uint8_t page;

    for(page = 0; page < OLED_PAGES; page++)
    {
        // 设置页地址
        oled_write_cmd(0xB0 | page);


        // SSD1315 64x32内部RAM偏移32列
        // Column = 32

        oled_write_cmd(0x00 | (32 & 0x0F));   // 低4位
        oled_write_cmd(0x10 | (32 >> 4));    // 高4位


        // 发送一页64字节数据
        OLED_I2C_Send(
            OLED_I2C_ADDR,
            OLED_CTRL_DATA,
            &g_oled_fb[page * OLED_WIDTH],
            OLED_WIDTH
        );
    }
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
    uint16_t idx;
    uint8_t  bp;

    if (x >= OLED_WIDTH || y >= OLED_HEIGHT)
        return;

    idx = (uint16_t)((y >> 3) * OLED_WIDTH) + x;
    bp = y & 0x07;

    if (on) {
        g_oled_fb[idx] |= (uint8_t)(1 << bp);
    } else {
        g_oled_fb[idx] &= (uint8_t)(~(1 << bp));
    }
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
    uint8_t i;
    for (i = 0; i < len; i++) {
        OLED_SetPixel((uint8_t)(x + i), y, on);
    }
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
    uint8_t i;
    for (i = 0; i < len; i++)
    {
        OLED_SetPixel(x, (uint8_t)(y + i), on);
    }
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
    uint8_t row;
    for (row = 0; row < h; row++)
    {
        OLED_DrawHLine(x, (uint8_t)(y + row), w, on);
    }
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
    if (w == 0 || h == 0)
        return;

    // Top + bottom edges
    OLED_DrawHLine(x, y, w, on);
    OLED_DrawHLine(x, (uint8_t)(y + h - 1), w, on);

    // Left + right edges
    OLED_DrawVLine(x, y, h, on);
    OLED_DrawVLine((uint8_t)(x + w - 1), y, h, on);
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
    int16_t dx, dy, sx, sy, err, e2;

    dx = (x1 > x0) ? (int16_t)(x1 - x0) : (int16_t)(x0 - x1);
    dy = -((y1 > y0) ? (int16_t)(y1 - y0) : (int16_t)(y0 - y1));

    sx = (x0 < x1) ? 1 : -1;
    sy = (y0 < y1) ? 1 : -1;

    err = dx + dy;

    while (1)
    {
        OLED_SetPixel(x0, y0, on);

        if (x0 == x1 && y0 == y1)
            break;

        e2 = 2 * err;

        if (e2 >= dy) {
            err += dy;
            x0 = (uint8_t)(x0 + sx);
        }

        if (e2 <= dx) {
            err += dx;
            y0 = (uint8_t)(y0 + sy);
        }
    }
}


// 绘制填充四个圆角
static void OLED_DrawCornerFill(uint8_t cx, uint8_t cy, uint8_t r, uint8_t quadrant, uint8_t on)
{
    int16_t x = 0, y = (int16_t)r, d = 3 - ((int16_t)r << 1);

    while (x <= y)
    {
        switch (quadrant)
        {
            case 0: // top-left
                OLED_DrawHLine((uint8_t)(cx - y), (uint8_t)(cy - x), (uint8_t)(y + 1), on);
                OLED_DrawHLine((uint8_t)(cx - x), (uint8_t)(cy - y), (uint8_t)(x + 1), on);
                break;

            case 1: // top-right
                OLED_DrawHLine(cx, (uint8_t)(cy - x), (uint8_t)(y + 1), on);
                OLED_DrawHLine(cx, (uint8_t)(cy - y), (uint8_t)(x + 1), on);
                break;

            case 2: // bottom-left
                OLED_DrawHLine((uint8_t)(cx - y), (uint8_t)(cy + x), (uint8_t)(y + 1), on);
                OLED_DrawHLine((uint8_t)(cx - x), (uint8_t)(cy + y), (uint8_t)(x + 1), on);
                break;

            case 3: // bottom-right
                OLED_DrawHLine(cx, (uint8_t)(cy + x), (uint8_t)(y + 1), on);
                OLED_DrawHLine(cx, (uint8_t)(cy + y), (uint8_t)(x + 1), on);
                break;
        }

        if (d < 0)
            d += (x << 2) + 6;
        else
        {
            d += ((x - y) << 2) + 10;
            y--;
        }
        x++;
    }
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
    if (r == 0 || w <= (uint8_t)(r << 1) || h <= (uint8_t)(r << 1))
    {
        OLED_FillRect(x, y, w, h, on);
        return;
    }

    // Center horizontal strip
    OLED_FillRect((uint8_t)(x + r), y, (uint8_t)(w - (r << 1)), h, on);

    // Left vertical strip
    OLED_FillRect(x, (uint8_t)(y + r), r, (uint8_t)(h - (r << 1)), on);

    // Right vertical strip
    OLED_FillRect((uint8_t)(x + w - r), (uint8_t)(y + r), r, (uint8_t)(h - (r << 1)), on);

    // Four rounded corners
    OLED_DrawCornerFill((uint8_t)(x + r),         (uint8_t)(y + r),         r, 0, on);
    OLED_DrawCornerFill((uint8_t)(x + w - r - 1), (uint8_t)(y + r),         r, 1, on);
    OLED_DrawCornerFill((uint8_t)(x + r),         (uint8_t)(y + h - r - 1), r, 2, on);
    OLED_DrawCornerFill((uint8_t)(x + w - r - 1), (uint8_t)(y + h - r - 1), r, 3, on);
}


// 绘制四个圆角边
static void OLED_DrawCornerArc(uint8_t cx, uint8_t cy, uint8_t r, uint8_t quadrant, uint8_t on)
{
    int16_t x = 0;
    int16_t y = (int16_t)r;
    int16_t d = 3 - ((int16_t)r << 1);

    while (x <= y)
    {
        switch (quadrant)
        {
            case 0: // top-left
                OLED_SetPixel((uint8_t)(cx - y), (uint8_t)(cy - x), on);
                OLED_SetPixel((uint8_t)(cx - x), (uint8_t)(cy - y), on);
                break;

            case 1: // top-right
                OLED_SetPixel((uint8_t)(cx + y), (uint8_t)(cy - x), on);
                OLED_SetPixel((uint8_t)(cx + x), (uint8_t)(cy - y), on);
                break;

            case 2: // bottom-left
                OLED_SetPixel((uint8_t)(cx - y), (uint8_t)(cy + x), on);
                OLED_SetPixel((uint8_t)(cx - x), (uint8_t)(cy + y), on);
                break;

            case 3: // bottom-right
                OLED_SetPixel((uint8_t)(cx + y), (uint8_t)(cy + x), on);
                OLED_SetPixel((uint8_t)(cx + x), (uint8_t)(cy + y), on);
                break;
        }

        if (d < 0)
            d += (x << 2) + 6;
        else
        {
            d += ((x - y) << 2) + 10;
            y--;
        }
        x++;
    }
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
    if (r == 0 || w <= (uint8_t)(r << 1) || h <= (uint8_t)(r << 1))
    {
        OLED_DrawFrame(x, y, w, h, on);
        return;
    }

    // Top edge
    OLED_DrawHLine((uint8_t)(x + r), y, (uint8_t)(w - (r << 1)), on);

    // Bottom edge
    OLED_DrawHLine((uint8_t)(x + r), (uint8_t)(y + h - 1), (uint8_t)(w - (r << 1)), on);

    // Left edge
    OLED_DrawVLine(x, (uint8_t)(y + r), (uint8_t)(h - (r << 1)), on);

    // Right edge
    OLED_DrawVLine((uint8_t)(x + w - 1), (uint8_t)(y + r), (uint8_t)(h - (r << 1)), on);

    // Four corner arcs
    OLED_DrawCornerArc((uint8_t)(x + r),         (uint8_t)(y + r),         r, 0, on);
    OLED_DrawCornerArc((uint8_t)(x + w - r - 1), (uint8_t)(y + r),         r, 1, on);
    OLED_DrawCornerArc((uint8_t)(x + r),         (uint8_t)(y + h - r - 1), r, 2, on);
    OLED_DrawCornerArc((uint8_t)(x + w - r - 1), (uint8_t)(y + h - r - 1), r, 3, on);
}


// ---------------------- 文字显示 -------------------------

/**
 * 设置 OLED 当前字体
 *
 * @param font_buf u8g2 字体数据指针, 如 u8g2_font_6x10_tf
 */
void OLED_SetFont(const uint8_t *font_buf)
{
    Font_SetType(&g_font, font_buf);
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
    Font_DrawStrASCII(&g_font, x, y, str);
}


/**
 * 获取当前字体下字符串的绘制宽度 (像素)
 *
 * @param str 字符串内容
 * @return 宽度 (像素)
 */
uint8_t OLED_GetStrWidth(const char *str)
{
    return Font_GetStrWidth(&g_font, str);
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
    Font_DrawStrUTF8(&g_font, x, y, str);
}




// ----------------------------------- 字符处理显示 --------------------------------------


/**
 * 数值显示格式 (自适应小数位, 整数转换, 不用浮点 sprintf)
 *
 *   < 10      → "x.xx"   (如 5.32)
 *   < 100     → "xx.x"   (如 15.3)
 *   >= 100    → "xxx"    (如 123)
 *   全零      → "0.00"
 *   负值      → "0.00"
 *
 * @param value 待转换值
 * @param out   输出缓冲 (≥6字节)
 */
static void value_to_str(float value,char *out)
{
    uint32_t x100;

    if(value < 0.0f)
        value = 0.0f;

    x100 = (uint32_t)(value * 100.0f + 0.5f);

    // 最大显示999
    if(x100 > 99900)
        x100 = 99900;

    if(x100 >= 10000)          // >=100，不显示小数
    {
        uint16_t integer = x100 / 100;

        out[0] = '0' + (integer / 100) % 10;
        out[1] = '0' + (integer / 10) % 10;
        out[2] = '0' + integer % 10;
        out[3] = '\0';
    }
    else if(x100 >= 1000)      // >=10，一位小数
    {
        out[0] = '0' + (x100 / 1000) % 10;
        out[1] = '0' + (x100 / 100) % 10;
        out[2] = '.';
        out[3] = '0' + (x100 / 10) % 10;
        out[4] = '\0';
    }
    else                       // <10，两位小数
    {
        out[0] = '0' + (x100 / 100) % 10;
        out[1] = '.';
        out[2] = '0' + (x100 / 10) % 10;
        out[3] = '0' + x100 % 10;
        out[4] = '\0';
    }
}



/**
 * 在 (x,y) 绘制自适应数值 (x.xx/xx.x)
 */
void Draw3Float(uint8_t x,uint8_t y,float value)
{
    char buf[8];

    value_to_str(value,buf);
    OLED_DrawASCII(x,y,buf);
}



/**
 * 显示无符号整数 (0~999, 去掉前导零)
 * 用当前 OLED 字体绘制
 */
void DrawUInt(uint8_t x, uint8_t y, uint16_t val)
{
    char buf[4];

    if(val > 999) val = 999;

    buf[0] = '0' + (val / 100) % 10;
    buf[1] = '0' + (val / 10) % 10;
    buf[2] = '0' + val % 10;
    buf[3] = '\0';

    // 去掉前导零
    if(buf[0] == '0')
    {
        buf[0] = buf[1];
        buf[1] = buf[2];
        buf[2] = '\0';
        if(buf[0] == '0')
        {
            buf[0] = buf[1];
            buf[1] = '\0';
        }
    }

    OLED_DrawASCII(x, y, buf);
}


// ----------------------------------- 测试调试 --------------------------------------

// 刷屏测试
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