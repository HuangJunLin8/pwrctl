/**
* oled_i2c.h -- SSD1315  硬件 I2C 驱动实现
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


#ifdef __cplusplus
}
#endif

#endif // OLED_I2C_H
