/**
 * oled_i2c.c -- SSD1306/SSD1315 I2C driver implementation (STM32F030 HAL)
 *
 * Ported from OLED_IIC reference project (WS51F6240 / C51), adapted for STM32F030.
 * Uses STM32 HAL I2C master transmit in polling mode.
 *
 * Protocol: SSD1306/SSD1315 use a "control byte + data" I2C format:
 *   START -> DevAddr(W) -> ACK -> CtrlByte -> ACK -> Data[0] -> ACK -> ... -> STOP
 *
 * This maps to HAL_I2C_Mem_Write() with:
 *   - Device address = OLED_I2C_ADDR (0x78)
 *   - Memory address = control byte (0x00 for command, 0x40 for data)
 *   - Memory address size = I2C_MEMADD_SIZE_8BIT (1 byte)
 *
 * Note: SDA/SCL require external pull-up resistors (typically 4.7k).
 */

#include "oled_i2c.h"

// HAL I2C1 handle, defined in i2c.c by CubeMX
extern I2C_HandleTypeDef hi2c1;

// -------------------- OLED I2C initialization --------------------

void OLED_I2C_Init(void)
{
    // I2C1 peripheral is already initialized by CubeMX (MX_I2C1_Init)
    // which configures:
    //   - PB6 = I2C1_SCL (AF1, open-drain, no pull)
    //   - PB7 = I2C1_SDA (AF1, open-drain, no pull)
    //   - Timing register for target speed
    //
    // OLED_RST (PB5) hardware reset:
    //   Low pulse to reset the OLED controller, then release high.
    //   This is handled in OLED_Init(), not here.

    // Ensure I2C1 is in ready state
    if (hi2c1.State == HAL_I2C_STATE_RESET) {
        // Should not happen if MX_I2C1_Init() was called in main()
        return;
    }
}

// -------------------- I2C send --------------------

/**
 * Send data block to OLED via I2C with control byte prefix
 *
 * Transaction: START -> DevAddr(W) -> CtrlByte -> Data[0..len-1] -> STOP
 *
 * Uses HAL_I2C_Mem_Write() which sends:
 *   START, slave address, memory address (1 byte), data, STOP
 *
 * @param device_addr  I2C slave address (OLED_I2C_ADDR = 0x78)
 * @param ctrl_byte    0x00 = following bytes are commands, 0x40 = data bytes
 * @param buf          Pointer to data buffer
 * @param len          Number of data bytes to send
 * @return HAL status: HAL_OK (0) on success, non-zero on error
 */
uint8_t OLED_I2C_Send(uint8_t device_addr,
                      uint8_t ctrl_byte,
                      uint8_t *buf,
                      uint8_t len)
{
    HAL_StatusTypeDef status;

    // HAL_I2C_Mem_Write parameters:
    //   hi2c      - I2C handle
    //   DevAddress - slave address (7-bit address << 1)
    //   MemAddress - control byte (0x00 = command, 0x40 = data)
    //   MemAddSize - 8-bit memory address
    //   pData      - data buffer
    //   Size       - data length
    //   Timeout    - operation timeout in ms
    status = HAL_I2C_Mem_Write(&hi2c1,
                               device_addr,
                               ctrl_byte,
                               I2C_MEMADD_SIZE_8BIT,
                               buf,
                               len,
                               100);  // 100ms timeout

    return (uint8_t)status;
}
