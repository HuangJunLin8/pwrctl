/**
 * oled_i2c.c -- SSD1306/SSD1315 I2C driver implementation (STM32F030 HAL)
 *
 * Ported from OLED_IIC reference project, adapted for STM32F030.
 *
 * Protocol: SSD1306 uses "control byte + data" I2C format:
 *   START -> DevAddr(W) -> CtrlByte -> Data[0] -> ... -> Data[N-1] -> STOP
 *
 * Implementation note:
 *   We build a combined buffer: [ctrl_byte | data[0] | ... | data[N-1]]
 *   and send it with HAL_I2C_Master_Transmit() in a single I2C transaction.
 *   This avoids the "memory address" semantics of HAL_I2C_Mem_Write()
 *   and matches exactly what the SSD1306 expects on the wire.
 */

#include "oled_i2c.h"
#include "oled_disp.h"

// HAL I2C1 handle, defined in i2c.c by CubeMX
extern I2C_HandleTypeDef hi2c1;

// ===================== Debug globals =====================
volatile int      g_oled_i2c_status  = 0;
volatile int      g_oled_i2c_err_cnt = 0;
volatile uint8_t  g_oled_debug_addr  = 0;

// Max payload for combined buffer (SSD1306 page = 96 bytes + 1 ctrl)
#define OLED_I2C_BUF_SIZE   (OLED_WIDTH + 1)

// ==================== OLED I2C initialization ====================

void OLED_I2C_Init(void)
{
    // I2C1 is already configured by CubeMX MX_I2C1_Init():
    //   - PB6 = SCL (AF1, open-drain, no pull)
    //   - PB7 = SDA (AF1, open-drain, no pull)
    //   - Timing = 0x10805D88 (CubeMX computed)

    g_oled_i2c_status  = 0;
    g_oled_i2c_err_cnt = 0;
    g_oled_debug_addr  = 0;
}

// ==================== I2C device probe ====================

/**
 * Probe an I2C address — check if a device ACKs.
 *
 * HAL_I2C_IsDeviceReady() sends:
 *   START -> DevAddr(W) -> wait for ACK -> STOP
 *
 * Returns immediately if ACK received; retries up to `Trials` times.
 *
 * @param addr_7bit  8-bit I2C address (7-bit << 1)
 * @return 0 = device ACKed, 1 = no ACK (device not present), 2 = HAL bus error
 */
int OLED_I2C_Probe(uint8_t addr_7bit)
{
    HAL_StatusTypeDef rc;

    g_oled_debug_addr = addr_7bit;

    // HAL_I2C_IsDeviceReady: 2 trials, 10ms timeout each
    rc = HAL_I2C_IsDeviceReady(&hi2c1, addr_7bit, 2, 10);

    g_oled_i2c_status = (int)rc;

    if (rc == HAL_OK) {
        return 0;   // Device found
    } else if (rc == HAL_TIMEOUT) {
        return 1;   // No response
    } else {
        g_oled_i2c_err_cnt++;
        return 2;   // Bus error or other
    }
}

// ==================== I2C send ====================

/**
 * Send data to OLED via I2C with control byte prefix.
 *
 * Builds combined buffer: [ctrl_byte][payload...]
 * Sends with HAL_I2C_Master_Transmit() in one I2C transaction.
 *
 * This matches the SSD1306 wire protocol exactly:
 *   START -> DevAddr(W) -> CtrlByte -> Data[0] -> ... -> STOP
 *
 * @returns HAL status (HAL_OK = 0 on success)
 */
uint8_t OLED_I2C_Send(uint8_t device_addr,
                      uint8_t ctrl_byte,
                      uint8_t *buf,
                      uint8_t len)
{
    HAL_StatusTypeDef rc;
    uint8_t  tx_buf[OLED_I2C_BUF_SIZE];
    uint8_t  i;

    // Guard against oversized payload
    if (len > (OLED_I2C_BUF_SIZE - 1)) {
        g_oled_i2c_status = -1;
        g_oled_i2c_err_cnt++;
        return 0xFF;
    }

    // Build combined buffer: control byte first, then payload
    tx_buf[0] = ctrl_byte;
    for (i = 0; i < len; i++) {
        tx_buf[i + 1] = buf[i];
    }

    g_oled_debug_addr = device_addr;

    // Send in one shot:
    //   START -> DevAddr(W) -> tx_buf[0..len] -> STOP
    rc = HAL_I2C_Master_Transmit(&hi2c1,
                                 device_addr,
                                 tx_buf,
                                 (uint16_t)(len + 1),
                                 100);   // 100ms timeout

    g_oled_i2c_status = (int)rc;

    if (rc != HAL_OK) {
        g_oled_i2c_err_cnt++;
    }

    return (uint8_t)rc;
}
