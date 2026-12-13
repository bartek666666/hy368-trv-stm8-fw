/* ui.c — interfejs użytkownika wzorowany na instrukcji HY368 (Hysen/Moes).
 *
 * Normalnie LCD wyłączony. Domek krótko: NASTAWA ↔ TEMPERATURA (działa też przy blokadzie).
 * +/− krótko: z OFF/TEMP → NASTAWA; na NASTAWIE (odblokowane) nastawa ±0,5 °C.
 * Długie (3 s): − = blokada/odblokowanie, + = BOOST, domek = menu ustawień
 * (+ i domek zablokowane przy blokadzie). Dowolny krótki klawisz przerywa BOOST.
 * Menu (SET, mała cyfra = nr pozycji): domek = następna, +/− = zmiana,
 * 10 s bez dotyku = zapis i wyjście. Błędy: E1 = silnik/skok, E2 = czujnik, E3 = ping-pong (fałszywe krańce).
 * Kalibracja: „Ad” + krok 1 (otwieranie) / 2 (zamykanie). Autodobór silnika: „AU” + krok.
 */
#include "config.h"
#include "cfg.h"
#include "lcd.h"
#include "buttons.h"
#include "thermostat.h"
#include "motor.h"
#include "ntc.h"
#include "battery.h"
#include "uart_tuya.h"
#include "ui.h"
#include "autotune.h"

#define UI_IDLE_T     40     /* × 250 ms = 10 s: wygaszenie / wyjście z menu */
#define AUTOLOCK_T  2400     /* × 250 ms = 10 min bez obsługi */
#define LOCK_FLASH_T   8     /* × 250 ms: miganie klucza po próbie przy blokadzie */

enum { S_OFF, S_SETPT, S_TEMP, S_MENU };
enum { M_CORR, M_WIN, M_ALOCK, M_SPMIN, M_SPMAX, M_BOOST, M_VALVE, M_DESC, M_FLIP, M_LCD, M_BRIGHT, M_BATT, M_FSAFE, M_SPEED, M_PBAND, M_RESET, M_CAL, M_UNJAM, M_ATMIN, M_AUTO, M_PAIR, M_N };

static uint8_t  s_state = S_OFF, s_item, s_act, s_rst;
static uint8_t  s_blink, s_lockfl, s_cal, s_dirty;
static uint8_t  s_pwm0;                       /* prędkość przy wejściu do menu (zmiana -> kalibracja) */
static uint16_t s_idle, s_noop;
static uint8_t  s_set_adj;          /* 1 = ręczna zmiana nastawy (+/-) -> ikona SET */

static void status_icons(void)
{
    lcd_icon(IC_MINUS); lcd_icon(IC_PLUS); lcd_icon(IC_HOME);      /* podpisy pól dotykowych */
    if (s_lockfl ? (s_lockfl & 1) : g_cfg.key_lock) lcd_icon(IC_KEYLOCK);
    if (uart_net_joined())                          lcd_icon(IC_NET);
    if (battery_get_pct() < 15 && s_blink)          lcd_icon(IC_BATLOW);
    if (thermostat_window_open())                   lcd_icon(IC_WINDOW);
    if (thermostat_get_mode() == MODE_AUTO)         lcd_icon(IC_AUTO);
    if (motor_is_busy())                            lcd_icon(IC_VALVE);
    if (thermostat_boost_active())                  lcd_icon(IC_BOOST);
}

/* zamiast liczby kod błędu; zwraca 1 gdy wyświetlono */
static uint8_t show_error(void)
{
    motor_fault_t mf = motor_get_fault();
    uint8_t code = ntc_fault() ? 2 : (mf == MF_PINGPONG ? 3 : (mf != MF_OK ? 1 : 0));
    if (!code) return 0;
    lcd_glyph(0, G_E); lcd_digit(1, code);
    return 1;
}

