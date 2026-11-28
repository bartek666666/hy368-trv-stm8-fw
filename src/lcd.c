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
#include "ntc.h"
#include "battery.h"
#include "motor.h"
#include "thermostat.h"
#include "uart_tuya.h"
#include "lcd.h"

#define TM_MODE     0x03
#define TM_DATA_INC 0x40
#define TM_ADDR0    0xC0
#define TM_DISP_ON  0x88
#define TM_DISP_OFF 0x80
#define LCD_IMG_N   14

static uint8_t  s_img[LCD_IMG_N];
static uint8_t  s_lcd_on = 0;
static uint16_t s_idle   = 0;   /* ticki render od ostatniej aktywności */

/* fonty 7-seg z OFW: A @0xF19D (normalny, a..g = bity 6..0), B @0xF1AE (obrót 180°) */
static const uint8_t fontA[10] = {0x7E,0x30,0x6D,0x79,0x33,0x5B,0x5F,0x70,0x7F,0x7B};
static const uint8_t fontB[10] = {0x7E,0x06,0x6D,0x4F,0x17,0x5B,0x7B,0x0E,0x7F,0x5F};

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
/* ikony (bajt logiczny<<3 | bit) — zmapowane na szkle Moes ZTRV-368 (probe18) */
#define IC_M        (3<<3|0)   /* "m" */
#define IC_WRENCH   (3<<3|1)   /* klucz */
#define IC_DEGC     (3<<3|2)   /* °C */
#define IC_FBAR     (3<<3|3)   /* kreska zamieniająca °C w °F */
#define IC_HALF     (3<<3|4)   /* małe .5 */
#define IC_BATLOW   (3<<3|5)   /* niska bateria */
#define IC_VALVE    (3<<3|6)   /* zawór */
#define IC_HOME     (4<<3|1)   /* domek — podpis pola dotykowego MODE */
#define IC_MINUS    (4<<3|2)   /* "-" — podpis pola dotykowego */
#define IC_PLUS     (4<<3|5)   /* "+" — podpis pola dotykowego */
#define IC_ECO      (5<<3|0)   /* dwie okrągłe strzałki */
#define IC_PLANE    (5<<3|1)   /* samolot */
#define IC_H        (5<<3|2)   /* "h" */
#define IC_WINDOW   (5<<3|3)   /* okno */
#define IC_LOCK     (5<<3|4)   /* "b" + palec (blokada?) */
#define IC_SET      (5<<3|5)   /* SET */
#define IC_NET      (5<<3|6)   /* sieć */
#define IC_HALF_R   (6<<3|1)   /* .5 obrócone 180° */
#define IC_DEGC_R   (6<<3|4)   /* °C obrócone 180° */

static uint8_t s_log[7];       /* bufor logiczny (jak OFW 0x0246..0x024C) */

static void icon(uint8_t ic) { s_log[ic >> 3] |= (uint8_t)(1 << (ic & 7)); }

static void compose(void)
{
    uint8_t i, k, e, b;
    for (i = 0; i < LCD_IMG_N; i++) s_img[i] = 0;
    for (i = 0; i < 7; i++) {
        b = s_log[i];
#if LCD_FLIP
        if (i < 2) b = s_log[1 - i];                     /* obrót: zamiana kolumn cyfr 1/2 (OFW) */
#endif
        for (k = 0; k < 7; k++) if (b & (1 << k)) {
            e = lmap[i][k];
            s_img[(e >> 3) * 2] |= (uint8_t)(1 << (e & 7));
        }
    }
}
#if LCD_FLIP
static uint8_t digit(uint8_t d) { return fontB[d % 10]; }
#define IC_HALF_X IC_HALF_R
#define IC_DEGC_X IC_DEGC_R
#else
static uint8_t digit(uint8_t d) { return fontA[d % 10]; }
#define IC_HALF_X IC_HALF
#define IC_DEGC_X IC_DEGC
#endif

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
static void tm_flush(void)
{
    uint8_t i;
    compose();
    tm_cmd(TM_DATA_INC);
    P_ODR(LCD_PORT) &= (uint8_t)~LCD_CS; dly(8);
    tm_shift(TM_ADDR0);
    for (i = 0; i < LCD_IMG_N; i++) tm_shift(s_img[i]);
    P_ODR(LCD_PORT) |= LCD_CS; dly(20);
    tm_cmd((uint8_t)(TM_DISP_ON | LCD_BRIGHT));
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
    lcd_on();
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

void lcd_activity(void) { s_idle = 0; lcd_on(); }   /* dotknięcie przycisku -> wybudź LCD */

/* odliczanie startowe: cyfra na dużej pozycji jedności + SET */
void lcd_show_count(uint8_t n)
{
    uint8_t i;
    s_idle = 0;
    for (i = 0; i < 7; i++) s_log[i] = 0;
    s_log[1] = digit(n);
    icon(IC_SET); icon(IC_MINUS); icon(IC_PLUS); icon(IC_HOME);
    if (s_lcd_on) tm_flush(); else lcd_on();
}

/* render: 2 duże cyfry temperatury + .5 + °C + ikony stanu */
void lcd_render(void)
{
    int16_t t = ntc_get_temp();          /* ×10 °C */
    uint8_t whole, i;

    if (s_idle >= LCD_IDLE_TICKS) { lcd_off(); return; }   /* wygaszony — nie odświeżaj */
    s_idle++;
    if (!s_lcd_on) return;

    for (i = 0; i < 7; i++) s_log[i] = 0;
    if (t < 0) t = -t;                                   /* brak wolnego znaku minus na szkle */
    whole = (uint8_t)(t / 10);
    if (whole > 99) whole = 99;
    if (whole >= 10) s_log[0] = digit(whole / 10);       /* bez zera wiodącego */
    s_log[1] = digit(whole);
    if ((t % 10) >= 5) icon(IC_HALF_X);
    icon(IC_DEGC_X);

    if (battery_get_pct() < 15)                    icon(IC_BATLOW);
    if (uart_net_joined())                         icon(IC_NET);
    if (thermostat_window_open())                  icon(IC_WINDOW);
    icon(IC_MINUS); icon(IC_PLUS); icon(IC_HOME);                    /* podpisy pól dotykowych */
    if (thermostat_get_mode() == MODE_MANUAL_POS)  icon(IC_M);       /* ręczna pozycja z HA */
    if (motor_is_busy())                           icon(IC_VALVE);
    if (motor_get_fault() != MF_OK)                icon(IC_WRENCH);
    tm_flush();
}
