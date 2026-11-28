/* probe21_stall.c — jak probe20, ale: start dopiero po wciśnięciu domku (PF0; test na samej baterii),
 * okna 1 s × 30 (skok ~19 s + ~10 s napierania), próbkowanie PC2 w ciasnej pętli (jak probe7).
 * Kierunek kończy się wcześniej, gdy 3 kolejne okna mają ≥5000 trafień.
 * EEPROM: [0]=0xA5 [1]faza(0=czeka na domek,1=chowa,2=wysuwa,3=koniec) [2]/[3] okno stopu
 *   [8..67]   chowanie: liczba trafień PC2=1 w oknie 1 s (uint16 big-endian)
 *   [68..127] wysuwanie: j.w.   [4..5] liczba próbek na okno / 256 (do przeliczenia na %)
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR  SFR(0x50C0)
#define CLK_PCKENR1 SFR(0x50C3)
#define E_ODR SFR(0x5014)
#define E_DDR SFR(0x5016)
#define E_CR1 SFR(0x5017)
#define C_IDR SFR(0x500B)
#define C_DDR SFR(0x500C)
#define C_CR1 SFR(0x500D)
#define TIM4_CR1  SFR(0x52E0)
#define TIM4_SR1  SFR(0x52E5)
#define TIM4_PSCR SFR(0x52E8)
#define TIM4_ARR  SFR(0x52E9)
#define FLASH_DUKR  SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define EE(i) SFR(0x1000+(i))
#define IN_MASK 0x0F
#define RETRACT 0x0C        /* PE2,3: trzpień się chowa (= otwieranie) */
#define EXTEND  0x03        /* PE0,1: trzpień się wysuwa (= zamykanie) */
#define IDLE    0x0A        /* PE1,3: spoczynek jak OFW */
#define EN_P 0x40
#define PC2  0x04
#define NWIN 30             /* 30 × 1 s */
#define A_ODR SFR(0x5000)
#define A_DDR SFR(0x5002)
#define A_CR1 SFR(0x5003)
#define C_ODR SFR(0x500A)
#define F_IDR SFR(0x501A)
#define F_CR1 SFR(0x501C)

static void eew(uint8_t i, uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++); }
static void tick(void){ while(!(TIM4_SR1&0x01)); TIM4_SR1=0; }

static uint16_t s_per;      /* próbek na okno / 256 */
static uint8_t run(uint8_t pat, uint8_t base)
{
    uint8_t w, hot = 0;
    E_ODR = (uint8_t)((E_ODR & ~IN_MASK) | pat) | EN_P;
    for (w = 0; w < NWIN; w++) {
        uint16_t cnt = 0, t; uint32_t n = 0;
        for (t = 0; t < 10000; t++) {           /* 10000 × 0,1 ms = 1 s; w środku ciasna pętla */
            while (!(TIM4_SR1 & 0x01)) { n++; if (C_IDR & PC2) { if (cnt < 65000) cnt++; } }
            TIM4_SR1 = 0;
        }
        s_per = (uint16_t)(n >> 8);
        eew(base + 2*w, (uint8_t)(cnt >> 8)); eew(base + 2*w + 1, (uint8_t)cnt);
        if (cnt >= 5000) { if (++hot >= 3) { w++; break; } } else hot = 0;
    }
    E_ODR = (uint8_t)((E_ODR & ~IN_MASK) | IN_MASK) | EN_P;   /* hamowanie */
    { uint8_t k; for (k = 0; k < 200; k++) tick(); }            /* 20 ms */
    E_ODR = (uint8_t)((E_ODR & ~(IN_MASK|EN_P)) | IDLE);
    return w;
}

void main(void)
{
    uint8_t i;
    __asm__("sim");
    CLK_CKDIVR = 0; CLK_PCKENR1 = 0xFF;
    E_DDR |= (IN_MASK|EN_P); E_CR1 |= (IN_MASK|EN_P); E_ODR = (uint8_t)((E_ODR & ~(IN_MASK|EN_P)) | IDLE);
    C_DDR &= (uint8_t)~PC2; C_CR1 &= (uint8_t)~PC2;
    TIM4_PSCR = 4; TIM4_ARR = 99; TIM4_SR1 = 0; TIM4_CR1 = 0x01;   /* 1 MHz / 100 = 0,1 ms */
    FLASH_DUKR = 0xAE; FLASH_DUKR = 0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++); }
    A_DDR |= 0x10; A_CR1 |= 0x10; A_ODR |= 0x10;        /* PA4: zasilanie płytki LCD/przycisków */
    C_DDR |= 0x08; C_CR1 |= 0x08; C_ODR |= 0x08;        /* PC3 HIGH jak touch_init */
    F_CR1 |= 0x01;                                      /* PF0 domek: wejście z pull-up, aktywny LOW */
    for (i = 0; i < 128; i++) eew(i, 0);
    eew(0, 0xA5); eew(1, 0);
    /* domek w probe nie działał (HW 2026-11-29) — start po 3 s; wgrywać bez 3,3 V ST-Linka = sama bateria */
    for (i = 0; i < 255; i++) { uint8_t k; for (k = 0; k < 118; k++) tick(); }   /* ~3 s pauzy */
    eew(1, 1); eew(2, run(RETRACT, 8));
    eew(4, (uint8_t)(s_per >> 8)); eew(5, (uint8_t)s_per);
    for (i = 0; i < 100; i++) { uint8_t k; for (k = 0; k < 100; k++) tick(); }
    eew(1, 2); eew(3, run(EXTEND, 68));
    eew(1, 3);
    for (;;) ;
}
