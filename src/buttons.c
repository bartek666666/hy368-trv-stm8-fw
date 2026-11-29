/* buttons.c — detektor gestów dla 3 pól dotykowych (poll co 20 ms).
 * Pady mają front-end poza MCU — stan czyta touch_scan() (PF0=domek, PD4=+, PD5=−,
 * aktywne niskim z pull-upem; potwierdzone na HW 2026-11-28).
 * Jak w oryginale HY368: krótkie naciśnięcie = zdarzenie przy PUSZCZENIU (<3 s),
 * długie = zdarzenie raz po 3 s trzymania. Znaczenie gestów: ui.c.
 */
#include "config.h"
#include "touch.h"
#include "ui.h"
#include "buttons.h"

#define DEBOUNCE  3      /* × 20 ms */
#define LONG_T  150      /* × 20 ms = 3 s */

static uint8_t  s_prev = 0, s_stable = 0, s_cnt = 0;
static uint16_t s_held[3];       /* czas trzymania każdego pola (× 20 ms) */
static uint8_t  s_long[3];       /* długie już zgłoszone */

static const uint8_t k_mask[3]  = { BTN_PLUS, BTN_MINUS, BTN_MODE };
static const uint8_t k_short[3] = { EV_SHORT_PLUS, EV_SHORT_MINUS, EV_SHORT_MODE };
static const uint8_t k_lng[3]   = { EV_LONG_PLUS, EV_LONG_MINUS, EV_LONG_MODE };

/* 1 = nic nie wciśnięte i stan ustalony (można spać; EXTI obudzi przy dotyku) */
uint8_t buttons_idle(void)
{
    return !touch_scan() && !s_prev && !s_stable && !s_held[0] && !s_held[1] && !s_held[2];
}

void buttons_poll(void)
{
    uint8_t cur = touch_scan(), i;                /* 1 = wciśnięty */
    if (cur == s_prev) { if (s_cnt < DEBOUNCE) s_cnt++; } else { s_cnt = 0; s_prev = cur; }
    if (s_cnt >= DEBOUNCE) s_stable = cur;

    for (i = 0; i < 3; i++) {
        if (s_stable & k_mask[i]) {               /* trzymany */
            if (s_held[i] < 0xFFFF) s_held[i]++;
            if (s_held[i] == LONG_T && !s_long[i]) { s_long[i] = 1; ui_event(k_lng[i]); }
        } else if (s_held[i]) {                   /* właśnie puszczony */
            if (!s_long[i]) ui_event(k_short[i]);
            s_held[i] = 0; s_long[i] = 0;
        }
    }
}
