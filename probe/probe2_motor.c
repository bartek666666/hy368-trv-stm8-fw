/* probe2_motor.c — test kierunku mostka H (STM8L052C6, SDCC).
 * Wzorce z RE (bezpieczne, stock ich używa): open=PE0,1 (0x03), close=PE2,3 (0x0C),
 * EN=PE6 (0x40). Cykl w pętli z pauzami, żeby obserwować napięcie na silniku i ruch:
 *   EN+OPEN 1,5 s -> coast 1 s -> EN+CLOSE 1,5 s -> coast 1 s -> powtórz.
 * BEZ EEPROM (prąd silnika mógłby zakłócić pompę). Zasilanie z BATERII/ZASILACZA (nie ST-Link!).
 * PE6 EN sterowany tylko na czas fazy; bez PWM (pełne DC, krótko = OK).
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR  SFR(0x50C0)
#define E_ODR SFR(0x5014)
#define E_DDR SFR(0x5016)
#define E_CR1 SFR(0x5017)
#define C_DDR SFR(0x500C)   /* PC2 stall = wejście */
#define C_CR1 SFR(0x500D)

#define IN_MASK 0x0F
#define OPEN_P  0x03
#define CLOSE_P 0x0C
#define EN_P    0x40

static void delay_ms(uint16_t ms)
{
    while (ms--) { volatile uint16_t i; for (i = 0; i < 1600; i++) __asm__("nop"); } /* ~1ms @16MHz */
}

static void coast(void){ E_ODR &= (uint8_t)~(IN_MASK | EN_P); }      /* inputs 0 + EN off */
static void drive(uint8_t pat){ E_ODR = (uint8_t)((E_ODR & ~IN_MASK) | pat) | EN_P; }

void main(void)
{
    __asm__("sim");
    CLK_CKDIVR = 0x00;                 /* 16 MHz */

    E_DDR |= (IN_MASK | EN_P);          /* PE0-3, PE6 wyjścia */
    E_CR1 |= (IN_MASK | EN_P);          /* push-pull */
    E_ODR &= (uint8_t)~(IN_MASK | EN_P);
    C_DDR &= (uint8_t)~0x04;            /* PC2 wejście */
    C_CR1 &= (uint8_t)~0x04;            /* pływające */

    for (;;) {
        drive(OPEN_P);  delay_ms(1500); /* OTWIERANIE (wzorzec open) */
        coast();        delay_ms(1000);
        drive(CLOSE_P); delay_ms(1500); /* ZAMYKANIE (wzorzec close) */
        coast();        delay_ms(1000);
    }
}
