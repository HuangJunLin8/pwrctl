/**
 * oled_i2c.h -- SSD1306/SSD1315 I2C driver (STM32F030 HAL)
 *
 * Ported from OLED_IIC reference project (WS51F6240 / C51), adapted for STM32F030.
 * Uses STM32 HAL I2C library (polling mode, aka blocking mode).
 *
 * Pin mapping (CubeMX configured):
 *   PB6 = I2C1_SCL (AF1, open-drain)
 *   PB7 = I2C1_SDA (AF1, open-drain)
 *   PB5 = OLED_RST (GPIO output, push-pull)
 *
 * I2C speed: configured by CubeMX I2C1 timing register
 * I2C slave address: 0x78 (7-bit 0x3C << 1)
 */

#ifndef OLED_I2C_H
#define OLED_I2C_H

#include "main.h"
#include "i2c.h"

// SSD1306 I2C slave address (7-bit: 0x3C, left-shifted 1 bit = 0x78)
#define OLED_I2C_ADDR   0x7A

// Control byte: 0x00 = following bytes are commands, 0x40 = following bytes are data
#define OLED_CTRL_CMD   0x00
#define OLED_CTRL_DATA  0x40


// -------------------- Function declarations --------------------

/**
 * Initialize OLED I2C interface
 *
 * I2C1 peripheral is already configured by CubeMX (MX_I2C1_Init).
 * This function handles any additional OLED-specific setup (e.g. RST pin).
 */
void OLED_I2C_Init(void);

/**
 * Send data to OLED via I2C with control byte prefix
 *
 * Protocol: START -> DevAddr(W) -> CtrlByte -> Data[0..len-1] -> STOP
 * This maps directly to HAL_I2C_Mem_Write() with 8-bit memory address.
 *
 * @param device_addr  I2C device address (e.g. OLED_I2C_ADDR = 0x78)
 * @param ctrl_byte    Control byte: 0x00 = command, 0x40 = data
 * @param buf          Data buffer
 * @param len          Data length in bytes
 * @return HAL status (HAL_OK = 0 on success)
 */
uint8_t OLED_I2C_Send(uint8_t device_addr,
                      uint8_t ctrl_byte,
                      uint8_t *buf,
                      uint8_t len);

#endif // OLED_I2C_H
