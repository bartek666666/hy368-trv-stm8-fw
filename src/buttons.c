/* buttons.c — obsługa 3 przycisków: akcje +/- (±10%), MODE (długie=kalibracja),
 * oba +/- ~3 s = parowanie Zigbee.
 *
 * ⚠️ KOREKTA 2026-11-27 (user + RE): PRZYCISKI SĄ POJEMNOŚCIOWE (capacitive touch),
 * NIE mechaniczne! Stock czyta je metodą RC-oscillator + EXTI + liczniki (FUN_00e2b2:
 * toggle elektrody + zliczanie przejść), srebrna siatka = elektrody. Poniższy odczyt
 * GPIO pull-up (BTN_PORT/BTN_MASK) to PLACEHOLDER i NIE zadziała na touch.
 * Do zrobienia: warstwa touch-sensing (RC/charge-time, baseline+próg+kalibracja dryfu;
 * ST STMTouch dla STM8L lub odtworzenie metody stocku) wystawiająca ten sam interfejs
 * (wciśnięcia +/-/MODE), albo rezygnacja z przycisków (sterowanie z HA — niewymagane).
 */
#include "stm8l052.h"
#include "config.h"
#include "motor.h"
#include "uart_tuya.h"
#include "lcd.h"
#include "touch.h"
#include "buttons.h"

static uint8_t prev = BTN_MASK;
static uint8_t stable = BTN_MASK;
static uint8_t cnt = 0;
static uint16_t mode_held = 0;
static uint16_t s_pair_hold = 0;

static void adjust(int8_t d)
{
    int16_t p = motor_get_percent() + d;
    if (p < 0) p = 0; if (p > 100) p = 100;
    motor_set_percent((uint8_t)p);
    uart_request_report();
}

void buttons_poll(void)
{
    uint8_t cur = (uint8_t)(BTN_MASK & ~touch_scan());  /* touch: 1=wciśnięty -> cur 0=wciśnięty */
    if (cur == prev) { if (cnt < 3) cnt++; } else { cnt = 0; prev = cur; }
    if (cnt == 3 && cur != stable) {
        uint8_t changed = stable & ~cur;         /* bity nowo wciśnięte */
        if (changed) lcd_activity();             /* wybudź wyświetlacz */
        if (changed & BTN_PLUS)  adjust(+10);
        if (changed & BTN_MINUS) adjust(-10);
        if (changed & BTN_MODE)  mode_held = 1;  /* start pomiaru przytrzymania */
        stable = cur;
    }
    /* obsługa przytrzymania MODE (poll co 20 ms) */
    if (!(stable & BTN_MODE)) {                    /* MODE trzymany */
        if (mode_held && ++mode_held > 75) {       /* ~1.5 s */
            motor_calibrate();
            mode_held = 0;
        }
    } else if (mode_held) {                         /* puszczony krótko */
        uart_request_report();
        mode_held = 0;
    }

    /* oba +/- przytrzymane ~3 s -> ponowne parowanie Zigbee (re-join) */
    if ((stable & (BTN_PLUS | BTN_MINUS)) == 0) {   /* oba wciśnięte (aktywne niskie) */
        if (s_pair_hold < 200 && ++s_pair_hold == 150) { lcd_activity(); uart_request_pairing(); }
    } else {
        s_pair_hold = 0;
    }
}
