/* touch.c — akwizycja pojemnościowych przycisków (STM8L: COMP + RI + TIM).
 *
 * ⚠️ SZKIELET — pełna akwizycja do implementacji i dostrojenia NA SPRZĘCIE.
 * Metoda (z RE stocku + ST STMTouch dla STM8L):
 *   1. RI (Routing Interface, rej. 0x514x) rutuje elektrodę i kondensator próbkujący
 *      do wejść komparatora COMP.
 *   2. Cykl charge-transfer: ładowanie elektrody, przeniesienie ładunku do Cs,
 *      pomiar liczby cykli / czasu aż COMP przełączy (TIM jako baza czasu).
 *   3. Liczba cykli = miara pojemności; dotyk zwiększa C elektrody => zmienia wynik.
 *   4. baseline (bez dotyku) + próg + filtr + rekalibracja dryfu (temp/wilgotność).
 *
 * Mapowanie elektrod -> przyciski (piny z RE do potwierdzenia na sprzęcie):
 *   BTN_MINUS, BTN_MODE (zielony domek), BTN_PLUS.
 *
 * Do czasu implementacji touch_scan zwraca 0 (brak wciśnięć) — reszta FW działa,
 * sterowanie z HA/automatyki bez przycisków.
 */
#include "stm8l052.h"
#include "config.h"
#include "touch.h"

/* TODO (sprzęt): konfiguracja CLK dla COMP/RI/TIM, RI routing elektrod, baseline[],
 * próg per elektroda, filtr, rekalibracja. Oprzeć o STMTouch (STM8L) lub metodę stocku. */

void touch_init(void)
{
    /* placeholder — tu init COMP + RI (0x514x) + TIM + pomiar baseline */
}

uint8_t touch_scan(void)
{
    /* placeholder — tu: akwizycja każdej elektrody, porównanie z baseline+próg,
     * zwróć maskę wciśniętych (BTN_PLUS/BTN_MINUS/BTN_MODE) */
    return 0;
}
