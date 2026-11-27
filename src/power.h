/* power.h — zarządzanie energią: linie wake do/od modułu Zigbee + uśpienie CPU.
 * Z configu modułu TYZS5: wake_gpio_soc (MCU->moduł) i wake_gpio_mcu (moduł->MCU),
 * oba aktywne niskim (lv:0), cykl wybudzania modułu 5 s.
 */
#ifndef POWER_H
#define POWER_H
#include <stdint.h>
#include "stm8l052.h"

void power_init(void);
void power_wake_module(void);   /* obudź moduł Zigbee przed wysyłką ramki UART */
void power_idle(void);          /* uśpij CPU gdy bezczynnie (wait; docelowo active-halt) */
uint8_t power_module_awake_req(void); /* czy moduł prosił o uwagę (wake-in) */
void    wake_in_isr(void) __interrupt(IRQ_WAKE_IN);

#endif
