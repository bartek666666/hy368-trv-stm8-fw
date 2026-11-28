/* probe20_stall.c — profil sygnału stall (PC2) w obu kierunkach, próbka co 0,1 ms (TIM4).
 * Chowanie (PE2,3) max 20 s, potem wysuwanie (PE0,1) max 20 s. Kierunek kończy się wcześniej,
 * gdy 2 kolejne okna 0,5 s mają ≥40% próbek PC2=1 (ochrona przed długim napieraniem).
 * EEPROM: [0]=0xA5 [1]faza(1=chowa,2=wysuwa,3=koniec) [2]okno stopu chowania [3]okno stopu wysuwania
 *   [8..47]  chowanie: liczba próbek PC2=1 w oknie 0,5 s (nasycenie 255)
 *   [48..87] chowanie: najdłuższy ciąg PC2=1 w oknie (×0,1 ms, nasycenie 255)
 *   [88..127] wysuwanie: liczba   [128..167] wysuwanie: ciąg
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
#define NWIN 40             /* 40 × 0,5 s = 20 s */

static void eew(uint8_t i, uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++); }
static void tick(void){ while(!(TIM4_SR1&0x01)); TIM4_SR1=0; }

static uint8_t run(uint8_t pat, uint8_t base_cnt, uint8_t base_run)
{
    uint8_t w, hot = 0;
    E_ODR = (uint8_t)((E_ODR & ~IN_MASK) | pat) | EN_P;
    for (w = 0; w < NWIN; w++) {
        uint16_t s, cnt = 0; uint8_t r = 0, rmax = 0;
        for (s = 0; s < 5000; s++) {            /* 5000 × 0,1 ms = 0,5 s */
            tick();
            if (C_IDR & PC2) { cnt++; if (r < 255) r++; if (r > rmax) rmax = r; }
            else r = 0;
        }
        eew(base_cnt + w, cnt > 255 ? 255 : (uint8_t)cnt);
        eew(base_run + w, rmax);
        if (cnt >= 2000) { if (++hot >= 2) { w++; break; } } else hot = 0;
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
    for (i = 0; i < 168; i++) eew(i, 0);
    eew(0, 0xA5);
    for (i = 0; i < 100; i++) { uint8_t k; for (k = 0; k < 100; k++) tick(); }   /* 1 s pauzy */
    eew(1, 1); eew(2, run(RETRACT, 8, 48));
    for (i = 0; i < 100; i++) { uint8_t k; for (k = 0; k < 100; k++) tick(); }
    eew(1, 2); eew(3, run(EXTEND, 88, 128));
    eew(1, 3);
    for (;;) ;
}