static void menu_render(void)
{
    lcd_icon(IC_SET);
    lcd_icon(IC_MINUS); lcd_icon(IC_PLUS); lcd_icon(IC_HOME);      /* podpisy pól (zmiana / dalej) */
    switch (s_item) {
    case M_CORR:  lcd_digit(2, 1);                                                  /* −9,0..+9,0 °C */
                  { int8_t c = g_cfg.temp_corr_x10; uint8_t a = (uint8_t)(c < 0 ? -c : c);
                    if (c < 0) lcd_glyph(0, G_MINUS);
                    lcd_digit(1, (uint8_t)(a / 10)); if (a % 10 >= 5) lcd_icon(IC_HALF); }
                  lcd_icon(IC_DEGC); break;
    case M_WIN:   lcd_digit(2, 2); lcd_icon(IC_WINDOW);
                  if (g_cfg.win_min) lcd_num2(g_cfg.win_min, 0);
                  else { lcd_glyph(0, G_MINUS); lcd_glyph(1, G_MINUS); }      /* „--” = wyłączone */
                  break;
    case M_ALOCK: lcd_digit(2, 3); lcd_icon(IC_KEYLOCK); lcd_digit(1, g_cfg.autolock); break;
    case M_SPMIN: lcd_digit(2, 4); lcd_num2(g_cfg.sp_min, 0); lcd_icon(IC_DEGC); break;
    case M_SPMAX: lcd_digit(2, 5); lcd_num2(g_cfg.sp_max, 0); lcd_icon(IC_DEGC); break;
    case M_BOOST: lcd_digit(2, 6); lcd_num2(g_cfg.boost_10s, 0); lcd_icon(IC_BOOST); break;   /* ×10 s */
    case M_VALVE: lcd_digit(2, 7); lcd_num2(motor_get_percent(), 0); lcd_icon(IC_VALVE); break;
    case M_DESC:  lcd_digit(2, 8); lcd_icon(IC_VALVE);                              /* odkamienianie [dni] */
                  if (g_cfg.descale_d) lcd_num2(g_cfg.descale_d, 0);
                  else { lcd_glyph(0, G_MINUS); lcd_glyph(1, G_MINUS); }
                  break;
    case M_FLIP:  lcd_digit(2, 9); lcd_digit(1, g_cfg.flip); break;
    case M_LCD:   lcd_glyph(2, G_L); lcd_digit(1, g_cfg.lcd_always); break;          /* stałe podświetlenie */
    case M_BRIGHT: lcd_glyph(2, G_J); lcd_digit(1, g_cfg.lcd_bright); break;         /* jasność 1..8 */
    case M_BATT:  lcd_glyph(2, G_b); lcd_glyph(1, g_cfg.bat_type ? G_L : G_A); break; /* bateria: A = AA, L = LiFePO4 */
    case M_FSAFE: lcd_glyph(2, G_F); lcd_num2((uint8_t)(g_cfg.failsafe_h2 / 2), 0);  /* failsafe [h], „.5” */
                  if (g_cfg.failsafe_h2 & 1) lcd_icon(IC_HALF);
                  break;
    case M_SPEED: lcd_glyph(2, G_n); lcd_num2(g_cfg.motor_pwm, 0); break;             /* prędkość silnika [%] */
    case M_PBAND: lcd_glyph(2, G_P); lcd_digit(1, (uint8_t)(g_cfg.pband_x10 / 10));   /* pasmo regulatora °C */
                  if (g_cfg.pband_x10 % 10 >= 5) lcd_icon(IC_HALF);
                  lcd_icon(IC_DEGC); break;
    case M_RESET: lcd_glyph(2, G_A); lcd_num2(s_rst, 1); break;                      /* 88 -> 00 */
    case M_CAL:   lcd_glyph(0, G_A); lcd_glyph(1, G_d); if (s_act) lcd_digit(2, 1); break;
    case M_UNJAM: lcd_glyph(0, G_o); lcd_glyph(1, G_d); if (s_act) lcd_digit(2, 1); break;   /* odklinowanie */
    case M_ATMIN: lcd_glyph(2, G_U); lcd_num2(g_cfg.at_min_pwm, 0); break;          /* min. prędkość autodoboru [%] */
    case M_AUTO:  lcd_glyph(0, G_A); lcd_glyph(1, G_U); if (s_act) lcd_digit(2, 1); break;   /* autodobór */
    case M_PAIR:  lcd_glyph(0, G_P); lcd_glyph(1, G_A); if (s_blink) lcd_icon(IC_NET);
                  if (s_act) lcd_digit(2, 1); break;
    }
}

