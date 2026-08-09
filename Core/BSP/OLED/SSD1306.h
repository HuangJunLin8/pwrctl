#ifndef OLED_U8G2_SSD1306_H
#define OLED_U8G2_SSD1306_H

void OLED_Init(void);
void OLED_DrawString(int x, int y, const char *str);
void OLED_Clear(void);
void OLED_Update(void);

#endif //OLED_U8G2_SSD1306_H
