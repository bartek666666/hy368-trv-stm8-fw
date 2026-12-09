/* faults.c — agregacja błędów (silnik, bateria), raport do HA, recovery.
 * Zasada: NIGDY nie zawieszać — błąd zgłaszany jako DP, pętla główna żyje dalej.
 */
#include "stm8l052.h"
#include "config.h"
#include "motor.h"
#include "battery.h"
#include "uart_tuya.h"
#include "ntc.h"
#include "cfg.h"
#include "faults.h"

static motor_fault_t last_mf = MF_OK;
static uint8_t last_bat_low = 0;
static uint8_t last_ntc = 0;
static uint16_t recover_ms = 0;

void faults_init(void){ last_mf = MF_OK; last_bat_low = 0; }

void faults_task(void)
{
    motor_fault_t mf = motor_get_fault();
    uint8_t bat_low = battery_is_low();

    /* zmiana stanu błędu -> natychmiastowy raport do HA */
    uint8_t ntc = ntc_fault();
    if (mf != last_mf || bat_low != last_bat_low || ntc != last_ntc) {
        last_mf = mf;
        last_bat_low = bat_low;
        last_ntc = ntc;
        uart_request_report();
    }

    /* auto-recovery: po błędzie silnika odczekaj i wyczyść, by spróbować ponownie */
    if (mf != MF_OK && mf != MF_PINGPONG && g_cfg.valve_max_ms) {   /* bez kalibracji E1, ping-pong E3: zostają do „Ad”/„AU” */
        if (++recover_ms > 100) {                 /* 100 × 100 ms = 10 s */
            recover_ms = 0;
            motor_clear_fault();                  /* zdejmij blokadę, pętla spróbuje znów */
        }
    } else {
        recover_ms = 0;
    }
}
