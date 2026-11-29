/* ui.h — interfejs użytkownika: ekrany, blokada klawiatury, BOOST, menu ustawień (jak HY368). */
#ifndef UI_H
#define UI_H
#include <stdint.h>

void ui_event(uint8_t ev);      /* zdarzenie z buttons.c (EV_*) */
uint8_t ui_can_sleep(void);     /* 1 = LCD zgaszony, można spać */
void ui_task(void);             /* co 250 ms: render, wygaszanie, auto-blokada, „Ad 1/2” */
void ui_lamp_test(void);        /* start: wszystkie segmenty */
void ui_show_ad(uint8_t n);     /* start: „Ad” + mała cyfra n (odliczanie) */

#endif