/* jasność z menu J; przed wygaszeniem (ostatnie FADE_T ticków) schodkowo w dół */
#define FADE_T 8
static void apply_bright(void)
{
    uint8_t lv = g_cfg.lcd_bright;
    if (!g_cfg.lcd_always && s_state != S_MENU && UI_IDLE_T - s_idle <= FADE_T) {
        uint8_t left = (uint8_t)(UI_IDLE_T - s_idle);
        if (left < lv) lv = left;
    }
    lcd_set_bright((uint8_t)(lv - 1));
}

static void render(void)
{
    apply_bright();
    lcd_clear();
    switch (s_state) {
    case S_SETPT:
        if (show_error()) ;
        else if (thermostat_get_mode() == MODE_OFF) { lcd_digit(0, 0); lcd_glyph(1, G_F); lcd_glyph(2, G_F); }
        else lcd_temp(thermostat_get_target());
        if (s_set_adj) lcd_icon(IC_SET);                         /* ręczna zmiana nastawy */
        status_icons(); break;
    case S_TEMP:  if (!show_error()) lcd_temp(thermostat_get_temp());   status_icons(); break;
    case S_MENU:  menu_render(); break;
    default: break;
    }
    lcd_show();
}

static void go_off(void)
{
    if (s_dirty) { cfg_save(); s_dirty = 0; }      /* zapis nastawy/blokady dopiero przy wygaszeniu */
    s_state = S_OFF; s_set_adj = 0;
    lcd_off();
}

static void menu_exit(void)
{
    thermostat_set_target(thermostat_get_target());   /* przytnij do nowych granic min/max */
    cfg_save(); s_dirty = 0;
    if (g_cfg.motor_pwm != s_pwm0) { s_pwm0 = g_cfg.motor_pwm; motor_calibrate(CAL_SRC_SPEED); }   /* skok w czasie zależy od prędkości */
    uart_request_report();
    uart_request_settings();
    uart_request_cal(0);
    s_state = S_SETPT;
}

