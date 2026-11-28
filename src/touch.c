/* touch.c — akwizycja pojemnościowych przycisków (3 pady).
 *
 * ⚠️ METODA NIEUSTALONA — feature opcjonalny (HA/automatyka działa bez przycisków, touch_scan=0).
 *
 * ❌ RETRAKCJA (2026-11-28): wcześniejszy opis „RC przez RI, rej. 0x514x" był BŁĘDNY —
 *    oparty na złej mapie rejestrów. Wg RM0031: **0x5140-0x516D = RTC** (nie RI!);
 *    RI jest pod 0x5430, COMP pod 0x5440. Funkcja 0xD5C0 (brana za „RI touch") to
 *    w rzeczywistości KOD RTC (unlock RTC_WPR=0x5159 kluczem 0xCA/0x53, czekanie na
 *    flagi synchronizacji w RTC_ISR=0x514C). `FUN_00f26b`(0x514D) = zapis rejestru RTC.
 *    probe9 dłubał w RTC — stąd brak reakcji na dotyk.
 * Realne RI (0x543x) i COMP (0x544x) są w stocku PRAWIE nieużywane (trafienia 0x5449
 *    to fałszywe — bajt 0x54 z adresu RAM 0x0254 w kodzie LCD). Czyli touch raczej NIE
 *    jest COMP/RI. Hipotezy do sprawdzenia: prosty GPIO charge-time na zwykłych pinach,
 *    albo odczyt przez EXTI (handler 0xE2B2 / IRQ4). Wymaga: poprawna mapa peryferiów
 *    STM8L052 + re-trace od obsługi przycisków (gdzie stock czyta stan +/-/MODE).
 *
 * Mapowanie -> przyciski: BTN_PLUS, BTN_MINUS, BTN_MODE (zielony domek).
 */
#include "stm8l052.h"
#include "config.h"
#include "touch.h"

/* TODO (sprzęt, osobna sesja): ustalić metodę akwizycji (NIE z zepsutej mapy RI!).
 * Znaleźć w stocku gdzie czytany jest stan 3 przycisków, prześledzić peryferium. */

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
