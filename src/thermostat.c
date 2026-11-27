/* thermostat.c — regulacja autonomiczna.
 * AUTO: P-regulator pozycji zaworu wg uchybu (target - (NTC+offset)):
 *   - martwa strefa ±DEAD: HOLD (trzymaj pozycję => zachowuje się jak quasi-PI,
 *     pozycja "pamięta" poziom równowagi, bez dużego overshootu),
 *   - pasmo proporcjonalne pband (konfigurowalne z HA): 0..100% między celem a celem-pband,
 *   - kwantyzacja ruchu (MOVE_MIN): silnik rusza tylko przy istotnej zmianie (oszczędność baterii).
 * Działa też bez HA (failsafe) — własny setpoint + czujnik.
 * MANUAL_POS: pozycja zadana wprost.
 */
#include "config.h"
#include "cfg.h"
#include "ntc.h"
#include "motor.h"
#include "thermostat.h"

#define DEAD_X10  2      /* martwa strefa ±0.2 °C */
#define MOVE_MIN  5      /* min. zmiana pozycji wyzwalająca ruch [%] */
#define SILENCE_LIMIT 1800  /* [s] cisza HA -> failsafe (MANUAL->AUTO); ~30 min */
#define DESCALE_INTERVAL 604800UL  /* [s] odkamienianie: pełny skok zaworu raz na 7 dni */

static tmode_t s_mode    = MODE_AUTO;
static int16_t s_target  = 210;   /* 21.0 °C ×10 */
static int16_t s_offset  = 0;     /* korekta z HA (do zewn. czujnika) */
static uint8_t s_pband   = 20;    /* pasmo proporcjonalne ×10 °C (domyślnie 2.0) */
static uint8_t s_last_pos = 0;
static uint16_t s_silence = 0;    /* [s] od ostatniej komendy z HA */
static uint32_t s_descale = 0;    /* [s] licznik do odkamieniania */

void thermostat_init(void)
{
    s_target = (int16_t)g_cfg.last_setpoint * 5;   /* ×2 -> ×10, failsafe z EEPROM */
    if (g_cfg.pband_x10 >= 5 && g_cfg.pband_x10 <= 60) s_pband = g_cfg.pband_x10;
    s_offset = 0;
    s_mode   = MODE_AUTO;
}

void thermostat_set_target(int16_t t_x10)
{
    s_target = t_x10;
    g_cfg.last_setpoint = (uint8_t)(t_x10 / 5);
}
void thermostat_set_offset(int16_t off_x10) { s_offset = off_x10; }
void thermostat_set_mode(tmode_t m)         { s_mode = m; }
void thermostat_set_manual_pos(uint8_t pct) { s_mode = MODE_MANUAL_POS; motor_set_percent(pct); }
void thermostat_set_pband(uint8_t pb_x10)   { if (pb_x10>=5 && pb_x10<=60){ s_pband=pb_x10; g_cfg.pband_x10=pb_x10; } }
int16_t thermostat_get_target(void)         { return s_target; }
tmode_t thermostat_get_mode(void)           { return s_mode; }
void    thermostat_notify_rx(void)          { s_silence = 0; }  /* HA żyje — reset failsafe */

void thermostat_task(void)
{
    int16_t eff, err, pos, d;

    /* failsafe: brak komend z HA przez SILENCE_LIMIT -> wróć do własnej regulacji */
    if (s_silence < 60000) s_silence++;
    if (s_silence > SILENCE_LIMIT && s_mode == MODE_MANUAL_POS) s_mode = MODE_AUTO;

    /* odkamienianie: co 7 dni pełny skok zaworu (gdy silnik wolny) — anti-calc + rekalibracja */
    if (s_descale < DESCALE_INTERVAL) s_descale++;
    else if (!motor_is_busy()) { s_descale = 0; motor_calibrate(); }

    if (s_mode != MODE_AUTO) return;      /* MANUAL: pozycja sterowana przez HA/BT */

    eff = ntc_get_temp() + s_offset;      /* temperatura efektywna (×10) */
    err = s_target - eff;                 /* >0 = za zimno */

    if (err > -DEAD_X10 && err < DEAD_X10)
        return;                           /* martwa strefa — trzymaj pozycję (quasi-PI) */

    if (err <= 0)             pos = 0;                      /* ciepło -> zamknij */
    else if (err >= s_pband)  pos = 100;                    /* daleko -> pełne */
    else                      pos = (int16_t)((err * 100) / s_pband);

    /* kwantyzacja: ruszaj tylko gdy skrajność albo zmiana >= MOVE_MIN */
    d = pos - (int16_t)s_last_pos; if (d < 0) d = -d;
    if (pos == 0 || pos == 100 || d >= MOVE_MIN) {
        s_last_pos = (uint8_t)pos;
        motor_set_percent((uint8_t)pos);
    }
}