static void menu_adj(int8_t d)
{
    int8_t v;
    switch (s_item) {
    case M_CORR:  { int16_t c = g_cfg.temp_corr_x10;                     /* krok 0,5 °C (wartość z HA -> do siatki) */
                    c = (int16_t)(c / 5 * 5 + d * 5);
                    if (c >= -90 && c <= 90) g_cfg.temp_corr_x10 = (int8_t)c; } break;
    case M_WIN:   if (d > 0) { g_cfg.win_min = g_cfg.win_min ? (uint8_t)(g_cfg.win_min + 5) : 5;
                               if (g_cfg.win_min > 60) g_cfg.win_min = 60; }
                  else g_cfg.win_min = (g_cfg.win_min <= 5) ? 0 : (uint8_t)(g_cfg.win_min - 5);
                  break;
    case M_ALOCK: g_cfg.autolock ^= 1; break;
    case M_SPMIN: v = (int8_t)(g_cfg.sp_min + d); if (v >= 5 && v <= 15) g_cfg.sp_min = (uint8_t)v; break;
    case M_SPMAX: v = (int8_t)(g_cfg.sp_max + d); if (v >= 16 && v <= 35) g_cfg.sp_max = (uint8_t)v; break;
    case M_BOOST: v = (int8_t)(g_cfg.boost_10s + d * 10); if (v >= 10 && v <= 90) g_cfg.boost_10s = (uint8_t)v; break;
    case M_DESC:  v = (int8_t)(g_cfg.descale_d + d); if (v >= 0 && v <= 14) g_cfg.descale_d = (uint8_t)v; break;
    case M_FLIP:  g_cfg.flip ^= 1; break;                       /* działa od razu na podglądzie */
    case M_LCD:   g_cfg.lcd_always ^= 1; break;
    case M_BRIGHT: v = (int8_t)(g_cfg.lcd_bright + d); if (v >= 1 && v <= 8) g_cfg.lcd_bright = (uint8_t)v; break;
    case M_BATT:  g_cfg.bat_type ^= 1; break;
    case M_FSAFE: v = (int8_t)(g_cfg.failsafe_h2 + d); if (v >= 1 && v <= 24) g_cfg.failsafe_h2 = (uint8_t)v; break;
    case M_SPEED: v = (int8_t)(g_cfg.motor_pwm + d * 10); if (v >= MOTOR_PWM_MIN && v <= MOTOR_PWM_MAX) g_cfg.motor_pwm = (uint8_t)v; break;
    case M_ATMIN: v = (int8_t)(g_cfg.at_min_pwm + d * 10); if (v >= 40 && v <= MOTOR_PWM_MAX) g_cfg.at_min_pwm = (uint8_t)v; break;
    case M_PBAND: v = (int8_t)(g_cfg.pband_x10 / 5 * 5 + d * 5); if (v >= 5 && v <= 60) g_cfg.pband_x10 = (uint8_t)v; break;
    case M_RESET: s_rst = s_rst ? 0 : 88; break;
    case M_CAL:
    case M_UNJAM:
    case M_AUTO:
    case M_PAIR:  s_act ^= 1; break;
    default: break;                                              /* M_VALVE: tylko podgląd */
    }
}

static void menu_event(uint8_t ev)
{
    switch (ev) {
    case EV_SHORT_PLUS:  menu_adj(+1); break;
    case EV_SHORT_MINUS: menu_adj(-1); break;
    case EV_LONG_MODE:   menu_exit(); break;
    case EV_SHORT_MODE:
        if (s_item == M_RESET && s_rst == 0) {                 /* reset fabryczny + rekalibracja */
            cfg_defaults(); cfg_save(); s_pwm0 = g_cfg.motor_pwm;
            thermostat_set_target((int16_t)g_cfg.last_setpoint * 5);
            motor_calibrate(CAL_SRC_RESET); menu_exit(); return;
        }
        if (s_item == M_CAL  && s_act) { motor_calibrate(CAL_SRC_MENU_AD); menu_exit(); return; }
        if (s_item == M_UNJAM && s_act) { motor_unjam(); menu_exit(); return; }
        if (s_item == M_AUTO && s_act) { menu_exit(); autotune_start(); return; }
        if (s_item == M_PAIR && s_act) { uart_request_pairing(); menu_exit(); return; }
        if (++s_item >= M_N) { menu_exit(); return; }
        s_act = 0; s_rst = 88;
        break;
    default: break;
    }
}

static void lock_feedback(void) { s_lockfl = LOCK_FLASH_T; if (s_state == S_OFF) s_state = S_SETPT; }

