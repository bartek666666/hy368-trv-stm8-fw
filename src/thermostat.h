/* thermostat.h — autonomiczna regulacja: tryb AUTO (do NTC+offset) + MANUAL_POS (%). */
#ifndef THERMOSTAT_H
#define THERMOSTAT_H
#include <stdint.h>

typedef enum { MODE_AUTO = 0, MODE_MANUAL_POS = 1, MODE_OFF = 2 } tmode_t;   /* OFF = zawór zamknięty, bez regulacji */

void    thermostat_init(void);
void    thermostat_task(void);              /* reguluje w AUTO (woła motor_set_percent) */
void    thermostat_set_target(int16_t t_x10);
void    thermostat_set_offset(int16_t off_x10); /* korekta temp. ×10 (= menu 1, trwała) */
void    thermostat_set_mode(tmode_t m);
void    thermostat_set_manual_pos(uint8_t pct);
void    thermostat_set_pband(uint8_t pb_x10);   /* pasmo proporcjonalne ×10 °C */
int16_t thermostat_get_target(void);        /* ×10 °C */
void    thermostat_set_ha_setpoint(int16_t t_x10);  /* MANUAL: nastawa robocza BT, tylko do raportu */
void    thermostat_clear_ha_setpoint(void);
int16_t thermostat_get_report_target(void); /* MANUAL: echo nastawy BT, inaczej nastawa użytkownika */
tmode_t thermostat_get_mode(void);
void    thermostat_notify_rx(void);         /* wołać przy odebraniu ramki z HA (reset failsafe) */
uint8_t thermostat_window_open(void);       /* 1 = wykryto otwarte okno (zawór zamknięty) */
void    thermostat_set_window_enable(uint8_t en);
int16_t thermostat_get_temp(void);          /* NTC + korekta (×10 °C) — regulacja, LCD i raport */
void    thermostat_boost(uint8_t on);       /* BOOST: zawór 100% na g_cfg.boost_10s×10 s */
uint8_t thermostat_boost_active(void);

#endif
