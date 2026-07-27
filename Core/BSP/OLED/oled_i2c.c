/**
 * oled_i2c.c -- SSD1306/SSD1315 软件 I2C 驱动实现 (STM32F030, GPIO bit-bang)
 *
 * 替换原有的 HAL 硬件 I2C, 使用 GPIO 位操作实现标准 I2C 协议。
 * 参考 U8g2 库的 u8x8_byte_sw_i2c 实现思路, 改为独立驱动,
 * 不依赖 u8g2 框架, 接口与原有 oled_i2c.h 兼容。
 *
 * 引脚: PB6 = SCL, PB7 = SDA (OLED_I2C_Init 中重配为开漏输出)
 * 时钟: ~100kHz (可通过 i2c_half_delay 中的 delay_us 参数调整)
 */

#include "oled_i2c.h"

// ===================== 开漏 GPIO 操作宏 =====================
// 开漏模式下: SET = 释放(高阻, 外部上拉拉高), RESET = 拉低
#define SCL_H()   HAL_GPIO_WritePin(OLED_SCL_GPIO_Port, OLED_SCL_Pin, GPIO_PIN_SET)
#define SCL_L()   HAL_GPIO_WritePin(OLED_SCL_GPIO_Port, OLED_SCL_Pin, GPIO_PIN_RESET)
#define SDA_H()   HAL_GPIO_WritePin(OLED_SDA_GPIO_Port, OLED_SDA_Pin, GPIO_PIN_SET)
#define SDA_L()   HAL_GPIO_WritePin(OLED_SDA_GPIO_Port, OLED_SDA_Pin, GPIO_PIN_RESET)
#define SDA_RD()  HAL_GPIO_ReadPin(OLED_SDA_GPIO_Port, OLED_SDA_Pin)

// ===================== 延时 =====================

/**
 * 微秒级延时 (NOP 循环粗延时).
 *
 * STM32F030 (Cortex-M0+) 无 DWT 周期计数器,
 * 使用 volatile NOP 循环实现近似延时。
 * SYSCLK = 48MHz, 1 NOP ≈ 20.8ns
 *
 * 粗略校准: us * 12 循环次 ≈ 1us
 * 如果 I2C 通信不稳定: 增大乘数 = 减慢速率, 减小乘数 = 提高速率
 */
void delay_us(uint32_t us)
{
    volatile uint32_t cnt = us * 12;
    while (cnt--) {
        __NOP();
    }
}

/**
 * I2C 半周期延时 (~5us, 对应 ~100kHz SCL).
 */
static inline void i2c_half_delay(void)
{
    delay_us(5);
}

// ===================== I2C 位操作原语 =====================

/**
 * START 条件: SCL 高时 SDA 从高→低
 */
static void i2c_start(void)
{
    SDA_H();
    i2c_half_delay();
    SCL_H();
    i2c_half_delay();
    SDA_L();      // SDA 下降沿 = START
    i2c_half_delay();
    SCL_L();      // 占用总线
    i2c_half_delay();
}

/**
 * STOP 条件: SCL 高时 SDA 从低→高
 */
static void i2c_stop(void)
{
    SDA_L();
    i2c_half_delay();
    SCL_H();
    i2c_half_delay();
    SDA_H();      // SDA 上升沿 = STOP
    i2c_half_delay();
}

/**
 * 发送 1 bit (MSB 优先)
 */
static void i2c_write_bit(uint8_t val)
{
    if (val) SDA_H(); else SDA_L();
    i2c_half_delay();

    SCL_H();      // 从机采样
    i2c_half_delay();

    SCL_L();      // 准备下一位
    i2c_half_delay();
}

/**
 * 读取 ACK: 0=ACK, 1=NACK
 */
static uint8_t i2c_read_ack(void)
{
    uint8_t ack;

    SDA_H();      // 释放 SDA (开漏高阻, 从机可拉低)
    i2c_half_delay();

    SCL_H();      // 从机驱动 SDA
    i2c_half_delay();

    ack = (uint8_t)SDA_RD();  // 0=ACK, 1=NACK

    SCL_L();
    i2c_half_delay();

    return ack;
}

/**
 * 发送 1 字节 + 读 ACK
 * @return 0=ACK, 1=NACK
 */
static uint8_t i2c_write_byte(uint8_t data)
{
    uint8_t i;
    for (i = 0; i < 8; i++) {
        i2c_write_bit((data & 0x80) ? 1 : 0);
        data <<= 1;
    }
    return i2c_read_ack();
}

/**
 * I2C 总线恢复: 最多 9 个 SCL 脉冲 + STOP
 */
static int i2c_recover_bus(void)
{
    uint32_t i;

    SDA_H();
    for (i = 0; i < 9; i++) {
        SCL_L();
        i2c_half_delay();
        SCL_H();
        i2c_half_delay();
    }

    // STOP
    SDA_L();
    i2c_half_delay();
    SCL_H();
    i2c_half_delay();
    SDA_H();
    i2c_half_delay();

    return 0;
}

// ===================== 公开 API =====================

void OLED_I2C_Init(void)
{
    /* GPIO 已由 CubeMX 配置为开漏输出，只需释放总线 */
    SCL_H();
    SDA_H();
    i2c_half_delay();

    /* 恢复可能挂死的总线 */
    i2c_recover_bus();
}

int OLED_I2C_Probe(uint8_t addr_7bit)
{
    uint8_t ack;

    i2c_start();
    ack = i2c_write_byte(addr_7bit & 0xFE);  // 写方向
    i2c_stop();

    return (ack == 0) ? 0 : 3;  // 0=找到, 3=超时(兼容原 HAL_TIMEOUT)
}

uint8_t OLED_I2C_Send(uint8_t device_addr,
                      uint8_t ctrl_byte,
                      uint8_t *buf,
                      uint8_t len)
{
    uint8_t i;

    i2c_start();

    /* 设备地址 (写方向) */
    if (i2c_write_byte(device_addr & 0xFE) != 0) {
        i2c_stop();
        return 1;
    }

    /* 控制字节 */
    if (i2c_write_byte(ctrl_byte) != 0) {
        i2c_stop();
        return 1;
    }

    /* 数据 */
    for (i = 0; i < len; i++) {
        if (i2c_write_byte(buf[i]) != 0) {
            i2c_stop();
            return 1;
        }
    }

    i2c_stop();
    return 0;
}
