/**
 * oled_disp.c -- SSD1306/SSD1315 OLED display driver implementation
 *
 * Ported from OLED_IIC reference project (WS51F6240 / C51), adapted for STM32F030.
 *
 * Architecture:
 *   Frame buffer -> OLED_Flush() -> I2C (HAL) -> SSD1306/SSD1315
 *
 * Frame buffer layout (SSD1306 page addressing mode):
 *   g_oled_fb[page * OLED_WIDTH + col] represents 8 vertical pixels on page 'page', column 'col'
 *   Each byte's bit 0 (LSB) corresponds to the top pixel within the page
 *   Pixel (x, y) -> byte index = (y / 8) * OLED_WIDTH + x, bit = y % 8
 */

#include "oled_disp.h"
#include "oled_i2c.h"
#include "main.h"

// -------------------- Frame buffer --------------------

// Frame buffer: OLED_WIDTH * OLED_PAGES bytes (e.g. 96 * 2 = 192 bytes)
static uint8_t g_oled_fb[OLED_WIDTH * OLED_PAGES];

// Current font instance
static font_t g_font;

// Debug: init step counter (watch in debugger)
// 0=not started, 1..N=init step in progress, 99=done
volatile int g_oled_init_step = 0;

// -------------------- Internal helpers --------------------

/**
 * Send a single-byte command to SSD1306/SSD1315
 *
 * Control byte = 0x00 tells the controller the following bytes are commands.
 */
static void oled_write_cmd(uint8_t cmd)
{
    OLED_I2C_Send(OLED_I2C_ADDR, OLED_CTRL_CMD, &cmd, 1);
}

/**
 * Send multi-byte commands to SSD1306/SSD1315
 */
static void oled_write_cmds(const uint8_t *cmds, uint8_t len)
{
    OLED_I2C_Send(OLED_I2C_ADDR, OLED_CTRL_CMD, (uint8_t *)cmds, len);
}

/**
 * Hardware reset the OLED via RST pin (PB5)
 *
 * Sequence: RST low (10ms) -> RST high (10ms) -> ready
 */
static void oled_hardware_reset(void)
{
    // Pull RST low
    HAL_GPIO_WritePin(OLED_RST_GPIO_Port, OLED_RST_Pin, GPIO_PIN_RESET);
    HAL_Delay(10);

    // Release RST high
    HAL_GPIO_WritePin(OLED_RST_GPIO_Port, OLED_RST_Pin, GPIO_PIN_SET);
    HAL_Delay(10);
}

// -------------------- Public API --------------------

/**
 * Initialize OLED: hardware reset, send SSD1306/SSD1315 init sequence,
 * clear frame buffer, and set default font.
 */
void OLED_Init(void)
{
    uint8_t i;

    g_oled_init_step = 0;

    // --- Step 1: Hardware reset ---
    g_oled_init_step = 1;
    oled_hardware_reset();

    // --- Step 2: SSD1306/SSD1315 initialization command sequence ---
    // Each step sends 1-2 bytes; if any fails, g_oled_i2c_status will be non-zero.

    // Display off
    g_oled_init_step = 2;
    oled_write_cmd(0xAE);

    // Clock divide ratio / oscillator frequency
    g_oled_init_step = 3;
    oled_write_cmd(0xD5);
    oled_write_cmd(0x80);

    // Multiplex ratio = 15 (for 16-row display)
    // For 40-row display: change 0x0F -> 0x27 (39 decimal)
    g_oled_init_step = 4;
    oled_write_cmd(0xA8);
    oled_write_cmd(0x0F);

    // Display offset = 0
    g_oled_init_step = 5;
    oled_write_cmd(0xD3);
    oled_write_cmd(0x00);

    // Display start line = 0
    g_oled_init_step = 6;
    oled_write_cmd(0x40);

    // Charge pump enable (required for 3.3V operation)
    g_oled_init_step = 7;
    oled_write_cmd(0x8D);
    oled_write_cmd(0x14);

    // Page addressing mode
    g_oled_init_step = 8;
    oled_write_cmd(0x20);
    oled_write_cmd(0x02);

    // Segment remap A1 (mirrored horizontally)
    g_oled_init_step = 9;
    oled_write_cmd(0xA1);

    // COM scan direction C8 (remapped, vertical flip)
    g_oled_init_step = 10;
    oled_write_cmd(0xC8);

    // COM pin hardware configuration
    g_oled_init_step = 11;
    oled_write_cmd(0xDA);
    oled_write_cmd(0x02);

    // Contrast
    g_oled_init_step = 12;
    oled_write_cmd(0x81);
    oled_write_cmd(0xAF);

    // Pre-charge period
    g_oled_init_step = 13;
    oled_write_cmd(0xD9);
    oled_write_cmd(0xF1);

    // VCOMH deselect level
    g_oled_init_step = 14;
    oled_write_cmd(0xDB);
    oled_write_cmd(0x20);

    // Deactivate scrolling
    g_oled_init_step = 15;
    oled_write_cmd(0x2E);

    // Display follows RAM content (not all-on)
    g_oled_init_step = 16;
    oled_write_cmd(0xA4);

    // Normal display (non-inverted)
    g_oled_init_step = 17;
    oled_write_cmd(0xA6);

    // Display on
    g_oled_init_step = 18;
    oled_write_cmd(0xAF);

    // --- Step 3: Clear frame buffer ---
    g_oled_init_step = 19;
    for (i = 0; i < sizeof(g_oled_fb); i++)
    {
        g_oled_fb[i] = 0x00;
    }

    // --- Step 4: Initialize default font ---
    g_oled_init_step = 20;
    Font_Init(&g_font);
    Font_SetType(&g_font, FONT_Terminus_14);

    g_oled_init_step = 99;  // Init complete
}


