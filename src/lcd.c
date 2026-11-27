/* lcd.c — sterownik HT1621 (3-wire bit-bang na GPIOD) + render.
 * Protokół i kierunek bitów (LSB-first, latch na zboczu narast. CLK) z RE stocku.
 * Mapowanie segment->piksel PLACEHOLDER — do zdjęcia empirycznie na szkle.
 */
#include "stm8l052.h"
#include "config.h"
#include "ntc.h"
#include "battery.h"
#include "motor.h"
#include "thermostat.h"
#include "uart_tuya.h"
#include "lcd.h"

/* --- HT1621 komendy --- */
#define HT_SYS_EN  0x01
#define HT_LCD_OFF 0x02
#define HT_LCD_ON  0x03
#define HT_BIAS13  0x29   /* 1/3 bias, 4 commons */
#define HT_RC256K  0x18

static uint8_t  s_lcd_on = 1;
static uint16_t s_idle   = 0;   /* ticki render od ostatniej aktywności */

static void clk_pulse(void){ P_ODR(LCD_PORT)&=~LCD_CLK; nop(); P_ODR(LCD_PORT)|=LCD_CLK; }
static void send_bits_lsb(uint8_t v, uint8_t n)
{
    uint8_t i;
    for (i=0;i<n;i++){
        if (v&1) P_ODR(LCD_PORT)|=LCD_DATA; else P_ODR(LCD_PORT)&=~LCD_DATA;
        clk_pulse();
        v>>=1;
    }
}
static void send_bits_msb(uint8_t v, uint8_t n)
{
    uint8_t i;
    for (i=0;i<n;i++){
        if (v&0x80) P_ODR(LCD_PORT)|=LCD_DATA; else P_ODR(LCD_PORT)&=~LCD_DATA;
        clk_pulse();
        v<<=1;
    }
}
static void ht_command(uint8_t cmd)
{
    P_ODR(LCD_PORT)&=~LCD_CS;
    send_bits_msb(0x80,3);          /* 100 = tag komendy */
    send_bits_msb(cmd,8);
    send_bits_msb(0x00,1);          /* bit don't-care */
    P_ODR(LCD_PORT)|=LCD_CS;
}
static void ht_write_nibble(uint8_t addr, uint8_t data)
{
    P_ODR(LCD_PORT)&=~LCD_CS;
    send_bits_msb(0xA0,3);          /* 101 = tag zapisu */
    send_bits_msb((uint8_t)(addr<<2),6);
    send_bits_lsb(data,4);          /* dane nibble LSB-first (z RE) */
    P_ODR(LCD_PORT)|=LCD_CS;
}

/* font 7-seg: bity a..g w nibble/bajcie (placeholder mapowania segmentów) */
static const uint8_t seg7[10] = {
    0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F
};

void lcd_on(void)  { if (!s_lcd_on) { ht_command(HT_LCD_ON);  s_lcd_on = 1; } }
void lcd_off(void) { if ( s_lcd_on) { ht_command(HT_LCD_OFF); s_lcd_on = 0; } }
void lcd_activity(void) { s_idle = 0; lcd_on(); }   /* dotknięcie przycisku -> wybudź LCD */

/* wyświetl pojedynczą cyfrę (odliczanie startowe); adresy segmentów placeholder */
void lcd_show_count(uint8_t n)
{
    uint8_t s = seg7[n % 10];
    s_idle = 0; lcd_on();
    ht_write_nibble(2, s & 0x0F);
    ht_write_nibble(3, s >> 4);
    ht_write_nibble(0, 0); ht_write_nibble(1, 0);   /* pola cyfr dziesiątek — puste */
    ht_write_nibble(4, 0); ht_write_nibble(5, 0);
}

void lcd_init(void)
{
    P_ODR(LCD_PORT)|=LCD_CS;
    ht_command(HT_SYS_EN);
    ht_command(HT_RC256K);
    ht_command(HT_BIAS13);
    ht_command(HT_LCD_ON);
}

/* render pod layout Moes ZTRV-368: 2 duże cyfry temperatury + .5 (pół stopnia)
 * + °C + ikony (sieć / bateria / tryb-domek / okno / błąd).
 * Adresy segmentów (ht_write_nibble) PLACEHOLDER — do zdjęcia empirycznie na szkle. */
void lcd_render(void)
{
    int16_t t = ntc_get_temp();          /* ×10 °C */
    uint8_t neg = 0, whole, half, dt, du, icons;

    if (s_idle >= LCD_IDLE_TICKS) { lcd_off(); return; }   /* wygaszony — nie odświeżaj */
    s_idle++;

    if (t < 0) { neg = 1; t = -t; }
    half  = (uint8_t)((t % 10) >= 5);    /* pół stopnia -> ikona .5 */
    whole = (uint8_t)(t / 10);
    dt = (uint8_t)((whole / 10) % 10);   /* dziesiątki */
    du = (uint8_t)(whole % 10);          /* jedności */

    /* dwie duże cyfry temperatury */
    ht_write_nibble(0, seg7[dt] & 0x0F);
    ht_write_nibble(1, seg7[dt] >> 4);
    ht_write_nibble(2, seg7[du] & 0x0F);
    ht_write_nibble(3, seg7[du] >> 4);

    /* ikony (osobne adresy segmentów, placeholder) */
    icons = 0;
    if (neg)                                icons |= 0x01;  /* minus */
    if (half)                               icons |= 0x02;  /* .5 */
    if (battery_get_pct() < 15)             icons |= 0x04;  /* słaba bateria */
    if (uart_net_joined())                  icons |= 0x08;  /* sieć Zigbee */
    if (thermostat_get_mode() == MODE_AUTO) icons |= 0x10;  /* domek / auto */
    if (motor_get_fault() != MF_OK)         icons |= 0x20;  /* błąd */
    if (thermostat_window_open())           icons |= 0x40;  /* otwarte okno */
    ht_write_nibble(4, icons & 0x0F);
    ht_write_nibble(5, icons >> 4);
    ht_write_nibble(6, 0x01);            /* °C — stały segment (placeholder) */
}
