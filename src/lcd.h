/* lcd.h — sterownik LCD (TM16xx 3-wire, enable PA4) + render (mapowanie segmentów do zrobienia). */
#ifndef LCD_H
#define LCD_H
#include <stdint.h>
void lcd_init(void);
void lcd_render(void);
void lcd_on(void);
void lcd_off(void);
void lcd_activity(void);   /* wybudź LCD (dotknięcie przycisku) */
void lcd_show_count(uint8_t n);  /* wyświetl cyfrę (odliczanie startowe) */
#endif
