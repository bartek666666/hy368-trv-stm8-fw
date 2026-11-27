/* probe1_adc_gpio.c — Probe sprzętowy #1 (STM8L052C6, SDCC).
 * Cel: empirycznie zmapować ADC (który kanał = NTC, który = VREFINT) i stan GPIO,
 * BEZ analizatora/UART. Metoda: w pętli skanuje 28 kanałów ADC + IDR 6 portów i
 * zapisuje do EEPROM @0x1000. Odczyt przez `stm8flash -s eeprom -r` (reset-on-connect
 * => każdy odczyt daje świeży pomiar pod aktualnym bodźcem: ogrzej NTC palcem itp.).
 *
 * NIE dotyka silnika, LCD, UART. Bezpieczny, zasilanie z ST-Linka 3V3 (<50 mA) OK.
 *
 * Układ EEPROM (66 B):
 *  [0]   seq (inkrement co pełny cykl) — ma == [65], inaczej odczyt rozdarty, powtórz
 *  [1]   0x5A magic
 *  [2..57]  28 kanałów ADC, po 2 B little-endian (lo, hi), 12-bit
 *  [58]  IDR GPIOA  [59] B  [60] C  [61] D  [62] E  [63] F
 *  [64]  licznik pętli lo
 *  [65]  seq (kopia [0])
 */
#include <stdint.h>

#define SFR(a) (*(volatile uint8_t *)(a))

/* CLK */
#define CLK_CKDIVR  SFR(0x50C0)
#define CLK_PCKENR1 SFR(0x50C3)
#define CLK_PCKENR2 SFR(0x50C4)

/* ADC1 base 0x5340 (layout potwierdzony z RE: SQR1=0x534A, TRIGR4=0x5351) */
#define ADC_CR1   SFR(0x5340)
#define ADC_CR2   SFR(0x5341)
#define ADC_CR3   SFR(0x5342)
#define ADC_SR    SFR(0x5343)
#define ADC_DRH   SFR(0x5344)
#define ADC_DRL   SFR(0x5345)
#define ADC_SQR1  SFR(0x534A)   /* kan. 24-27 + DMAOFF(b7) */
#define ADC_SQR2  SFR(0x534B)   /* kan. 16-23 */
#define ADC_SQR3  SFR(0x534C)   /* kan. 8-15  */
#define ADC_SQR4  SFR(0x534D)   /* kan. 0-7   */
#define ADC_TRIGR1 SFR(0x534E)  /* VREFINTON/TSON (próba: 0x10/0x20) */

#define ADC_CR1_ADON  0x01
#define ADC_CR1_START 0x02
#define ADC_SR_EOC    0x01
#define ADC_SQR1_DMAOFF 0x80

/* GPIO IDR = base+1 */
#define IDR_A SFR(0x5001)
#define IDR_B SFR(0x5006)
#define IDR_C SFR(0x500B)
#define IDR_D SFR(0x5010)
#define IDR_E SFR(0x5015)
#define IDR_F SFR(0x501A)

/* FLASH/EEPROM */
#define FLASH_DUKR  SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define IAPSR_EOP   0x04
#define IAPSR_DUL   0x08
#define EE(i) SFR(0x1000 + (i))

static void small_delay(uint16_t n) { while (n--) __asm__("nop"); }

static uint16_t adc_read(uint8_t ch)
{
    ADC_SQR1 = ADC_SQR1_DMAOFF;   /* DMA off, kanały wewn. wyczyszczone */
    ADC_SQR2 = 0; ADC_SQR3 = 0; ADC_SQR4 = 0; ADC_TRIGR1 = 0;
    if (ch < 8)        ADC_SQR4 = (uint8_t)(1u << ch);
    else if (ch < 16)  ADC_SQR3 = (uint8_t)(1u << (ch - 8));
    else if (ch < 24)  ADC_SQR2 = (uint8_t)(1u << (ch - 16));
    else { ADC_SQR1 = ADC_SQR1_DMAOFF | (uint8_t)(1u << (ch - 24)); ADC_TRIGR1 = 0x30; }
    small_delay(40);                       /* ustal kanał/próbkę */
    ADC_CR1 = ADC_CR1_ADON | ADC_CR1_START;/* start konwersji */
    { uint16_t to = 0; while (!(ADC_SR & ADC_SR_EOC) && ++to) ; }
    { uint8_t lo = ADC_DRL, hi = ADC_DRH;  /* 12-bit prawy-justowany */
      return (uint16_t)(((uint16_t)hi << 8) | lo) & 0x0FFF; }
}

static void ee_write(uint8_t i, uint8_t v)
{
    EE(i) = v;
    { uint16_t to = 0; while (!(FLASH_IAPSR & IAPSR_EOP) && ++to) ; } /* EOP albo fallback-delay */
}

void main(void)
{
    uint8_t seq = 0;
    uint16_t loops = 0;

    CLK_CKDIVR  = 0x00;   /* fMASTER = 16 MHz */
    CLK_PCKENR1 = 0xFF;
    CLK_PCKENR2 = 0xFF;   /* zegar ADC1 */

    ADC_CR2 = 0x00; ADC_CR3 = 0x00;        /* 12-bit, min sample time (do odkrycia wystarczy) */
    ADC_CR1 = ADC_CR1_ADON;                /* power-on */
    small_delay(200);                      /* tSTAB */

    FLASH_DUKR = 0xAE; FLASH_DUKR = 0x56;  /* odblokuj data EEPROM */
    { uint16_t to = 0; while (!(FLASH_IAPSR & IAPSR_DUL) && ++to) ; }

    for (;;) {
        uint8_t ch;
        seq++;
        ee_write(0, seq);
        ee_write(1, 0x5A);
        for (ch = 0; ch < 28; ch++) {
            uint16_t v = adc_read(ch);
            ee_write((uint8_t)(2 + ch*2),     (uint8_t)(v & 0xFF));
            ee_write((uint8_t)(2 + ch*2 + 1), (uint8_t)(v >> 8));
        }
        ee_write(58, IDR_A); ee_write(59, IDR_B); ee_write(60, IDR_C);
        ee_write(61, IDR_D); ee_write(62, IDR_E); ee_write(63, IDR_F);
        ee_write(64, (uint8_t)(loops++ & 0xFF));
        ee_write(65, seq);
    }
}
