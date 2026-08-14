/**
 * font.h -- u8g2 font decoder (monochrome, STM32 adapted)
 *
 * Ported from OLED_IIC reference project (WS51F6240 / C51), adapted for STM32F030.
 * Only supports u8g2 BDF compiled font format (BBX Mode 0).
 *
 * STM32 adaptation notes:
 *   - Removed C51 `code` / `xdata` storage class keywords
 *   - Font decoder directly calls OLED_DrawHLine() to draw pixel rows
 *
 * Font data format (23-byte header):
 *   [0]  glyph_cnt           Number of glyphs
 *   [1]  bbx_mode            0 = BBX mode
 *   [2]  bits_per_0          Background RLE encoding bit count
 *   [3]  bits_per_1          Foreground RLE encoding bit count
 *   [4]  bits_per_char_width  Glyph width bit count
 *   [5]  bits_per_char_height Glyph height bit count
 *   [6]  bits_per_char_x      x offset bit count (signed)
 *   [7]  bits_per_char_y      y offset bit count (signed)
 *   [8]  bits_per_delta_x     Advance width bit count (signed)
 *   [9]  max_char_width       Max glyph width (pixels)
 *   [10] max_char_height      Max glyph height (pixels)
 *   [11] x_offset             Global x offset
 *   [12] y_offset             Global y offset
 *   [13] ascent_A             'A' ascender
 *   [14] descent_g            'g' descender
 *   [15] ascent_para          Paragraph ascender
 *   [16] descent_para         Paragraph descender
 *   [17-18] start_pos_upper_A  Uppercase 'A' lookup table offset
 *   [19-20] start_pos_lower_a  Lowercase 'a' lookup table offset
 *   [21-22] start_pos_unicode  Unicode lookup table offset
 */

#ifndef FONT_H
#define FONT_H

#include <stdint.h>


// -------------------- Font decode structures --------------------

typedef struct {
    const uint8_t *decode_ptr;
    uint8_t  target_x;
    uint8_t  target_y;
    int8_t   x;
    int8_t   y;
    int8_t   glyph_width;
    int8_t   glyph_height;
    uint8_t  decode_bit_pos;
} font_decode_t;


// Font info (parsed from font data header)
typedef struct {
    uint8_t  glyph_cnt;
    uint8_t  bbx_mode;
    uint8_t  bits_per_0;
    uint8_t  bits_per_1;
    uint8_t  bits_per_char_width;
    uint8_t  bits_per_char_height;
    uint8_t  bits_per_char_x;
    uint8_t  bits_per_char_y;
    uint8_t  bits_per_delta_x;
    int8_t   max_char_width;
    int8_t   max_char_height;
    int8_t   x_offset;
    int8_t   y_offset;
    int8_t   ascent_A;
    int8_t   descent_g;
    int8_t   ascent_para;
    int8_t   descent_para;
    uint16_t start_pos_upper_A;
    uint16_t start_pos_lower_a;
    uint16_t start_pos_unicode;
} font_info_t;


// Font main structure
typedef struct {
    const uint8_t *font_type; // Points to font data
    font_decode_t  font_decode;
    font_info_t    font_info;
} font_t;


// Font data
extern const uint8_t FONT_Terminus_14[];
extern const uint8_t FONT_wqi8[];
extern const uint8_t FONT_misc4x6[];
extern const uint8_t FONT_misc5x8[];
extern const uint8_t FONT_misc6x10[];
extern const uint8_t Font_ncenB18[];
extern const uint8_t FONT_DSDigital14B[];
extern const uint8_t FONT_DSDigital16B[];
extern const uint8_t FONT_DSDigital20B[];
// -------------------- Function declarations --------------------

// Initialize font object
void Font_Init(font_t *f);

// Set font
void Font_SetType(font_t *f, const uint8_t *font_buf);

// Get string width
uint8_t Font_GetStrWidth(font_t *f, const char *str);

// Get font height
uint8_t Font_GetHeight(font_t *f);

// Draw ASCII text (y = top of text, y=0 = top of screen)
uint16_t Font_DrawStrASCII(font_t *f, uint8_t x, uint8_t y, const char *str);

// Draw UTF8 (Chinese) text (y = top of text, y=0 = top of screen)
uint16_t Font_DrawStrUTF8(font_t *f, uint8_t x, uint8_t y, const char *str);


#endif // FONT_H
