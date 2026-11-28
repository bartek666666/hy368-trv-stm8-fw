/* motor.h — sterowanie zaworem: mostek H + PWM + stall + pozycja czasowa. */
#ifndef MOTOR_H
#define MOTOR_H
#include <stdint.h>

typedef enum { MF_OK=0, MF_STALL_UNEXPECTED=1, MF_NO_MOVE=2 } motor_fault_t;

void    motor_init(void);
void    motor_autostart(void);     /* po resecie: homing lub auto-kalibracja (bez user) */
void    motor_tick(void);          /* z ISR 1 ms: faza mostka + pozycja + czas */
void    motor_stall_sample(void);  /* z ISR 0,1 ms: próbkowanie stall (PC2) */
void    motor_service(void);       /* z pętli: przejścia stanów, retry */
void    motor_set_percent(uint8_t pct);  /* cel otwarcia 0..100 */
uint8_t motor_get_percent(void);
void    motor_calibrate(void);     /* rekalibracja skoku w locie */
uint8_t motor_is_busy(void);
uint8_t motor_cal_phase(void);   /* 0 = brak kalibracji, 1 = otwieranie, 2 = zamykanie ("Ad 1/2") */
motor_fault_t motor_get_fault(void);
void    motor_clear_fault(void);

#endif
