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
 * ⚠️ Mapowanie bitów obrazu → fizyczne segmenty: PLACEHOLDER (OFW składa obraz z bufora
 *    logicznego @0x0246 kodem @0x82xx — do zdekodowania albo do zmapowania na szkle).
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

/* font 7-seg z OFW (@0xF19D): a..g = bity 6..0 */
static const uint8_t seg7[10] = {
    0x7E,0x30,0x6D,0x79,0x33,0x5B,0x5F,0x70,0x7F,0x7B
};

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

/* wyświetl pojedynczą cyfrę (odliczanie startowe); pozycja cyfry PLACEHOLDER */
void lcd_show_count(uint8_t n)
{
    uint8_t i;
    s_idle = 0;
    for (i = 0; i < LCD_IMG_N; i++) s_img[i] = 0;
    s_img[1] = seg7[n % 10];
    if (s_lcd_on) tm_flush(); else lcd_on();
}

/* render pod layout Moes ZTRV-368: 2 duże cyfry temperatury + .5 + °C + ikony.
 * Pozycje w obrazie (bajty/bity) PLACEHOLDER — do zmapowania. */
void lcd_render(void)
{
    int16_t t = ntc_get_temp();          /* ×10 °C */
    uint8_t neg = 0, whole, half, dt, du, icons, i;

    if (s_idle >= LCD_IDLE_TICKS) { lcd_off(); return; }   /* wygaszony — nie odświeżaj */
    s_idle++;
    if (!s_lcd_on) return;

    if (t < 0) { neg = 1; t = -t; }
    half  = (uint8_t)((t % 10) >= 5);
    whole = (uint8_t)(t / 10);
    dt = (uint8_t)((whole / 10) % 10);
    du = (uint8_t)(whole % 10);

    icons = 0;
    if (neg)                                icons |= 0x01;  /* minus */
    if (half)                               icons |= 0x02;  /* .5 */
    if (battery_get_pct() < 15)             icons |= 0x04;  /* słaba bateria */
    if (uart_net_joined())                  icons |= 0x08;  /* sieć Zigbee */
    if (thermostat_get_mode() == MODE_AUTO) icons |= 0x10;  /* domek / auto */
    if (motor_get_fault() != MF_OK)         icons |= 0x20;  /* błąd */
    if (thermostat_window_open())           icons |= 0x40;  /* otwarte okno */

    for (i = 0; i < LCD_IMG_N; i++) s_img[i] = 0;
    s_img[0] = seg7[dt];
    s_img[1] = seg7[du];
    s_img[2] = icons;
    tm_flush();
}