/**
 * Clear frame buffer (fill all bytes with 0)
 */
void OLED_Clear(void)
{
    uint8_t i;
    for (i = 0; i < sizeof(g_oled_fb); i++) {
        g_oled_fb[i] = 0x00;
    }
}


/**
 * Flush frame buffer to display via I2C
 *
 * Uses SSD1306 page addressing mode:
 *   Page 0: y = 0..7   (96 bytes)
 *   Page 1: y = 8..15  (96 bytes)
 *
 * Each page write sequence:
 *   1. Set page address  (0xB0 | page)
 *   2. Set column low    (0x00)
 *   3. Set column high   (0x10)
 *   4. Send page data    (96 bytes, ctrl = 0x40)
 */
void OLED_Flush(void)
{
    uint8_t page;

    for (page = 0; page < OLED_PAGES; page++) {

        // Set page address (0xB0 .. 0xB7)
        oled_write_cmd((uint8_t)(0xB0 | page));

        // Set column address: lower nibble = 0, upper nibble = 0
        oled_write_cmd(0x00);
        oled_write_cmd(0x10);

        // Send 96 bytes of pixel data for this page
        OLED_I2C_Send(OLED_I2C_ADDR, OLED_CTRL_DATA,
                      &g_oled_fb[page * OLED_WIDTH],
                      OLED_WIDTH);
    }
}


// ----------------------------------- Basic drawing functions --------------------------------------

/**
 * Set or clear a single pixel in the frame buffer
 *
 * @param x   x coordinate (0 .. OLED_WIDTH-1)
 * @param y   y coordinate (0 .. OLED_HEIGHT-1)
 * @param on  1 = set (white), 0 = clear (black)
 */
void OLED_SetPixel(uint8_t x, uint8_t y, uint8_t on)
{
    uint16_t idx;
    uint8_t  bp;

    if (x >= OLED_WIDTH || y >= OLED_HEIGHT)
        return;

    idx = (uint16_t)((y >> 3) * OLED_WIDTH) + x;
    bp = y & 0x07;

    if (on) {
        g_oled_fb[idx] |= (uint8_t)(1 << bp);
    } else {
        g_oled_fb[idx] &= (uint8_t)(~(1 << bp));
    }
}


/**
 * Draw a horizontal line segment (also used by font decoder)
 *
 * @param x   start x coordinate
 * @param y   y coordinate
 * @param len length in pixels
 * @param on  1 = set, 0 = clear
 */
void OLED_DrawHLine(uint8_t x, uint8_t y, uint8_t len, uint8_t on)
{
    uint8_t i;
    for (i = 0; i < len; i++) {
        OLED_SetPixel((uint8_t)(x + i), y, on);
    }
}


/**
 * Draw a vertical line segment
 *
 * @param x   x coordinate
 * @param y   start y coordinate
 * @param len length in pixels
 * @param on  1 = set, 0 = clear
 */
void OLED_DrawVLine(uint8_t x, uint8_t y, uint8_t len, uint8_t on)
{
    uint8_t i;
    for (i = 0; i < len; i++)
    {
        OLED_SetPixel(x, (uint8_t)(y + i), on);
    }
}


/**
 * Draw a filled rectangle
 *
 * @param x   top-left x
 * @param y   top-left y
 * @param w   width in pixels
 * @param h   height in pixels
 * @param on  1 = set, 0 = clear
 */
void OLED_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t on)
{
    uint8_t row;
    for (row = 0; row < h; row++)
    {
        OLED_DrawHLine(x, (uint8_t)(y + row), w, on);
    }
}


