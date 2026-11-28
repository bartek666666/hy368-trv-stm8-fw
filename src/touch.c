/* touch.c — odczyt 3 przycisków dotykowych (warstwa sprzętowa dla buttons.c).
 *
 * Front-end dotykowy jest POZA MCU — MCU widzi zwykłe poziomy cyfrowe, aktywne NISKIM.
 * RE stocku: odczyt f29f = IDR & maska; init PF0/PD4/PD5 = input pull-up (+IRQ, tryb 0x60).
 * Mapowanie potwierdzone na HW 2026-11-28 (probe12): MODE=PF0, PLUS=PD4, MINUS=PD5.
 * Pull-up jest konieczny — bez niego linie wiszą na 0.
 * (Wcześniejsze hipotezy „RI/COMP charge-time” były błędne: 0x514x to RTC, nie RI.)
 *
 * TODO: wybudzanie z active-halt przez EXTI na tych pinach (stock ma włączone IRQ).
 */
#include "stm8l052.h"
#include "config.h"
#include "touch.h"

static void in_pullup(uint16_t port, uint8_t pin)
{
    P_DDR(port) &= (uint8_t)~pin;
    P_CR1(port) |= pin;          /* pull-up */
    P_CR2(port) &= (uint8_t)~pin; /* bez przerwania (na razie polling) */
}

void touch_init(void)
{
    in_pullup(BTN_MODE_PORT,  BTN_MODE_PIN);
    in_pullup(BTN_PLUS_PORT,  BTN_PLUS_PIN);
    in_pullup(BTN_MINUS_PORT, BTN_MINUS_PIN);

    /* jak OFW (stany KOŃCOWE bf51): PB6 = LOW, PC3 = HIGH (cel obu nieznany).
     * Uwaga: tabela de6f daje PB6=HIGH, ale OFW zaraz kasuje go f2f3 → LOW. */
    P_ODR(GPIOB) &= (uint8_t)~0x40; P_DDR(GPIOB) |= 0x40; P_CR1(GPIOB) |= 0x40;
    P_DDR(GPIOC) |= 0x08; P_CR1(GPIOC) |= 0x08; P_ODR(GPIOC) |= 0x08;
}

uint8_t touch_scan(void)
{
    uint8_t m = 0;
    if (!(P_IDR(BTN_PLUS_PORT)  & BTN_PLUS_PIN))  m |= BTN_PLUS;
    if (!(P_IDR(BTN_MINUS_PORT) & BTN_MINUS_PIN)) m |= BTN_MINUS;
    if (!(P_IDR(BTN_MODE_PORT)  & BTN_MODE_PIN))  m |= BTN_MODE;
    return m;
}