void ui_event(uint8_t ev)
{
    s_noop = 0;
    if (s_state == S_MENU) { menu_event(ev); goto show; }

    if (thermostat_boost_active() && ev <= EV_SHORT_MODE) {      /* dowolny krótki klawisz przerywa BOOST */
        thermostat_boost(0); uart_request_report();
        if (s_state == S_OFF) s_state = S_SETPT;
        goto show;
    }

    switch (ev) {
    case EV_LONG_MINUS:                                          /* blokada działa też z OFF */
        g_cfg.key_lock ^= 1; s_dirty = 1; uart_request_report();
        lock_feedback(); break;
    case EV_LONG_PLUS:
        if (g_cfg.key_lock) { lock_feedback(); break; }
        thermostat_boost(1); uart_request_report();
        if (s_state == S_OFF) s_state = S_SETPT;
        break;
    case EV_LONG_MODE:
        if (g_cfg.key_lock) { lock_feedback(); break; }
        autotune_abort();                                        /* menu (prędkość/czułość ręcznie) przerywa dobór */
        s_state = S_MENU; s_item = 0; s_act = 0; s_rst = 88; s_pwm0 = g_cfg.motor_pwm; s_set_adj = 0;
        break;
    case EV_SHORT_MODE:
        s_state = (s_state == S_SETPT) ? S_TEMP : S_SETPT; s_set_adj = 0;
        break;
    case EV_SHORT_PLUS:
    case EV_SHORT_MINUS:
        if (s_state != S_SETPT) { s_state = S_SETPT; break; }   /* pierwsze dotknięcie tylko budzi */
        if (g_cfg.key_lock) { lock_feedback(); break; }
        if (thermostat_get_mode() == MODE_OFF) thermostat_set_mode(MODE_AUTO);   /* +/- wyłącza OFF */
        thermostat_set_target((int16_t)(thermostat_get_target() + (ev == EV_SHORT_PLUS ? 5 : -5)));
        thermostat_clear_ha_setpoint();   /* zmiana na głowicy ma pójść w raporcie, nie echo BT */
        s_dirty = 1; s_set_adj = 1; uart_request_report();
        break;
    default: break;
    }
show:
    s_idle = 0;
    if (s_state != S_OFF) { lcd_on(); render(); }
}

/* 1 = ekran zgaszony, brak menu/kalibracji — UI nie potrzebuje ticku */
uint8_t ui_can_sleep(void)
{
    return s_state == S_OFF && !lcd_is_on() && !g_cfg.lcd_always && !s_cal;
}

void ui_task(void)
{
    uint8_t ph = motor_cal_phase();
    s_blink ^= 1;
    if (s_lockfl) s_lockfl--;

    if (g_cfg.autolock && !g_cfg.key_lock) {                     /* auto-blokada po 10 min */
        if (++s_noop >= AUTOLOCK_T) { s_noop = 0; g_cfg.key_lock = 1; cfg_save(); uart_request_report(); }
    }

    if (ph) {                                                    /* kalibracja: „Ad” + krok 1/2/3; HOME: „--” + domek; odklinowanie: „od” */
        s_cal = 1; lcd_on(); lcd_clear();
        if (ph == 4) { lcd_glyph(0, G_MINUS); lcd_glyph(1, G_MINUS); lcd_icon(IC_HOME); }
        else if (ph == 5) { lcd_glyph(0, G_o); lcd_glyph(1, G_d); }
        else { lcd_glyph(0, G_A); lcd_glyph(1, autotune_state() == AT_RUNNING ? G_U : G_d); lcd_digit(2, ph); }
        lcd_icon(IC_VALVE);
        lcd_show();
        return;
    }
    if (s_cal) {                                                 /* koniec kalibracji: OK -> wygaś, błąd -> E1 */
        s_cal = 0; s_idle = 0;
        s_state = (motor_get_fault() != MF_OK) ? S_SETPT : S_OFF;
    }

    if (s_state == S_OFF) {
        if (!g_cfg.lcd_always) { if (lcd_is_on()) go_off(); return; }
        s_state = S_SETPT;                                       /* stałe podświetlenie: nastawa zamiast OFF */
    }
    if (++s_idle >= UI_IDLE_T) {
        if (s_state == S_MENU) menu_exit();
        if (!g_cfg.lcd_always) { go_off(); return; }
        if (s_dirty) { cfg_save(); s_dirty = 0; }
        s_idle = 0; s_state = S_SETPT;
    }
    lcd_on();                                                    /* bez efektu, gdy już włączony */
    render();
}

void ui_lamp_test(void) { lcd_on(); lcd_all(); lcd_show(); }

void ui_show_ad(uint8_t n)
{
    lcd_on(); lcd_clear();
    lcd_glyph(0, G_A); lcd_glyph(1, G_d); lcd_digit(2, n);
    lcd_show();
}