/**
 * Draw a 1-pixel-wide rectangle frame
 *
 * @param x   top-left x
 * @param y   top-left y
 * @param w   width in pixels
 * @param h   height in pixels
 * @param on  1 = set, 0 = clear
 */
void OLED_DrawFrame(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t on)
{
    if (w == 0 || h == 0)
        return;

    // Top + bottom edges
    OLED_DrawHLine(x, y, w, on);
    OLED_DrawHLine(x, (uint8_t)(y + h - 1), w, on);

    // Left + right edges
    OLED_DrawVLine(x, y, h, on);
    OLED_DrawVLine((uint8_t)(x + w - 1), y, h, on);
}


// ----------------------------------- Advanced drawing functions --------------------------------------

/**
 * Draw a line between two points (Bresenham algorithm)
 *
 * @param x0  start x
 * @param y0  start y
 * @param x1  end x
 * @param y1  end y
 * @param on  1 = set, 0 = clear
 */
void OLED_DrawLine(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t on)
{
    int16_t dx, dy, sx, sy, err, e2;

    dx = (x1 > x0) ? (int16_t)(x1 - x0) : (int16_t)(x0 - x1);
    dy = -((y1 > y0) ? (int16_t)(y1 - y0) : (int16_t)(y0 - y1));

    sx = (x0 < x1) ? 1 : -1;
    sy = (y0 < y1) ? 1 : -1;

    err = dx + dy;

    while (1)
    {
        OLED_SetPixel(x0, y0, on);

        if (x0 == x1 && y0 == y1)
            break;

        e2 = 2 * err;

        if (e2 >= dy) {
            err += dy;
            x0 = (uint8_t)(x0 + sx);
        }

        if (e2 <= dx) {
            err += dx;
            y0 = (uint8_t)(y0 + sy);
        }
    }
}


// ---------------------- Rounded filled rectangle -------------------------

/**
 * Draw a filled quarter-circle corner
 *
 * @param cx       corner arc center x
 * @param cy       corner arc center y
 * @param r        corner radius
 * @param quadrant 0 = top-left, 1 = top-right, 2 = bottom-left, 3 = bottom-right
 * @param on       1 = set, 0 = clear
 */
static void OLED_DrawCornerFill(uint8_t cx, uint8_t cy, uint8_t r, uint8_t quadrant, uint8_t on)
{
    int16_t x = 0, y = (int16_t)r, d = 3 - ((int16_t)r << 1);

    while (x <= y)
    {
        switch (quadrant)
        {
            case 0: // top-left
                OLED_DrawHLine((uint8_t)(cx - y), (uint8_t)(cy - x), (uint8_t)(y + 1), on);
                OLED_DrawHLine((uint8_t)(cx - x), (uint8_t)(cy - y), (uint8_t)(x + 1), on);
                break;

            case 1: // top-right
                OLED_DrawHLine(cx, (uint8_t)(cy - x), (uint8_t)(y + 1), on);
                OLED_DrawHLine(cx, (uint8_t)(cy - y), (uint8_t)(x + 1), on);
                break;

            case 2: // bottom-left
                OLED_DrawHLine((uint8_t)(cx - y), (uint8_t)(cy + x), (uint8_t)(y + 1), on);
                OLED_DrawHLine((uint8_t)(cx - x), (uint8_t)(cy + y), (uint8_t)(x + 1), on);
                break;

            case 3: // bottom-right
                OLED_DrawHLine(cx, (uint8_t)(cy + x), (uint8_t)(y + 1), on);
                OLED_DrawHLine(cx, (uint8_t)(cy + y), (uint8_t)(x + 1), on);
                break;
        }

        if (d < 0)
            d += (x << 2) + 6;
        else
        {
            d += ((x - y) << 2) + 10;
            y--;
        }
        x++;
    }
}


/**
 * Draw a filled rounded rectangle
 */
void OLED_DrawRoundedBox(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t r, uint8_t on)
{
    if (r == 0 || w <= (uint8_t)(r << 1) || h <= (uint8_t)(r << 1))
    {
        OLED_FillRect(x, y, w, h, on);
        return;
    }

    // Center horizontal strip
    OLED_FillRect((uint8_t)(x + r), y, (uint8_t)(w - (r << 1)), h, on);

    // Left vertical strip
    OLED_FillRect(x, (uint8_t)(y + r), r, (uint8_t)(h - (r << 1)), on);

    // Right vertical strip
    OLED_FillRect((uint8_t)(x + w - r), (uint8_t)(y + r), r, (uint8_t)(h - (r << 1)), on);

    // Four rounded corners
    OLED_DrawCornerFill((uint8_t)(x + r),         (uint8_t)(y + r),         r, 0, on);
    OLED_DrawCornerFill((uint8_t)(x + w - r - 1), (uint8_t)(y + r),         r, 1, on);
    OLED_DrawCornerFill((uint8_t)(x + r),         (uint8_t)(y + h - r - 1), r, 2, on);
    OLED_DrawCornerFill((uint8_t)(x + w - r - 1), (uint8_t)(y + h - r - 1), r, 3, on);
}


