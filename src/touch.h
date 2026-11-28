/* touch.h — pojemnościowe przyciski (capacitive touch).
 * Stock używa metody ST: COMP + RI (routing elektrod, rej. 0x514x) + TIM + liczniki.
 * Interfejs oddziela akwizycję od logiki przycisków (buttons.c), żeby implementację
 * touch (STMTouch dla STM8L lub odtworzenie metody stocku) dołożyć/dostroić na sprzęcie.
 */
#ifndef TOUCH_H
#define TOUCH_H
#include <stdint.h>

void    touch_init(void);        /* PF0/PD4/PD5 input pull-up + PB6/PC3 HIGH (jak stock) */
uint8_t touch_scan(void);        /* maska wciśniętych elektrod: BTN_PLUS|BTN_MINUS|BTN_MODE */

#endif
