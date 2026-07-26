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
 */

#include "oled_i2c.h"
#include "oled_disp.h"

// HAL I2C1 handle, defined in i2c.c by CubeMX
extern I2C_HandleTypeDef hi2c1;

// ===================== Debug globals =====================
volatile int      g_oled_i2c_status       = 0;
volatile int      g_oled_i2c_err_cnt      = 0;
volatile uint8_t  g_oled_debug_addr       = 0;
volatile uint32_t g_oled_i2c_state_before = 0;
volatile uint32_t g_oled_i2c_state_after  = 0;
volatile uint32_t g_oled_i2c_errorcode    = 0;

// Max payload for combined buffer (SSD1306 max page = 128 bytes + 1 ctrl)
#define OLED_I2C_BUF_SIZE   (128 + 1)

// ==================== OLED I2C initialization ====================

void OLED_I2C_Init(void)
{
    g_oled_i2c_status       = 0;
    g_oled_i2c_err_cnt      = 0;
    g_oled_debug_addr       = 0;
    g_oled_i2c_state_before = 0;
    g_oled_i2c_state_after  = 0;
    g_oled_i2c_errorcode    = 0;
}

// ==================== I2C bus recovery ====================

/**
 * Try to recover a stuck I2C bus.
 *
 * If SDA is held low by a slave, send up to 9 SCL pulses to clock out
 * any unfinished transaction, then generate a STOP condition.
 *
 * Returns 0 on success.
 */
static int OLED_I2C_RecoverBus(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    uint32_t i;

    // --- Step 1: Switch SCL/SDA to GPIO open-drain, manually clock out any stuck byte ---
    // De-init I2C first
    HAL_I2C_DeInit(&hi2c1);

    // Configure SCL (PB6) as open-drain output
    GPIO_InitStruct.Pin   = OLED_SCL_Pin;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_OD;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(OLED_SCL_GPIO_Port, &GPIO_InitStruct);

    // Configure SDA (PB7) as open-drain output
    GPIO_InitStruct.Pin  = OLED_SDA_Pin;
    HAL_GPIO_Init(OLED_SDA_GPIO_Port, &GPIO_InitStruct);

    // Drive SDA high (release), then toggle SCL up to 9 times
    HAL_GPIO_WritePin(OLED_SDA_GPIO_Port, OLED_SDA_Pin, GPIO_PIN_SET);
    for (i = 0; i < 9; i++) {
        HAL_GPIO_WritePin(OLED_SCL_GPIO_Port, OLED_SCL_Pin, GPIO_PIN_SET);
        // ~5us delay (48MHz: ~240 cycles = ~5us)
        for (volatile int d = 0; d < 50; d++) { }
        HAL_GPIO_WritePin(OLED_SCL_GPIO_Port, OLED_SCL_Pin, GPIO_PIN_RESET);
        for (volatile int d = 0; d < 50; d++) { }
    }

    // --- Step 2: Generate STOP condition ---
    // SCL high, then SDA low→high
    HAL_GPIO_WritePin(OLED_SCL_GPIO_Port, OLED_SCL_Pin, GPIO_PIN_SET);
    for (volatile int d = 0; d < 50; d++) { }
    HAL_GPIO_WritePin(OLED_SDA_GPIO_Port, OLED_SDA_Pin, GPIO_PIN_RESET);
    for (volatile int d = 0; d < 50; d++) { }
    HAL_GPIO_WritePin(OLED_SDA_GPIO_Port, OLED_SDA_Pin, GPIO_PIN_SET);
    for (volatile int d = 0; d < 50; d++) { }

    // --- Step 3: Re-initialize I2C ---
    MX_I2C1_Init();

    return 0;
}

// ==================== I2C device probe ====================

/**
 * Probe an I2C address — check if a device ACKs.
 *
 * HAL_I2C_IsDeviceReady() sends:
 *   START -> DevAddr(W) -> wait for ACK -> STOP
 *
 * @param addr_7bit  8-bit I2C address (7-bit << 1)
 * @return raw HAL status:
 *   0 = HAL_OK       — device acknowledged
 *   1 = HAL_ERROR    — bus error (BERR, ARLO)
 *   2 = HAL_BUSY     — peripheral not in ready state
 *   3 = HAL_TIMEOUT  — no ACK from any device
 */
int OLED_I2C_Probe(uint8_t addr_7bit)
{
    HAL_StatusTypeDef rc;

    g_oled_debug_addr = addr_7bit;

    // ---- Snapshot BEFORE ----
    g_oled_i2c_state_before = (uint32_t)hi2c1.State;
    g_oled_i2c_errorcode    = (uint32_t)hi2c1.ErrorCode;

    // If I2C is not ready, try a soft re-init
    if (hi2c1.State != HAL_I2C_STATE_READY) {
        g_oled_i2c_state_before = (uint32_t)hi2c1.State;
        // Re-init the I2C peripheral
        if (HAL_I2C_Init(&hi2c1) != HAL_OK) {
            g_oled_i2c_status = -2;
            return (int)HAL_ERROR;
        }
    }

    // Probe device — 2 trials, 10ms timeout each
    rc = HAL_I2C_IsDeviceReady(&hi2c1, addr_7bit, 2, 10);

    // ---- Snapshot AFTER ----
    g_oled_i2c_state_after = (uint32_t)hi2c1.State;
    g_oled_i2c_errorcode   = (uint32_t)hi2c1.ErrorCode;
    g_oled_i2c_status      = (int)rc;

    if (rc != HAL_OK) {
        g_oled_i2c_err_cnt++;
    }

    // Return raw HAL status so you can see HAL_ERROR vs HAL_BUSY vs HAL_TIMEOUT
    return (int)rc;
}

// ==================== I2C send ====================

/**
 * Send data to OLED via I2C with control byte prefix.
 *
 * Builds combined buffer: [ctrl_byte][payload...]
 * Sends with HAL_I2C_Master_Transmit() in one I2C transaction.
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

    // Snapshot before
    g_oled_i2c_state_before = (uint32_t)hi2c1.State;
    g_oled_i2c_errorcode    = (uint32_t)hi2c1.ErrorCode;

    // Send in one shot:
    //   START -> DevAddr(W) -> tx_buf[0..len] -> STOP
    rc = HAL_I2C_Master_Transmit(&hi2c1,
                                 device_addr,
                                 tx_buf,
                                 (uint16_t)(len + 1),
                                 100);

    // Snapshot after
    g_oled_i2c_state_after = (uint32_t)hi2c1.State;
    g_oled_i2c_errorcode   = (uint32_t)hi2c1.ErrorCode;
    g_oled_i2c_status      = (int)rc;

    if (rc != HAL_OK) {
        g_oled_i2c_err_cnt++;
    }

    return (uint8_t)rc;
}