// ---------------------- Rounded rectangle frame -------------------------

/**
 * Draw a quarter-circle arc (Bresenham circle algorithm)
 */
static void OLED_DrawCornerArc(uint8_t cx, uint8_t cy, uint8_t r, uint8_t quadrant, uint8_t on)
{
    int16_t x = 0;
    int16_t y = (int16_t)r;
    int16_t d = 3 - ((int16_t)r << 1);

    while (x <= y)
    {
        switch (quadrant)
        {
            case 0: // top-left
                OLED_SetPixel((uint8_t)(cx - y), (uint8_t)(cy - x), on);
                OLED_SetPixel((uint8_t)(cx - x), (uint8_t)(cy - y), on);
                break;

            case 1: // top-right
                OLED_SetPixel((uint8_t)(cx + y), (uint8_t)(cy - x), on);
                OLED_SetPixel((uint8_t)(cx + x), (uint8_t)(cy - y), on);
                break;

            case 2: // bottom-left
                OLED_SetPixel((uint8_t)(cx - y), (uint8_t)(cy + x), on);
                OLED_SetPixel((uint8_t)(cx - x), (uint8_t)(cy + y), on);
                break;

            case 3: // bottom-right
                OLED_SetPixel((uint8_t)(cx + y), (uint8_t)(cy + x), on);
                OLED_SetPixel((uint8_t)(cx + x), (uint8_t)(cy + y), on);
                break;
        }

        if (d < 0)
            d += (x << 2) + 6;
        else
        {
            d += ((x - y) << 2) + 10;
            y--;
        }
        x++;
    }
}


/**
 * Draw a rounded rectangle frame (1 pixel wide outline)
 */
void OLED_DrawRoundedFrame(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t r, uint8_t on)
{
    if (r == 0 || w <= (uint8_t)(r << 1) || h <= (uint8_t)(r << 1))
    {
        OLED_DrawFrame(x, y, w, h, on);
        return;
    }

    // Top edge
    OLED_DrawHLine((uint8_t)(x + r), y, (uint8_t)(w - (r << 1)), on);

    // Bottom edge
    OLED_DrawHLine((uint8_t)(x + r), (uint8_t)(y + h - 1), (uint8_t)(w - (r << 1)), on);

    // Left edge
    OLED_DrawVLine(x, (uint8_t)(y + r), (uint8_t)(h - (r << 1)), on);

    // Right edge
    OLED_DrawVLine((uint8_t)(x + w - 1), (uint8_t)(y + r), (uint8_t)(h - (r << 1)), on);

    // Four corner arcs
    OLED_DrawCornerArc((uint8_t)(x + r),         (uint8_t)(y + r),         r, 0, on);
    OLED_DrawCornerArc((uint8_t)(x + w - r - 1), (uint8_t)(y + r),         r, 1, on);
    OLED_DrawCornerArc((uint8_t)(x + r),         (uint8_t)(y + h - r - 1), r, 2, on);
    OLED_DrawCornerArc((uint8_t)(x + w - r - 1), (uint8_t)(y + h - r - 1), r, 3, on);
}


// ---------------------- Text display -------------------------


/**
 * Set the current font for text rendering
 *
 * @param font_buf Pointer to compiled font data (e.g. FONT_Terminus_14)
 */
void OLED_SetFont(const uint8_t *font_buf)
{
    Font_SetType(&g_font, font_buf);
}


/**
 * Draw an ASCII string at the specified position
 *
 * @param x   start x coordinate (0 = left)
 * @param y   start y coordinate (baseline)
 * @param str null-terminated ASCII string
 */
void OLED_DrawASCII(uint8_t x, uint8_t y, const char *str)
{
    Font_DrawStrASCII(&g_font, x, y, str);
}


/**
 * Draw a UTF8-encoded string at the specified position
 *
 * Supports ASCII (1 byte), 2-byte and 3-byte UTF8 sequences.
 * Requires font data with Unicode glyph lookup table.
 *
 * @param x   start x coordinate (0 = left)
 * @param y   start y coordinate (baseline)
 * @param str null-terminated UTF8 string
 */
void OLED_DrawUTF8(uint8_t x, uint8_t y, const char *str)
{
    Font_DrawStrUTF8(&g_font, x, y, str);
}
