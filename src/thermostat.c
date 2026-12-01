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
#define SILENCE_LIMIT ((uint16_t)g_cfg.failsafe_h2 * 1800u) /* [s] cisza HA -> MANUAL->AUTO; menu F / DP28 (0,5..12 h) — BT pisze tylko przy zmianie % */

/* --- detekcja otwartego okna (po spadku temperatury) --- */
#define WIN_WINDOW_S   180   /* okno obserwacji trendu [s] */
#define WIN_DROP_X10   10    /* spadek >=1,0 °C w oknie => okno otwarte (NTC skacze co 0,5 °C — 1 skok to szum) */
#define WIN_REOPEN_X10 3     /* wzrost >=0.3 °C od minimum => okno zamknięte */

static tmode_t s_mode    = MODE_AUTO;
static int16_t s_target  = 210;   /* 21.0 °C ×10 */
static int16_t s_ha_sp   = -1;    /* nastawa robocza BT w MANUAL (×10, tylko raport/RAM), -1 = brak */
static uint8_t s_last_pos = 0;
static uint16_t s_silence = 0;    /* [s] od ostatniej komendy z HA */
static uint32_t s_descale = 0;    /* [s] licznik do odkamieniania */
static uint8_t  s_window  = 0;    /* okno wykryte (zawór zamknięty) */
static int16_t  s_win_ref = 200;  /* temp. odniesienia sprzed okna obserwacji */
static int16_t  s_win_min = 200;  /* minimum temp. podczas otwartego okna */
static uint16_t s_win_t   = 0;    /* licznik okna obserwacji / czasu zamknięcia */
static uint16_t s_boost   = 0;    /* [s] pozostały czas BOOST */
static uint8_t  s_pre_boost = 0;  /* pozycja zaworu sprzed BOOST (tryb MANUAL_POS) */

void thermostat_init(void)
{
    thermostat_set_target((int16_t)g_cfg.last_setpoint * 5);   /* ×2 -> ×10, failsafe z EEPROM, w granicach min/max */
    s_mode   = MODE_AUTO;
    s_win_ref = s_win_min = thermostat_get_temp();   /* odniesienie okna = pierwszy pomiar, nie stałe 20 °C */
}

void thermostat_set_target(int16_t t_x10)
{
    int16_t lo = (int16_t)g_cfg.sp_min * 10, hi = (int16_t)g_cfg.sp_max * 10;
    if (t_x10 < lo) t_x10 = lo;                    /* granice z menu (4/5), także dla HA */
    if (t_x10 > hi) t_x10 = hi;
    s_target = t_x10;
    g_cfg.last_setpoint = (uint8_t)(t_x10 / 5);
}
/* MANUAL: BT 2.0.0 pisze nastawę roboczą i oczekuje jej echa (inaczej „setpoint_not_applied”);
 * odsyłamy ją w raporcie, ale regulacja/failsafe/EEPROM zostają przy nastawie użytkownika */
void thermostat_set_ha_setpoint(int16_t t_x10)
{
    int16_t lo = (int16_t)g_cfg.sp_min * 10, hi = (int16_t)g_cfg.sp_max * 10;
    if (t_x10 < lo) t_x10 = lo;
    if (t_x10 > hi) t_x10 = hi;
    s_ha_sp = t_x10;
}
void thermostat_clear_ha_setpoint(void)     { s_ha_sp = -1; }
int16_t thermostat_get_report_target(void)
{
    return (s_mode == MODE_MANUAL_POS && s_ha_sp >= 0) ? s_ha_sp : s_target;
}
/* korekta temperatury z HA (wspólna z menu 1, trwała); zapis tylko przy zmianie — BT może pisać często */
void thermostat_set_offset(int16_t off_x10)
{
    if (off_x10 < -90 || off_x10 > 90 || off_x10 == g_cfg.temp_corr_x10) return;
    g_cfg.temp_corr_x10 = (int8_t)off_x10; cfg_save();
}
void thermostat_set_mode(tmode_t m)
{
    if (m == s_mode) return;
    s_mode = m;
    if (m == MODE_OFF) { if (!s_boost) motor_set_percent(0); }   /* w BOOST: zamknie po BOOST */
    else if (m == MODE_AUTO) s_last_pos = 255;                    /* wymuś nowe wyliczenie */
}
void thermostat_set_manual_pos(uint8_t pct)
{
    s_mode = MODE_MANUAL_POS;
    if (s_boost) s_pre_boost = pct;            /* w trakcie BOOST: zapamiętaj, ustaw po BOOST */
    else motor_set_percent(pct);
}
void thermostat_set_pband(uint8_t pb_x10)   { if (pb_x10>=5 && pb_x10<=60 && pb_x10 != g_cfg.pband_x10){ g_cfg.pband_x10=pb_x10; cfg_save(); } }
int16_t thermostat_get_target(void)         { return s_target; }
tmode_t thermostat_get_mode(void)           { return s_mode; }
void    thermostat_notify_rx(void)          { s_silence = 0; }  /* HA żyje — reset failsafe */
uint8_t thermostat_window_open(void)        { return s_window; }
void    thermostat_set_window_enable(uint8_t en)
{
    if (en) { if (!g_cfg.win_min) g_cfg.win_min = 20; }
    else    { g_cfg.win_min = 0; s_window = 0; }
    cfg_save();
}
int16_t thermostat_get_temp(void)  { return (int16_t)(ntc_get_temp() + g_cfg.temp_corr_x10); }
uint8_t thermostat_boost_active(void) { return s_boost != 0; }

