/**
 * oled_i2c.h -- SSD1306/SSD1315 I2C driver (STM32F030 HAL)
 *
 * Ported from OLED_IIC reference project (WS51F6240 / C51), adapted for STM32F030.
 * Uses STM32 HAL I2C master transmit in polling mode.
 *
 * Protocol: SSD1306 uses "control byte + data" I2C format:
 *   START -> DevAddr(W) -> ACK -> CtrlByte -> ACK -> Data[0] -> ACK -> ... -> STOP
 *
 * Implementation: build a combined buffer [CtrlByte | Data...] and send with
 * HAL_I2C_Master_Transmit() in one shot — no "memory address" semantics.
 *
 * Pin mapping (CubeMX configured):
 *   PB6 = I2C1_SCL (AF1, open-drain)
 *   PB7 = I2C1_SDA (AF1, open-drain)
 *   PB5 = OLED_RST (GPIO output, push-pull)
 */

#ifndef OLED_I2C_H
#define OLED_I2C_H

#include "main.h"
#include "i2c.h"

// ===================== SSD1306 I2C slave address =====================
// 7-bit address 0x3C << 1 = 0x78 (SA0 pin = LOW, most common)
// Alternate: 0x7A when SA0 pin = HIGH
#define OLED_I2C_ADDR   0x78
#define OLED_I2C_ADDR_ALT  0x7A

// Control byte prefixes
#define OLED_CTRL_CMD   0x00   // Next bytes are commands
#define OLED_CTRL_DATA  0x40   // Next bytes are display data


// ===================== Debug globals (watch in debugger) =====================

// Last HAL status from any I2C operation (0 = HAL_OK)
extern volatile int g_oled_i2c_status;

// Error counter — increments on each I2C failure
extern volatile int g_oled_i2c_err_cnt;

// Last device address that was attempted
extern volatile uint8_t g_oled_debug_addr;


// ===================== Function declarations =====================

/**
 * Initialize OLED I2C interface (lightweight).
 * I2C1 peripheral must already be initialized by CubeMX's MX_I2C1_Init().
 */
void OLED_I2C_Init(void);

/**
 * Probe a 7-bit I2C address — check if any device ACKs.
 *
 * Uses HAL_I2C_IsDeviceReady() with a short timeout.
 * Call this FIRST to verify the OLED is wired correctly.
 *
 * @param addr_7bit  7-bit address << 1 (e.g. 0x78 or 0x7A)
 * @return 0 = device found, 1 = no response, 2 = HAL error
 */
int OLED_I2C_Probe(uint8_t addr_7bit);

/**
 * Send data to OLED via I2C with a control byte prefix.
 *
 * Builds a combined buffer [ctrl_byte][data...] and transmits in one shot
 * using HAL_I2C_Master_Transmit(). Easy to verify with a scope/logic analyzer.
 *
 * @param device_addr  I2C 8-bit address (e.g. OLED_I2C_ADDR = 0x78)
 * @param ctrl_byte    0x00 = command, 0x40 = data
 * @param buf          Payload buffer
 * @param len          Payload length in bytes
 * @return HAL status: 0 (HAL_OK) on success
 */
uint8_t OLED_I2C_Send(uint8_t device_addr,
                      uint8_t ctrl_byte,
                      uint8_t *buf,
                      uint8_t len);

#endif // OLED_I2C_H
