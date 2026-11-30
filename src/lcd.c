/* lcd.c — sterownik LCD: zewnętrzny układ rodziny TM16xx (3-wire bit-bang na GPIOD) + render.
 *
 * Z RE OFW + potwierdzone na HW 2026-11-28 (probe15/16):
 *  - PA4 = enable płytki LCD (aktywny HIGH). Bez niego sterownik nie reaguje (to był powód
 *    „ciemnego” LCD). PA4=LOW odcina płytkę — używamy do lcd_off() (oszczędność baterii).
 *  - Piny: STB/CS=PD1, CLK=PD2, DIO=PD3; LSB-first, dane ważne na zboczu narastającym CLK,
 *    CS niski przez całą komendę (OFW: e487 / 0x8080 / 0x80af).
 *  - Sekwencja: 0x03 (tryb) → 0x40 (zapis, autoinkrementacja) → 0xC0 + 14 B obrazu
 *    → 0x88|jasność (0..7) = wyświetlacz ON; 0x80 = OFF (OFW: tablica @0xF27E).
 *  - Font cyfr z OFW @0xF19D: segmenty a..g = bity 6..0.
 *  - Obraz składany z bufora LOGICZNEGO (7 B, jak OFW @0x0246..0x024C) tabelą z kompozytora
 *    OFW @0x8179 (1:1) — zweryfikowane na szkle 2026-11-28 (probe18). 7 siatek = bajty parzyste.
 *    Bity 0 siatek i bajty nieparzyste: niepodłączone (probe19).
 */
#include "stm8l052.h"
#include "config.h"
#include "cfg.h"
#include "lcd.h"

#define TM_MODE     0x03
#define TM_DATA_INC 0x40
#define TM_ADDR0    0xC0
#define TM_DISP_ON  0x88
#define TM_DISP_OFF 0x80
#define LCD_IMG_N   14

static uint8_t  s_img[LCD_IMG_N];
static uint8_t  s_lcd_on = 0;

/* font 7-seg z OFW @0xF19D (a..g = bity 6..0); font B OFW @0xF1AE = rot(font A) */
static const uint8_t fontA[10] = {0x7E,0x30,0x6D,0x79,0x33,0x5B,0x5F,0x70,0x7F,0x7B};

/* kompozytor OFW (0x8179): bajt logiczny i, bit k -> (siatka<<3)|bit; siatka g = bajt obrazu 2g */
static const uint8_t lmap[7][7] = {
 /*L0 cyfra1*/ {5<<3|5, 1<<3|5, 4<<3|5, 6<<3|5, 3<<3|5, 2<<3|5, 0<<3|5},
 /*L1 cyfra2*/ {5<<3|6, 1<<3|6, 3<<3|6, 6<<3|6, 4<<3|6, 2<<3|6, 0<<3|6},
 /*L2 cyfra3*/ {5<<3|4, 1<<3|4, 3<<3|4, 5<<3|1, 4<<3|4, 2<<3|4, 0<<3|4},
 /*L3 ikony */ {0<<3|1, 1<<3|1, 2<<3|1, 3<<3|1, 4<<3|1, 6<<3|4, 6<<3|1},
 /*L4 ikony */ {0<<3|2, 1<<3|2, 2<<3|2, 3<<3|2, 4<<3|2, 5<<3|2, 6<<3|2},
 /*L5 ikony */ {0<<3|3, 1<<3|3, 2<<3|3, 3<<3|3, 4<<3|3, 5<<3|3, 6<<3|3},
 /*L6 ikony */ {0<<3|7, 1<<3|7, 2<<3|7, 3<<3|7, 4<<3|7, 5<<3|7, 6<<3|7},
};
#define IC_HALF_R   (6<<3|1)   /* .5 obrócone 180° */
#define IC_DEGC_R   (6<<3|4)   /* °C obrócone 180° */

static uint8_t s_log[7];       /* bufor logiczny (jak OFW 0x0246..0x024C) */

/* obrót 180°: a<->d, b<->e, c<->f (font B OFW = font A po tej permutacji) */
static uint8_t rot(uint8_t s)
{
    uint8_t r = (uint8_t)(s & 0x01);
    if (s & 0x40) r |= 0x08;  if (s & 0x08) r |= 0x40;
    if (s & 0x20) r |= 0x04;  if (s & 0x04) r |= 0x20;
    if (s & 0x10) r |= 0x02;  if (s & 0x02) r |= 0x10;
    return r;
}

static void compose(void)
{
    uint8_t i, k, e, b;
    for (i = 0; i < LCD_IMG_N; i++) s_img[i] = 0;
    for (i = 0; i < 7; i++) {
        b = s_log[i];
        if (g_cfg.flip) {                                /* obrót jak OFW (DAT_0002e6) */
            if (i < 2)       b = rot(s_log[1 - i]);      /* zamiana kolumn cyfr + font B */
            else if (i == 2) b = rot(b);
        }
        for (k = 0; k < 7; k++) if (b & (1 << k)) {
            e = lmap[i][k];
            s_img[(e >> 3) * 2] |= (uint8_t)(1 << (e & 7));
        }
    }
}

static void dly(uint8_t n) { while (n--) nop(); }

