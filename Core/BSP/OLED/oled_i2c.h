/**
 * oled_i2c.h -- SSD1306/SSD1315 软件 I2C 驱动 (STM32F030, GPIO bit-bang)
 *
 * CubeMX 已关闭硬件 I2C1, PB6/PB7 配置为普通 GPIO。
 * 本驱动用 GPIO 位操作实现标准 I2C 协议:
 *   START -> DevAddr(W) -> ACK -> CtrlByte -> ACK -> Data[0..N-1] -> ACK -> STOP
 *
 * 引脚映射 (CubeMX 配置, OLED_I2C_Init 会重设为开漏):
 *   PB6 = SCL
 *   PB7 = SDA
 *   PB5 = OLED_RST (GPIO 推挽输出, 由 oled_disp.c 控制)
 *
 * 时序: ~100kHz I2C, 使用 NOP 循环粗延时 (STM32F030 无 DWT)
 */

#ifndef OLED_I2C_H
#define OLED_I2C_H

#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

// ===================== SSD1306 I2C 从机地址 =====================
// 7-bit 地址 0x3C << 1 = 0x78 (SA0=GND, 最常见)
#define OLED_I2C_ADDR       0x78
#define OLED_I2C_ADDR_ALT   0x7A

// 控制字节前缀
#define OLED_CTRL_CMD       0x00   // 后续字节为命令
#define OLED_CTRL_DATA      0x40   // 后续字节为显示数据


// ===================== 函数声明 =====================

/**
 * 初始化软件 I2C 接口。
 * CubeMX 已将 PB6(SCL)/PB7(SDA) 配置为开漏输出,
 * 本函数释放总线 (SCL=1, SDA=1) 并尝试恢复挂死状态。
 */
void OLED_I2C_Init(void);

/**
 * 探测 7-bit I2C 地址 — 检查是否有设备应答。
 *
 * 发送: START -> DevAddr(W) -> 等待 ACK -> STOP
 *
 * @param addr_7bit  8-bit I2C 地址 (7-bit << 1, 如 0x78)
 * @return 0 = 设备应答 (ACK), 非 0 = 无应答
 */
int OLED_I2C_Probe(uint8_t addr_7bit);

/**
 * 通过 I2C 向 OLED 发送数据 (含控制字节前缀)。
 *
 * 发送序列: START -> DevAddr(W) -> ACK -> CtrlByte -> ACK -> Data -> ACK -> STOP
 *
 * @param device_addr  I2C 8-bit 地址 (如 OLED_I2C_ADDR = 0x78)
 * @param ctrl_byte    0x00 = 命令, 0x40 = 数据
 * @param buf          数据缓冲区
 * @param len          数据长度 (字节)
 * @return 0 = 成功
 */
uint8_t OLED_I2C_Send(uint8_t device_addr,
                      uint8_t ctrl_byte,
                      uint8_t *buf,
                      uint8_t len);

/**
 * 微秒级延时 (NOP 循环, F030@48MHz).
 * 用于软件 I2C 时序控制。
 */
void delay_us(uint32_t us);

#ifdef __cplusplus
}
#endif

#endif // OLED_I2C_H
