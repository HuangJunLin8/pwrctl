/**
 * oled_i2c.h -- SSD1315  硬件 I2C 驱动实现
 */

#include "OLED_i2c.h"
#include "i2c.h"

// HAL 传输超时 (ms)
#define OLED_I2C_TIMEOUT   100

// 单次最大发送字节数 = 1 控制字节 + 255 数据字节 (len 为 uint8_t)
#define OLED_I2C_TX_MAX    (1 + 255)

// 发送缓冲: 把控制字节和数据合并成一次硬件 I2C 传输
static uint8_t s_tx_buf[OLED_I2C_TX_MAX];



/*
 * 通过 I2C 向 OLED 发送数据 (含控制字节前缀)
 *
 * 发送序列: START -> DevAddr(W) -> ACK -> CtrlByte -> Data -> ACK -> STOP
 *
 * @param device_addr  I2C 8-bit 地址 (如 OLED_I2C_ADDR = 0x78)
 * @param ctrl_byte    0x00 = 命令, 0x40 = 数据
 * @param buf          数据缓冲区
 * @param len          数据长度 (字节)
 * @return 0 = 成功, 非 0 = 失败
 */
uint8_t OLED_I2C_Send(uint8_t device_addr,
                      uint8_t ctrl_byte,
                      uint8_t *buf,
                      uint8_t len)
{
    uint8_t i;
    uint8_t tx_len;

    // 控制字节 + 数据合并为单个 buffer, 一次硬件传输完成整个写序列
    s_tx_buf[0] = ctrl_byte;
    for (i = 0; i < len; i++) {
        s_tx_buf[1 + i] = buf[i];
    }
    tx_len = (uint8_t)(1 + len);

    if (HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)device_addr,
                                s_tx_buf, tx_len, OLED_I2C_TIMEOUT) != HAL_OK)
    {
        return 1;   // 失败
    }
    return 0;       // 成功
}
