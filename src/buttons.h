/* buttons.h — detektor gestów 3 pól dotykowych (+ / − / domek). */
#ifndef BUTTONS_H
#define BUTTONS_H
#include <stdint.h>

/* zdarzenia przekazywane do ui_event() */
#define EV_SHORT_PLUS   1
#define EV_SHORT_MINUS  2
#define EV_SHORT_MODE   3
#define EV_LONG_PLUS    4
#define EV_LONG_MINUS   5
#define EV_LONG_MODE    6

void buttons_poll(void);   /* co 20 ms */
uint8_t buttons_idle(void);
#endif
