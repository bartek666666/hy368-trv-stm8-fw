/* power.c — linie wake modułu Zigbee + uśpienie CPU.
 * Aktywny poziom obu linii = NISKI (z configu modułu: wake_gpio_*_lv:0).
 * UWAGA: numery GPIO STM8 dla linii wake (WAKE_OUT/WAKE_IN) są do ustalenia z RE/schematu
 * (// ? w config.h). Głęboki active-halt + RTC = dopracowanie na sprzęcie (patrz niżej).
 */
#include "stm8l052.h"
#include "config.h"
#include "power.h"

static volatile uint8_t s_wake_in = 0;   /* moduł zażądał uwagi (EXTI) */

void power_init(void)
{
    /* WAKE_OUT (MCU->moduł, PB6): wyjście push-pull, spoczynek LOW jak OFW
     * (polaryzacja wake niezweryfikowana — do sprawdzenia przy handshake) */
    P_ODR(WAKE_OUT_PORT) &= (uint8_t)~WAKE_OUT_PIN;
    P_DDR(WAKE_OUT_PORT) |= WAKE_OUT_PIN;
    P_CR1(WAKE_OUT_PORT) |= WAKE_OUT_PIN;

    /* WAKE_IN (moduł->MCU, PB7): wejście float jak OFW. EXTI WYŁĄCZONE do czasu
     * weryfikacji numeru IRQ (IRQ_WAKE_IN // ?) — złe przerwanie = skok w nieobsłużony wektor */
    P_DDR(WAKE_IN_PORT) &= (uint8_t)~WAKE_IN_PIN;
    P_CR1(WAKE_IN_PORT) &= (uint8_t)~WAKE_IN_PIN;
    P_CR2(WAKE_IN_PORT) &= (uint8_t)~WAKE_IN_PIN;
    /* kierunek zbocza EXTI (opadające) -> rejestr EXTI_CRx // ? dobrać wg portu/pinu */

    /* RTC/active-halt time base dla głębokiego uśpienia -> // ? konfiguracja na sprzęcie
       (LSI ~38 kHz, okres wybudzania ~ sekundy; wtedy TIM4 można wyłączać w idle). */
}

/* obudź moduł: ściągnij WAKE_OUT w stan niski na chwilę, daj modułowi wstać przed TX */
void power_wake_module(void)
{
    volatile uint16_t i;
    P_ODR(WAKE_OUT_PORT) &= ~WAKE_OUT_PIN;      /* aktywny (niski) */
    for (i = 0; i < 4000; i++) nop();           /* ~krótka zwłoka na wybudzenie modułu */
    /* linia zostaje niska na czas transmisji; zwolnienie po TX przez power_tx_done()
       jeśli zajdzie potrzeba — na razie trzymamy aktywną, moduł i tak nie śpi w trakcie ramki */
}

uint8_t power_module_awake_req(void)
{
    uint8_t r = s_wake_in; s_wake_in = 0; return r;
}

/* uśpienie CPU na czas bezczynności.
 * Teraz: WFI (wait mode) — CPU śpi do najbliższego przerwania (tick 1 ms / UART / EXTI),
 * co już eliminuje busy-loop. Docelowo (na sprzęcie): przy motor idle wyłączyć TIM4 i
 * wejść w active-halt z wybudzaniem RTC + EXTI (moduł) — znacznie niższy pobór. */
void power_idle(void)
{
    wfi();
}

/* EXTI od linii WAKE_IN (moduł->MCU). Numer IRQ zależy od portu/pinu WAKE_IN -> // ? */
void wake_in_isr(void) __interrupt(IRQ_WAKE_IN)
{
    s_wake_in = 1;
    /* skasuj znacznik przerwania portu jeśli wymagane przez wybrany EXTI // ? */
}
