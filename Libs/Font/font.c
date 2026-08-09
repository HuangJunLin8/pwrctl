/**
 * font.c -- u8g2 font decoder implementation (monochrome, STM32 adapted)
 *
 * Ported from OLED_IIC reference project (WS51F6240 / C51), adapted for STM32F030.
 */

#include "font.h"
#include "oled_disp.h"

// ---------------------------------------- Font data parsing ----------------------------------------

// Read a byte
static uint8_t font_read_byte(const uint8_t *p)
{
    return *p;
}


// Read a word (big-endian)
static uint16_t font_read_word(const uint8_t *p)
{
    uint16_t v;
    v  = (uint16_t)(*p) << 8;
    p++;
    v += *p;
    return v;
}


// Parse font info header (23 bytes)
static void font_read_info(font_info_t *info, const uint8_t *buf)
{
    info->glyph_cnt          = font_read_byte(buf + 0);
    info->bbx_mode           = font_read_byte(buf + 1);
    info->bits_per_0         = font_read_byte(buf + 2);
    info->bits_per_1         = font_read_byte(buf + 3);
    info->bits_per_char_width  = font_read_byte(buf + 4);
    info->bits_per_char_height = font_read_byte(buf + 5);
    info->bits_per_char_x    = font_read_byte(buf + 6);
    info->bits_per_char_y    = font_read_byte(buf + 7);
    info->bits_per_delta_x   = font_read_byte(buf + 8);
    info->max_char_width     = (int8_t)font_read_byte(buf + 9);
    info->max_char_height    = (int8_t)font_read_byte(buf + 10);
    info->x_offset           = (int8_t)font_read_byte(buf + 11);
    info->y_offset           = (int8_t)font_read_byte(buf + 12);
    info->ascent_A           = (int8_t)font_read_byte(buf + 13);
    info->descent_g          = (int8_t)font_read_byte(buf + 14);
    info->ascent_para        = (int8_t)font_read_byte(buf + 15);
    info->descent_para       = (int8_t)font_read_byte(buf + 16);
    info->start_pos_upper_A  = font_read_word(buf + 17);
    info->start_pos_lower_a  = font_read_word(buf + 19);
    info->start_pos_unicode  = font_read_word(buf + 21);
}


// Read unsigned integer from bitstream
static uint8_t font_decode_get_unsigned_bits(font_decode_t *f, uint8_t cnt)
{
    uint8_t val;
    uint8_t bit_pos, bit_pos_plus_cnt;

    bit_pos = f->decode_bit_pos;
    bit_pos_plus_cnt = bit_pos + cnt;

    val = font_read_byte(f->decode_ptr);
    val >>= bit_pos;

    if (bit_pos_plus_cnt >= 8) {
        f->decode_ptr++;
        val |= font_read_byte(f->decode_ptr) << (8 - bit_pos);
        bit_pos_plus_cnt -= 8;
    }
    val &= (1U << cnt) - 1;
    f->decode_bit_pos = bit_pos_plus_cnt;
    return val;
}


// Read signed integer from bitstream
static int8_t font_decode_get_signed_bits(font_decode_t *f, uint8_t cnt)
{
    int8_t v;
    v = (int8_t)font_decode_get_unsigned_bits(f, cnt);
    v -= (1 << (cnt - 1));
    return v;
}


// Prepare to decode a glyph
static void font_setup_decode(font_t *f, const uint8_t *glyph_buf)
{
    f->font_decode.decode_ptr      = glyph_buf;
    f->font_decode.decode_bit_pos  = 0;
    f->font_decode.glyph_width     = (int8_t)font_decode_get_unsigned_bits(
        &f->font_decode, f->font_info.bits_per_char_width);
    f->font_decode.glyph_height    = (int8_t)font_decode_get_unsigned_bits(
        &f->font_decode, f->font_info.bits_per_char_height);
}


/**
 * Draw a segment of RLE-encoded pixel rows
 * Directly calls OLED_DrawHLine() -- avoids function pointer overhead on M0
 */
