/* motor.h — sterowanie zaworem: mostek H + PWM + stall + pozycja czasowa. */
#ifndef MOTOR_H
#define MOTOR_H
#include <stdint.h>
#include "cfg.h"

/* wartości = DP_FAULT (3 = czujnik NTC, zajęte w uart_tuya.c) */
typedef enum { MF_OK=0, MF_STALL_UNEXPECTED=1, MF_NO_MOVE=2, MF_PINGPONG=4 } motor_fault_t;

void    motor_init(void);
void    motor_autostart(void);     /* po resecie: homing lub auto-kalibracja (bez user) */
void    motor_tick(void);          /* z ISR 1 ms: pozycja + czas */
void    motor_fast_tick(void);     /* z ISR TIM4 (0,05 ms w jeździe): PWM mostka + próbkowanie stall (PC2) */
uint8_t motor_moving(void);        /* 1 = mostek prowadzony — TIM4 w takcie 20 kHz */
void    motor_service(void);       /* z pętli: przejścia stanów, retry */
void    motor_set_percent(uint8_t pct);  /* cel otwarcia 0..100 */
uint8_t motor_get_percent(void);
void    motor_calibrate(uint8_t src);   /* src: CAL_SRC_* (diagnostyka, czytane przez SWIM) */     /* rekalibracja skoku w locie */
uint8_t motor_is_busy(void);
uint8_t motor_cal_phase(void);   /* 0 = brak, 1/2/3 = kalibracja otwieranie/zamykanie/otwieranie ("Ad 1/2/3"), 4 = bazowanie do otwarcia (HOME), 5 = odklinowanie ("od") */
motor_fault_t motor_get_fault(void);
void    motor_clear_fault(void);
void    motor_unjam(void);                    /* odklinowanie: zamykanie 3 s pełną mocą bez krańca, potem bazowanie */
void    motor_calibrate_later(uint8_t src);   /* kalibracja za 5 s (kolejne wywołania przesuwają start) */
const cal_report_t *motor_cal_report(void);   /* raport ostatniej kalibracji (czasy faz, prędkość, czułość, min. mV) */
uint8_t motor_cal_done_cnt(void);              /* rośnie po każdej zakończonej kalibracji (OK lub błąd) */
void    motor_cal_report_load(void);           /* po starcie: raport z EEPROM */
uint8_t motor_false_end_cnt(void);             /* fałszywe krańce w normalnej pracy od startu FW (DP 38) */

/* źródło kalibracji — g_cal_src (ostatnie) i g_cal_cnt (liczba) w RAM, odczyt przez SWIM */
#define CAL_SRC_BOOT    1   /* autostart bez kalibracji w EEPROM */
#define CAL_SRC_MENU_AD 2   /* menu „Ad” */
#define CAL_SRC_RESET   3   /* menu „A” (reset fabryczny) */
#define CAL_SRC_DP      4   /* DP_CALIBRATE z Zigbee/HA */
#define CAL_SRC_DESCALE 5   /* odkamienianie */
#define CAL_SRC_SPEED   6   /* zmiana prędkości w menu „n” */
#define CAL_SRC_AUTOTUNE 7  /* autodobór prędkości/czułości (menu „AU” / DP35) */
#define CAL_SRC_PINGPONG 8  /* wykryty ping-pong (seria fałszywych krańców) — jedna próba do udanej kalibracji */
#define CAL_SRC_UNJAM   9   /* odklinowanie (menu „od” / DP 49) — tylko przerwanie autodoboru, bez kalibracji */
extern volatile uint8_t g_cal_src, g_cal_cnt;

#endif
