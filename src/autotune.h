/* autotune.h — autodobór prędkości/czułości/trwałości krańca, tylko na żądanie (menu „AU” / DP35). */
#ifndef AUTOTUNE_H
#define AUTOTUNE_H
#include <stdint.h>

#define AT_IDLE    0   /* stan raportowany w DP35 */
#define AT_RUNNING 1
#define AT_OK      2
#define AT_FAILED  3

void    autotune_start(void);           /* rozpocznij (ignorowane, gdy trwa) */
void    autotune_service(void);         /* z pętli głównej: kolejne próby */
void    autotune_abort(void);           /* przerwij: przywróć ustawienia + kalibracja z nimi (za 5 s) */
void    autotune_preempt(uint8_t src);  /* z motor_calibrate(): inna kalibracja przerywa dobór */
uint8_t autotune_state(void);           /* AT_* */
uint32_t autotune_trace(void);          /* DP 39: nr próby, następna prędkość/czułość, try/dir/pass, wynik ostatniej */

#endif