static void tm_shift(uint8_t b)
{
    uint8_t i;
    for (i = 0; i < 8; i++) {
        P_ODR(LCD_PORT) &= (uint8_t)~LCD_CLK;
        if (b & 1) P_ODR(LCD_PORT) |= LCD_DATA; else P_ODR(LCD_PORT) &= (uint8_t)~LCD_DATA;
        dly(8);
        P_ODR(LCD_PORT) |= LCD_CLK;     /* dane ważne na zboczu narastającym */
        dly(8);
        b >>= 1;
    }
}
static void tm_cmd(uint8_t c)
{
    P_ODR(LCD_PORT) &= (uint8_t)~LCD_CS; dly(8);
    tm_shift(c);
    P_ODR(LCD_PORT) |= LCD_CS; dly(20);
}
static uint8_t s_bright = LCD_BRIGHT;   /* 0..7 bieżąca jasność (menu J, wygaszanie) */

static void tm_flush(void)
{
    uint8_t i;
    compose();
    tm_cmd(TM_MODE);            /* jak OFW (0x813F): tryb przy KAŻDYM odświeżeniu — sterownik
                                 * wraca sam po resecie od spadku napięcia (np. przy pracy silnika) */
    tm_cmd(TM_DATA_INC);
    P_ODR(LCD_PORT) &= (uint8_t)~LCD_CS; dly(8);
    tm_shift(TM_ADDR0);
    for (i = 0; i < LCD_IMG_N; i++) tm_shift(s_img[i]);
    P_ODR(LCD_PORT) |= LCD_CS; dly(20);
    tm_cmd((uint8_t)(TM_DISP_ON | s_bright));
}

void lcd_init(void)
{
    /* PA4 enable płytki LCD: wyjście, na razie LOW (lcd_on włącza) */
    P_ODR(LCD_EN_PORT) &= (uint8_t)~LCD_EN_PIN;
    P_DDR(LCD_EN_PORT) |= LCD_EN_PIN; P_CR1(LCD_EN_PORT) |= LCD_EN_PIN;
    /* linie sterownika: wyjścia push-pull fast, w stanie off LOW (brak zasilania wstecznego) */
    P_ODR(LCD_PORT) &= (uint8_t)~(LCD_CS | LCD_CLK | LCD_DATA);
    P_DDR(LCD_PORT) |= (LCD_CS | LCD_CLK | LCD_DATA);
    P_CR1(LCD_PORT) |= (LCD_CS | LCD_CLK | LCD_DATA);
    P_CR2(LCD_PORT) |= (LCD_CS | LCD_CLK | LCD_DATA);
}

void lcd_on(void)
{
    uint16_t t;
    if (s_lcd_on) return;
    P_ODR(LCD_EN_PORT) |= LCD_EN_PIN;                       /* zasil płytkę */
    P_ODR(LCD_PORT) |= (LCD_CS | LCD_CLK | LCD_DATA);        /* idle HIGH */
    for (t = 0; t < 20000; t++) nop();                       /* rozruch sterownika (~ms) */
    tm_cmd(TM_MODE);
    s_lcd_on = 1;
    tm_flush();
}

void lcd_off(void)
{
    if (!s_lcd_on) return;
    tm_cmd(TM_DISP_OFF);
    P_ODR(LCD_PORT) &= (uint8_t)~(LCD_CS | LCD_CLK | LCD_DATA); /* bez zasilania wstecznego */
    P_ODR(LCD_EN_PORT) &= (uint8_t)~LCD_EN_PIN;                 /* odetnij płytkę */
    s_lcd_on = 0;
}

uint8_t lcd_is_on(void) { return s_lcd_on; }

void lcd_set_bright(uint8_t n)
{
    if (n > 7) n = 7;
    if (n == s_bright) return;
    s_bright = n;
    if (s_lcd_on) tm_cmd((uint8_t)(TM_DISP_ON | s_bright));
}

void lcd_clear(void) { uint8_t i; for (i = 0; i < 7; i++) s_log[i] = 0; }
void lcd_all(void)   { uint8_t i; for (i = 0; i < 7; i++) s_log[i] = 0x7F; }

void lcd_icon(uint8_t ic)
{
    if (g_cfg.flip) {                       /* °C i .5 mają osobne segmenty obrócone */
        if (ic == IC_DEGC) ic = IC_DEGC_R;
        else if (ic == IC_HALF) ic = IC_HALF_R;
    }
    s_log[ic >> 3] |= (uint8_t)(1 << (ic & 7));
}

void lcd_glyph(uint8_t pos, uint8_t seg) { if (pos < 3) s_log[pos] = seg; }
void lcd_digit(uint8_t pos, uint8_t d)   { lcd_glyph(pos, fontA[d % 10]); }

void lcd_num2(uint8_t v, uint8_t lead0)
{
    if (v > 99) v = 99;
    if (v >= 10 || lead0) lcd_digit(0, (uint8_t)(v / 10)); else lcd_glyph(0, G_BLANK);
    lcd_digit(1, (uint8_t)(v % 10));
}

void lcd_temp(int16_t t)
{
    if (t < 0) t = 0;                       /* brak wolnego znaku minus na szkle */
    lcd_num2((uint8_t)(t / 10), 0);
    if ((t % 10) >= 5) lcd_icon(IC_HALF);
    lcd_icon(IC_DEGC);
}

void lcd_show(void) { if (s_lcd_on) tm_flush(); }
