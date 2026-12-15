/* power.h — zarządzanie energią: linie wake do/od modułu Zigbee + uśpienie CPU.
 * Z configu modułu TYZS5: wake_gpio_soc (MCU->moduł) i wake_gpio_mcu (moduł->MCU),
 * oba aktywne niskim (lv:0), cykl wybudzania modułu 5 s.
 */
#ifndef POWER_H
#define POWER_H
#include <stdint.h>
#include "stm8l052.h"

extern volatile uint32_t g_ms;
extern volatile uint16_t g_rtc_wakes;
extern volatile uint16_t g_mod_wakes;   /* zbocza WAKE_IN od modułu (DP 52) */

void power_init(void);          /* RTC wakeup 0,5 s + EXTI przycisków i WAKE_IN */
void power_wake_module(void);   /* obudź moduł Zigbee przed wysyłką ramki UART */
uint8_t power_awake_hold(void); /* 1 = nie zasypiaj (WAKE_IN aktywny / świeże wybudzenie) */
void power_sleep(void);         /* active-halt do RTC/EXTI, nadrabia g_ms */
uint8_t power_module_awake_req(void); /* czy moduł prosił o uwagę (wake-in) */
void    rtc_isr(void) __interrupt(IRQ_RTC);
void    exti0_isr(void) __interrupt(IRQ_EXTI0);
void    exti4_isr(void) __interrupt(IRQ_EXTI4);
void    exti5_isr(void) __interrupt(IRQ_EXTI5);
void    wake_in_isr(void) __interrupt(IRQ_EXTI7);

#endif