static void font_decode_len(font_t *f, uint8_t len, uint8_t is_foreground)
{
    font_decode_t *decode;
    uint8_t cnt, rem, current;

    decode = &f->font_decode;
    cnt = len;

    for (;;) {
        rem = (uint8_t)decode->glyph_width - (uint8_t)decode->x;
        current = (cnt < rem) ? cnt : rem;

        // Directly call display driver
        OLED_DrawHLine(
            (uint8_t)(decode->target_x + decode->x),
            (uint8_t)(decode->target_y + decode->y),
            current,
            is_foreground
        );

        if (cnt < rem)
            break;

        cnt -= rem;
        decode->x = 0;
        decode->y++;
    }
    decode->x = (int8_t)((uint8_t)decode->x + cnt);
}


// Decode a complete glyph
static int8_t font_decode_glyph(font_t *f, const uint8_t *glyph_buf)
{
    font_decode_t *decode;
    int8_t x, y, d;
    int8_t h;
    uint8_t a, b, cont;

    decode = &f->font_decode;
    font_setup_decode(f, glyph_buf);

    x = font_decode_get_signed_bits(decode, f->font_info.bits_per_char_x);
    y = font_decode_get_signed_bits(decode, f->font_info.bits_per_char_y);
    d = font_decode_get_signed_bits(decode, f->font_info.bits_per_delta_x);
    h = decode->glyph_height;

    if (decode->glyph_width > 0) {
        decode->target_x += x;
        decode->target_y -= h + y;
        decode->x = 0;
        decode->y = 0;

        for (;;) {
            a = font_decode_get_unsigned_bits(decode, f->font_info.bits_per_0);
            b = font_decode_get_unsigned_bits(decode, f->font_info.bits_per_1);

            do {
                font_decode_len(f, a, 0); // background
                font_decode_len(f, b, 1); // foreground
                cont = font_decode_get_unsigned_bits(decode, 1);
            } while (cont != 0);

            if (decode->y >= h)
                break;
        }
    }
    return d;
}


/**
 * Lookup glyph data for a given character
 *
 * @param f        Font object
 * @param encoding ASCII character encoding (0-255)
 * @return Pointer to glyph data, NULL if not found
 */
static const uint8_t *font_get_glyph_data(font_t *f, uint16_t encoding)
{
    const uint8_t *font_data;
    uint8_t  len;
    uint8_t  ch;

    font_data = f->font_type + 23; // skip 23-byte header

    // Only supports ASCII (< 256)
    if (encoding > 255)
        return (const uint8_t *)0;

    // Jump to corresponding section
    if (encoding >= 'a') {
        font_data += f->font_info.start_pos_lower_a;
    } else if (encoding >= 'A') {
        font_data += f->font_info.start_pos_upper_A;
    }

    // Linear search for glyph
    for (;;) {
        len = font_read_byte(font_data + 1);
        if (len == 0)
            break;

        ch = font_read_byte(font_data);
        if (ch == (uint8_t)encoding) {
            return font_data + 2; // skip [encoding, length]
        }
        font_data += len;
    }

    return (const uint8_t *)0;
}

// ---------------------------------------- Font drawing ----------------------------------------

/**
 * Initialize font object
 *
 * @param f Font object pointer
 */
void Font_Init(font_t *f)
{
    uint8_t i;
    uint8_t *p;

    p = (uint8_t *)f;
    for (i = 0; i < sizeof(font_t); i++) {
        p[i] = 0;
    }
}


/**
 * Set font type
 *
 * @param f        Font object pointer
 * @param font_buf Font data buffer
 */
void Font_SetType(font_t *f, const uint8_t *font_buf)
{
    if (f->font_type != font_buf) {
        f->font_type = font_buf;
        font_read_info(&f->font_info, font_buf);
    }
}


/**
 * Draw ASCII string
 *
 * @param f    Font object
 * @param x    Start x coordinate
 * @param y    Start y coordinate (top of text; y=0 = top of screen)
 * @param str  ASCII string (null-terminated)
 * @return Total width drawn (pixels)
 */
