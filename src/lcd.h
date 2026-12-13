/* lcd.h — sterownik LCD (TM16xx 3-wire, enable PA4) + API rysowania na buforze logicznym.
 * Logika ekranów/menu: ui.c. */
#ifndef LCD_H
#define LCD_H
#include <stdint.h>

/* ikony: (bajt logiczny << 3) | bit — mapa ze szkła Moes ZTRV-368 (probe18) + legenda instrukcji HY368 */
#define IC_M        (3<<3|0)   /* "m" (minuty — zarezerwowane pod zegar) */
#define IC_KEYLOCK  (3<<3|1)   /* klucz = blokada klawiatury (child lock) */
#define IC_DEGC     (3<<3|2)   /* °C */
#define IC_FBAR     (3<<3|3)   /* kreska zamieniająca °C w °F */
#define IC_HALF     (3<<3|4)   /* małe .5 */
#define IC_BATLOW   (3<<3|5)   /* niska bateria */
#define IC_VALVE    (3<<3|6)   /* zawór (status) */
#define IC_HOME     (4<<3|1)   /* domek — podpis pola dotykowego MODE */
#define IC_MINUS    (4<<3|2)   /* "-" — podpis pola dotykowego */
#define IC_PLUS     (4<<3|5)   /* "+" — podpis pola dotykowego */
#define IC_AUTO     (5<<3|0)   /* dwie okrągłe strzałki = tryb automatyczny */
#define IC_PLANE    (5<<3|1)   /* samolot = urlop (nieużywane) */
#define IC_H        (5<<3|2)   /* "h" (godziny — zarezerwowane pod zegar) */
#define IC_WINDOW   (5<<3|3)   /* otwarte okno */
#define IC_BOOST    (5<<3|4)   /* "b" + palec = BOOST */
#define IC_SET      (5<<3|5)   /* SET (menu ustawień) */
#define IC_NET      (5<<3|6)   /* sieć Zigbee */

/* glify 7-seg (a..g = bity 6..0, orientacja normalna) */
#define G_BLANK 0x00
#define G_MINUS 0x01
#define G_A     0x77
#define G_d     0x3D
#define G_E     0x4F
#define G_L      0x0E   /* d e f */
#define G_P     0x67
#define G_n     0x15   /* c e g */
#define G_F     0x47   /* a e f g */
#define G_J     0x3C   /* b c d e */
#define G_b     0x1F   /* c d e f g */
#define G_U     0x3E   /* b c d e f */
#define G_o     0x1D   /* c d e g */

void    lcd_init(void);
void    lcd_on(void);
void    lcd_off(void);
uint8_t lcd_is_on(void);
void    lcd_set_bright(uint8_t n);             /* jasność 0..7 (od razu, gdy włączony) */

void lcd_clear(void);                         /* wyczyść bufor */
void lcd_all(void);                           /* wszystkie segmenty (test startowy) */
void lcd_icon(uint8_t ic);                    /* zapal ikonę (°C/.5 same obracają się przy flip) */
void lcd_glyph(uint8_t pos, uint8_t seg);     /* pos 0/1 = duże cyfry (lewa/prawa), 2 = mała */
void lcd_digit(uint8_t pos, uint8_t d);       /* cyfra 0..9 */
void lcd_num2(uint8_t v, uint8_t lead0);      /* 0..99 na dużych cyfrach */
void lcd_temp(int16_t t_x10);                 /* temperatura ×10: 2 cyfry + .5 + °C */
void lcd_show(void);                          /* wyślij bufor do sterownika (gdy włączony) */

#endif