void thermostat_boost(uint8_t on)
{
    if (on && !s_boost) {
        s_pre_boost = motor_get_percent();
        s_boost = (uint16_t)g_cfg.boost_10s * 10;
        motor_set_percent(100);
    } else if (!on && s_boost) {
        s_boost = 0;
        if (s_mode == MODE_MANUAL_POS) motor_set_percent(s_pre_boost);   /* powrót do pozycji z HA */
        else if (s_mode == MODE_OFF) motor_set_percent(0);
        else s_last_pos = 255;                                          /* AUTO: wymuś nowe wyliczenie */
    }
}

void thermostat_task(void)
{
    int16_t eff, err, pos, d;

    /* failsafe: brak komend z HA przez SILENCE_LIMIT -> wróć do własnej regulacji */
    if (s_silence < 60000) s_silence++;
    if (s_silence > SILENCE_LIMIT && s_mode == MODE_MANUAL_POS) s_mode = MODE_AUTO;

    /* odkamienianie: co g_cfg.descale_d dni pełny skok zaworu (gdy silnik wolny) — anti-calc + rekalibracja */
    if (!g_cfg.descale_d) s_descale = 0;
    else if (s_descale < (uint32_t)g_cfg.descale_d * 86400UL) s_descale++;
    else if (!motor_is_busy()) { s_descale = 0; motor_calibrate(CAL_SRC_DESCALE); }

    /* BOOST: zawór otwarty do końca czasu (nadrzędny nad oknem i trybem) */
    if (s_boost) { if (--s_boost == 0) { s_boost = 1; thermostat_boost(0); } return; }

    /* detekcja otwartego okna po nagłym spadku temperatury — tylko w AUTO (własna regulacja /
     * failsafe bez HA); w MANUAL zaworem steruje HA/BT z własnym czujnikiem okna */
    if (s_mode != MODE_AUTO) {
        s_window = 0; s_win_t = 0; s_win_ref = thermostat_get_temp();   /* świeże odniesienie na powrót do AUTO */
    } else if (g_cfg.win_min) {
        int16_t t = thermostat_get_temp();
        if (!s_window) {
            if (++s_win_t >= WIN_WINDOW_S) {
                if (s_win_ref - t >= WIN_DROP_X10) {   /* nagły spadek => okno otwarte */
                    s_window = 1; s_win_min = t; s_win_t = 0;
                    motor_set_percent(0);              /* zamknij zawór */
                }
                s_win_ref = t; s_win_t = 0;
            }
        } else {                                       /* okno otwarte: zawór zamknięty */
            if (t < s_win_min) s_win_min = t;
            if (t - s_win_min >= WIN_REOPEN_X10 || ++s_win_t >= (uint16_t)g_cfg.win_min * 60) {
                s_window = 0; s_win_ref = t; s_win_t = 0;   /* okno zamknięte / timeout => wznów */
            }
        }
        if (s_window) return;                          /* pomiń regulację gdy okno otwarte */
    }

    if (s_mode != MODE_AUTO) return;      /* MANUAL: pozycja sterowana przez HA/BT */

    eff = thermostat_get_temp();          /* temperatura efektywna (×10): NTC + korekta (menu 1 / HA) */
    err = s_target - eff;                 /* >0 = za zimno */

    if (err > -DEAD_X10 && err < DEAD_X10)
        return;                           /* martwa strefa — trzymaj pozycję (quasi-PI) */

    if (err <= 0)             pos = 0;                      /* ciepło -> zamknij */
    else if (err >= g_cfg.pband_x10) pos = 100;             /* daleko -> pełne */
    else                      pos = (int16_t)((err * 100) / g_cfg.pband_x10);

    /* kwantyzacja: ruszaj tylko gdy skrajność albo zmiana >= MOVE_MIN */
    d = pos - (int16_t)s_last_pos; if (d < 0) d = -d;
    if (pos == 0 || pos == 100 || d >= MOVE_MIN) {
        s_last_pos = (uint8_t)pos;
        motor_set_percent((uint8_t)pos);
    }
}