uint16_t Font_DrawStrASCII(font_t *f, uint8_t x, uint8_t y, const char *str)
{
    uint16_t sum;
    uint8_t  encoding;
    const char *s;
    const uint8_t *glyph;
    int8_t delta;

    sum = 0;
    s = str;

    // y 为文字顶部 (等价 u8g2 SetFontPosTop): 内部 target_y 先加 ascent,
    // 经 font_decode_glyph 的 target_y -= (gh+gy) 后, 字形盒顶边正好落在 y 处
    y = (uint8_t)(y + f->font_info.ascent_A);

    while (*s != '\0') {
        encoding = (uint8_t)(*s);
        s++;

        f->font_decode.target_x = x;
        f->font_decode.target_y = y;

        glyph = font_get_glyph_data(f, encoding);
        if (glyph != (const uint8_t *)0) {
            delta = font_decode_glyph(f, glyph);
            x     = (uint8_t)(x + delta);
            sum   = (uint16_t)(sum + (uint16_t)(uint8_t)delta);
        }
    }
    return sum;
}



/**
 * Get next UTF8 character encoding
 *
 * @param s String pointer
 * @return Unicode encoding, 0xFFFE on error
 */
static uint16_t font_utf8_next(const char **s)
{
    uint8_t c;
    uint8_t c2;
    uint8_t c3;

    c = (uint8_t)**s;
    (*s)++;

    if (c < 0x80)
    {
        return c;
    }

    // Two-byte UTF8
    if ((c & 0xe0) == 0xc0)
    {
        c2 = (uint8_t)**s & 0x3f;
        (*s)++;

        return (uint16_t)(((uint16_t)(c & 0x1f) << 6) | c2);
    }

    // Three-byte UTF8
    if ((c & 0xf0) == 0xe0)
    {
        c2 = (uint8_t)**s & 0x3f;
        (*s)++;

        c3 = (uint8_t)**s & 0x3f;
        (*s)++;

        return (uint16_t)(((uint16_t)(c & 0x0f) << 12) | ((uint16_t)c2 << 6) | c3);
    }

    return 0xfffe;
}



/**
 * Draw UTF8 string
 *
 * @param f        Font object
 * @param x        Start x coordinate
 * @param y        Start y coordinate (top of text; y=0 = top of screen)
 * @param str      UTF8 string (null-terminated)
 * @return Total width drawn (pixels)
 */
uint16_t Font_DrawStrUTF8(font_t *f, uint8_t x, uint8_t y, const char *str)
{
    uint16_t sum;
    uint16_t encoding;
    const char *s;
    const uint8_t *glyph;
    int8_t delta;

    sum = 0;
    s = str;

    // y 为文字顶部 (等价 u8g2 SetFontPosTop): 内部 target_y 先加 ascent,
    // 经 font_decode_glyph 的 target_y -= (gh+gy) 后, 字形盒顶边正好落在 y 处
    y = (uint8_t)(y + f->font_info.ascent_A);

    while (*s != '\0')
    {
        encoding = font_utf8_next(&s);

        if (encoding == 0xFFFF)
            break;

        if (encoding == 0xFFFE)
            continue;

        f->font_decode.target_x = x;
        f->font_decode.target_y = y;

        glyph = font_get_glyph_data(f, encoding);

        if (glyph != (const uint8_t *)0)
        {
            delta = font_decode_glyph(f, glyph);

            x = (uint8_t)(x + delta);
            sum = (uint16_t)(sum + (uint16_t)(uint8_t)delta);
        }
    }

    return sum;
}


/**
 * Get pixel width of string
 */
uint8_t Font_GetStrWidth(font_t *f, const char *str)
{
    uint8_t width;
    const char *s;
    const uint8_t *glyph;
    int8_t d;

    width = 0;
    s = str;

    while (*s != '\0') {
        glyph = font_get_glyph_data(f, (uint16_t)(uint8_t)(*s));
        s++;

        if (glyph != (const uint8_t *)0) {
            font_setup_decode(f, glyph);
            // skip x
            font_decode_get_signed_bits(&f->font_decode,
                                        f->font_info.bits_per_char_x);
            // skip y
            font_decode_get_signed_bits(&f->font_decode,
                                        f->font_info.bits_per_char_y);
            // read delta_x
            d = font_decode_get_signed_bits(&f->font_decode,
                                            f->font_info.bits_per_delta_x);
            width = (uint8_t)(width + (uint8_t)d);
        }
    }
    return width;
}


/**
 * Get font height (pixels)
 */
uint8_t Font_GetHeight(font_t *f)
{
    return (uint8_t)f->font_info.max_char_height;
}
