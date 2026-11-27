/* probe1b_diag.c — diagnostyka: dlaczego probe1 resetuje się w kółko (seq utknął na 1).
 * Zmiany vs probe1:
 *  - sim na starcie (maska przerwań — test hipotezy spurious IRQ -> wektor -> reset)
 *  - trwały licznik resetów w EEPROM[0] (read-modify-write; rośnie => pętla resetów)
 *  - przechwycenie RST_SR z dwóch kandydatów adresów (0x50B1, 0x50B3)
 *  - skan ADC do bufora RAM (szybko), potem JEDEN burst do EEPROM
 *  - bounded timeouty (bez 65536-wrap), znacznik done=0xCC na końcu
 *  - po zakończeniu HALT (nie pętla) — jeśli counter przestaje rosnąć, przeszło
 *
 * EEPROM:
 *  [0] licznik resetów (++ co boot)   [1] 0x5A magic   [2] done (0x00->0xCC)
 *  [3] RST_SR@0x50B1  [4] RST_SR@0x50B3
 *  [5..60] 28 kan. ADC ×2 (lo,hi)     [61..66] IDR A,B,C,D,E,F
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))

#define CLK_CKDIVR  SFR(0x50C0)
#define CLK_PCKENR1 SFR(0x50C3)
#define CLK_PCKENR2 SFR(0x50C4)

#define ADC_CR1 SFR(0x5340)
#define ADC_CR2 SFR(0x5341)
#define ADC_CR3 SFR(0x5342)
#define ADC_SR  SFR(0x5343)
#define ADC_DRH SFR(0x5344)
#define ADC_DRL SFR(0x5345)
#define ADC_SQR1 SFR(0x534A)
#define ADC_SQR2 SFR(0x534B)
#define ADC_SQR3 SFR(0x534C)
#define ADC_SQR4 SFR(0x534D)
#define ADC_TRIGR1 SFR(0x534E)

#define IDR_A SFR(0x5001)
#define IDR_B SFR(0x5006)
#define IDR_C SFR(0x500B)
#define IDR_D SFR(0x5010)
#define IDR_E SFR(0x5015)
#define IDR_F SFR(0x501A)

#define RST_SR_1 SFR(0x50B1)
#define RST_SR_2 SFR(0x50B3)

#define FLASH_DUKR  SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define EE(i) SFR(0x1000 + (i))

static uint8_t buf[67];

static uint16_t adc_read(uint8_t ch)
{
    uint16_t to;
    ADC_SQR1 = 0x80; ADC_SQR2 = 0; ADC_SQR3 = 0; ADC_SQR4 = 0; ADC_TRIGR1 = 0;
    if (ch < 8)       ADC_SQR4 = (uint8_t)(1u << ch);
    else if (ch < 16) ADC_SQR3 = (uint8_t)(1u << (ch - 8));
    else if (ch < 24) ADC_SQR2 = (uint8_t)(1u << (ch - 16));
    else { ADC_SQR1 = 0x80 | (uint8_t)(1u << (ch - 24)); ADC_TRIGR1 = 0x30; }
    for (to = 0; to < 300; to++) __asm__("nop");
    ADC_CR1 = 0x03;                       /* ADON|START */
    for (to = 0; to < 8000 && !(ADC_SR & 0x01); to++) ;
    return (uint16_t)(((uint16_t)ADC_DRH << 8) | ADC_DRL) & 0x0FFF;
}

static void ee_write(uint8_t i, uint8_t v)
{
    uint16_t to;
    EE(i) = v;
    for (to = 0; to < 20000 && !(FLASH_IAPSR & 0x04); to++) ; /* EOP albo ~kilka ms */
}

void main(void)
{
    uint8_t ch, rc;
    uint16_t to;

    __asm__("sim");                       /* maska przerwań */
    CLK_CKDIVR = 0x00; CLK_PCKENR1 = 0xFF; CLK_PCKENR2 = 0xFF;

    FLASH_DUKR = 0xAE; FLASH_DUKR = 0x56; /* unlock EEPROM */
    for (to = 0; to < 20000 && !(FLASH_IAPSR & 0x08); to++) ;

    rc = EE(0);                           /* trwały licznik resetów */
    ee_write(0, (uint8_t)(rc + 1));
    ee_write(2, 0x00);                    /* not done */
    ee_write(3, RST_SR_1);
    ee_write(4, RST_SR_2);

    ADC_CR2 = 0; ADC_CR3 = 0;
    ADC_CR1 = 0x01;                       /* ADON */
    for (to = 0; to < 2000; to++) __asm__("nop");

    for (ch = 0; ch < 28; ch++) {
        uint16_t v = adc_read(ch);
        buf[ch*2]     = (uint8_t)(v & 0xFF);
        buf[ch*2 + 1] = (uint8_t)(v >> 8);
    }
    buf[56] = IDR_A; buf[57] = IDR_B; buf[58] = IDR_C;
    buf[59] = IDR_D; buf[60] = IDR_E; buf[61] = IDR_F;

    for (ch = 0; ch < 62; ch++) ee_write((uint8_t)(5 + ch), buf[ch]);

    ee_write(1, 0x5A);
    ee_write(2, 0xCC);                    /* done marker ostatni */

    for (;;) __asm__("wfi");              /* HALT: brak kolejnych zapisów */
}
