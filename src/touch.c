/* touch.c — akwizycja pojemnościowych przycisków (3 pady).
 *
 * ⚠️ SZKIELET — metoda ROZPRACOWANA z RE stocku (2026-11-28), implementacja+strojenie
 *    do zrobienia (feature opcjonalny: HA/automatyka działa bez przycisków, touch_scan=0).
 *
 * METODA STOCKU (NIE COMP — korekta!): bit-bang pomiar czasu ładowania (RC) przez
 * Routing Interface (RI). Bez ADC, bez COMP. Funkcje: main 0xD5C0 (disp. przez 0xCB98),
 * elektrody 0xEE39 (bit6) i 0xEADE (bit5).
 *   1. ODBLOKUJ RI: zapis `0xCA` potem `0x53` do RI reg 0x5159 (re-lock = 0xFF).
 *   2. ROUTING (kopiuj sekwencję stocku): 0x5140/41/42=0; 0x5144=0x01; 0x5145=0x21;
 *      0x5146=0; 0x5150=0; 0x5151=0xFF; 0x5152=0x7F; 0x5154=0xFF; 0x5155=0xFF;
 *      0x516C/6D=0; 0x5148/49/4A=0; 0x515C..0x5166=0 (ASCR = przełączniki analogowe elektrod).
 *   3. POMIAR elektrody: rozładuj (wyczyść bit w RI_IOIR 0x514C), potem licz iteracje
 *      pętli aż bit wejścia elektrody w 0x514C przeskoczy (BTJT 0x514C,#bit). Bity: 1,2,5,6.
 *      Licznik (16-bit, timeout 0xFFFF) = pojemność; palec zwiększa C => dłuższy czas.
 *   4. baseline (bez dotyku) + próg + filtr + rekalibracja dryfu — strojenie na HW.
 *
 * Mapowanie bit 0x514C -> przycisk (+/-/MODE): do ustalenia probe'em (dotknij pad, patrz licznik).
 * Charakteryzacja na HW: probe replikujący pkt 1-3, log liczników do EEPROM, dotyk każdego padu.
 */
#include "stm8l052.h"
#include "config.h"
#include "touch.h"

/* TODO (sprzęt): port sekwencji RI wyżej + baseline/próg/filtr. Ref: RM0031 rozdz. RI
 * (semantyka bitów 0x514C/ASCR) + metoda stocku (0xD5C0/0xEE39/0xEADE). */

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
