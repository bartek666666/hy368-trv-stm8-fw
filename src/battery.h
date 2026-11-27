/* battery.h — pomiar napięcia zasilania = baterii przez VREFINT (bez dzielnika). */
#ifndef BATTERY_H
#define BATTERY_H
#include <stdint.h>

void     battery_sample(void);     /* zmierz VREFINT, przelicz VDD */
uint16_t battery_get_mv(void);     /* napięcie baterii [mV] */
uint8_t  battery_get_pct(void);    /* przybliżony % (LiFePO4) */

#endif
