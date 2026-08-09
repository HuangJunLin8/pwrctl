#include "u8g2.h"
#include "main.h"

/* ================================================
   微秒级延时 (NOP 循环粗延时)
   ================================================ */
static void delay_us(uint32_t us)
{
    volatile uint32_t cnt = us * 12;
    while (cnt--) {
        __NOP();
    }
}


/* ================================================
   GPIO 与延时回调 (软件 I2C 模式)
   ================================================ */
uint8_t u8x8_gpio_and_delay(u8x8_t *u8x8,
                             uint8_t msg,
                             uint8_t arg_int,
                             void *arg_ptr)
{
    switch (msg)
    {
        case U8X8_MSG_GPIO_AND_DELAY_INIT:
            /* F030 无 TIM14 延时, delay_us 为纯 NOP 循环, 无需额外初始化 */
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

        case U8X8_MSG_GPIO_I2C_CLOCK:
            HAL_GPIO_WritePin(OLED_SCL_GPIO_Port, OLED_SCL_Pin, arg_int);
            break;

        case U8X8_MSG_GPIO_I2C_DATA:
            HAL_GPIO_WritePin(OLED_SDA_GPIO_Port, OLED_SDA_Pin, arg_int);
            break;

        default:
            break;
    }
    return 1;
}


/* ================================================
   OLED 上层接口
   ================================================ */
static u8g2_t canvasBuffer;

void OLED_Init(void)
{
    u8g2_Setup_ssd1306_i2c_64x32_1f_f(
        &canvasBuffer,
        U8G2_R0,
        u8x8_byte_sw_i2c,
        u8x8_gpio_and_delay
    );

    u8g2_InitDisplay(&canvasBuffer);
    u8g2_SetPowerSave(&canvasBuffer, 0);

    u8g2_ClearBuffer(&canvasBuffer);

    u8g2_SetFontMode(&canvasBuffer, 1);
    u8g2_SetFontDirection(&canvasBuffer, 0);
    u8g2_SetFont(&canvasBuffer, u8g2_font_wqi10);
    u8g2_SetFontPosTop(&canvasBuffer);  /* y坐标改为字符顶部，y=0即在屏幕最顶部 */
}


void OLED_DrawString(int x, int y, const char *str)
{
    u8g2_DrawStr(&canvasBuffer, x, y, str);
}

void OLED_Clear(void)
{
    u8g2_ClearBuffer(&canvasBuffer);
}

void OLED_Update(void)
{
    u8g2_SendBuffer(&canvasBuffer);
}
