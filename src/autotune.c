/* autotune.c — autodobór prędkości/czułości/trwałości krańca, tylko na wyraźne polecenie (menu „AU” / DP35).
 * Cel: najciszej, ale z pełnym skokiem. Prędkość od 90 W DÓŁ co 10 do g_cfg.at_min_pwm (menu „U” / DP37);
 * skok wzorcowy = najdłuższe zamykanie z dotąd udanych prędkości (od 90: najmocniejszy docisk). Niższa
 * prędkość przechodzi, gdy jej zamykanie trwa ≥ 95 % wzorca — wolniej nie da się przejechać tego samego skoku szybciej, więc krótszy = silnik stanął
 * na sprężynie przed gniazdem (Ł2 kaloryfer 12.2026: 60 % 26,6 s, 80 % 39,3 s = „nie domyka”).
 * Pierwsza prędkość, która nie przejdzie, kończy dobór: zostaje ostatnia dobra (+ kalibracja z nią).
 * Przy każdej prędkości czułość startuje od 7,5 (15 półpróbek po 0,05 ms), trwałość 1, i idzie wg typu błędu krokiem 0,5:
 *   fałszywy kraniec (MF_STALL_UNEXPECTED, albo skoki niezgodne) -> wyżej: 8 … 9,5, potem 9,0 z trwałością 2, 3
 *   kraniec niewykryty (MF_NO_MOVE, limit fazy)                     -> niżej: 7 … 5,0
 * Czułość ≤ okna próbkowania (1 ms = 10,0); 10 i więcej prawie nie wykrywały krańca (v1.0.3: 1 ok / 19 brak).
 * Zmiana kierunku albo koniec skali = prędkość nie przeszła.
 * Zestaw udany = 2 kalibracje bez błędu, skok (czas zamykania) zgodny ±10 %.
 * 90 nie przeszło -> poprzednie ustawienia, kalibracja z nimi i stan AT_FAILED.
 * Każda próba wysyła raport kalibracji (DP 29–34, 46), więc przebieg widać w historii HA — następna
 * kalibracja rusza dopiero AT_GAP_MS później (motor_calibrate() zeruje raport; bez przerwy ginął przed wysłaniem).
 */
#include "config.h"
#include "cfg.h"
#include "motor.h"
#include "uart_tuya.h"
#include "power.h"
#include "autotune.h"

#define AT_PWM_MAX 90
#define AT_SENS_START  15                         /* 7,5 — półpróbki 0,05 ms */
#define AT_SENS_UP_MAX 19                         /* 9,5 */
#define AT_SENS_DN_MIN 10                         /* 5,0 */
#define AT_SENS_PER    18                         /* 9,0 — czułość przy trwałości 2 i 3 */
#define AT_PER_MAX      3
#define AT_PWM_STEP    10
#define AT_GAP_MS 3000u                           /* przerwa po kalibracji: raport zdąży wyjść przez UART */

static uint8_t  s_state = AT_IDLE;
static uint8_t  s_spd, s_sens, s_per, s_try, s_dir;   /* s_dir: 0 start, 1 w górę, 2 w dół */
static uint8_t  s_pass, s_cnt, s_restore;
static uint8_t  s_prev_pwm, s_prev_sens, s_prev_per;
static uint16_t s_close1;
static uint16_t s_ref;                            /* skok wzorcowy [ms]: najdłuższe zamykanie z udanych prędkości, 0 = brak */
static uint8_t  s_best_pwm, s_best_sens, s_best_per;   /* ostatni dobry zestaw, s_best_pwm 0 = brak */
static uint8_t  s_final;                          /* 1 = kalibracja końcowa z ostatnim dobrym zestawem */
static uint8_t  s_hold;                           /* 1 = kalibracja czeka do s_at */
static uint32_t s_at;
static uint8_t  s_trial;                          /* numer próby (kalibracji) od startu — DP 39 */
static uint8_t  s_last_f;                         /* wynik ostatniej: fault 0..2, 3 = skoki niezgodne */

static void set_state(uint8_t st){ s_state = st; uart_request_cal(st == AT_OK || st == AT_FAILED); }   /* koniec z powtórkami */

static void restore(void)
{
    g_cfg.motor_pwm = s_prev_pwm; g_cfg.stall_debounce = s_prev_sens; g_cfg.stall_periods = s_prev_per;
    cfg_save(); uart_request_settings();
}

static void calibrate(void){ s_cnt = motor_cal_done_cnt(); s_trial++; motor_calibrate(CAL_SRC_AUTOTUNE); }
static void calibrate_later(void){ s_hold = 1; s_at = g_ms + AT_GAP_MS; }

static void try_start(void)
{
    g_cfg.motor_pwm = s_spd;
    g_cfg.stall_debounce = s_sens;
    g_cfg.stall_periods = s_per;
    s_pass = 1;
    calibrate_later();
}

static void speed_reset(void){ s_sens = AT_SENS_START; s_per = 1; s_try = 0; s_dir = 0; }

/* koniec schodzenia: wraca ostatni dobry zestaw; jego skok trzeba zmierzyć jeszcze raz (w EEPROM jest skok
 * z nieudanej, niższej prędkości) */
static void finish_best(void)
{
    s_spd = s_best_pwm; s_sens = s_best_sens; s_per = s_best_per;
    g_cfg.motor_pwm = s_best_pwm; g_cfg.stall_debounce = s_best_sens; g_cfg.stall_periods = s_best_per;
    s_final = 1;
    calibrate_later();
}

/* zestaw udany przy s_spd (skok = krótszy z dwóch pomiarów, w ms) */
static void speed_ok(uint16_t close)
{
    if (s_ref && close < s_ref - s_ref / 20) { finish_best(); return; }   /* za krótki skok: stanął przed gniazdem */
    if (close > s_ref) s_ref = close;                  /* wzorzec = najdłuższy dotąd skok (najdalej dojechał) */
    s_best_pwm = s_spd; s_best_sens = s_sens; s_best_per = s_per;
    if (s_spd < g_cfg.at_min_pwm + AT_PWM_STEP) {     /* doszedł do minimum: bieżąca kalibracja jest z tym zestawem */
        cfg_save(); uart_request_settings();          /* zestaw udany: prędkość, czułość, trwałość zostają (+ raport DP 25/…) */
        set_state(AT_OK);
        return;
    }
    s_spd -= AT_PWM_STEP;
    speed_reset();
    try_start();
}

/* próba nieudana: up = 1 -> czułość w górę (fałszywy kraniec), 0 -> w dół (kraniec niewykryty) */
static void next_try(uint8_t up)
{
    uint8_t ok = 0;
    if (up && s_dir != 2) {
        s_dir = 1;
        if (s_per == 1 && s_sens < AT_SENS_UP_MAX) { s_sens++; ok = 1; }
        else if (s_per < AT_PER_MAX) { s_per++; s_sens = AT_SENS_PER; ok = 1; }   /* czułość wyczerpana: trwałość */
    } else if (!up && s_dir != 1) {
        s_dir = 2;
        if (s_sens > AT_SENS_DN_MIN) { s_sens--; ok = 1; }
    }
    if (ok) s_try++;
    else {
        /* osobno: SDCC 4.x przy `(s_spd += 10) > MAX` zapisywał s_spd tylko w gałęzi > MAX — prędkość stała
         * w miejscu, autodobór krążył 40/8 -> 40/10 bez końca (HW 2026-12-06, Ł2 podłogówka) */
        if (s_best_pwm) { finish_best(); return; }    /* niższa prędkość nie przeszła: zostaje ostatnia dobra */
        restore(); s_restore = 1; calibrate_later(); return;   /* 90 nie przeszło */
    }
    try_start();
}

void autotune_start(void)
{
    if (s_state == AT_RUNNING) return;
    s_prev_pwm = g_cfg.motor_pwm; s_prev_sens = g_cfg.stall_debounce; s_prev_per = g_cfg.stall_periods;
    s_spd = AT_PWM_MAX; speed_reset(); s_restore = 0; s_trial = 0; s_last_f = 0;
    s_ref = 0; s_best_pwm = 0; s_final = 0;
    set_state(AT_RUNNING);
    try_start();
    s_hold = 0; calibrate();                          /* pierwsza od razu */
}

void autotune_service(void)
{
    const cal_report_t *r;
    if (s_state != AT_RUNNING) return;
    if (s_hold) { if ((int32_t)(g_ms - s_at) >= 0) { s_hold = 0; calibrate(); } return; }
    if (motor_cal_done_cnt() == s_cnt) return;
    r = motor_cal_report();
    s_last_f = r->fault;
    if (s_restore) { s_restore = 0; set_state(AT_FAILED); return; }   /* kalibracja z poprzednimi ustawieniami */
    if (s_final) {
        s_final = 0;
        if (r->fault == 0) { cfg_save(); uart_request_settings(); set_state(AT_OK); }
        else { restore(); s_restore = 1; calibrate_later(); }
        return;
    }
    if (r->fault == 0) {
        if (s_pass == 1) { s_close1 = r->close; s_pass = 2; calibrate_later(); return; }
        if ((r->close > s_close1 ? r->close - s_close1 : s_close1 - r->close) <= s_close1 / 10) {
            uint32_t ms = (uint32_t)(r->close < s_close1 ? r->close : s_close1) * r->tdiv;   /* jedn. tdiv -> ms: porównanie między prędkościami */
            speed_ok(ms > 65535u ? 65535u : (uint16_t)ms);
            return;
        }
        s_last_f = 3;
        next_try(1);                                  /* skoki niezgodne: krótszy = fałszywy kraniec */
        return;
    }
    next_try(r->fault != MF_NO_MOVE);
}

void autotune_abort(void)
{
    if (s_state != AT_RUNNING) return;
    s_hold = 0;
    restore();
    set_state(AT_IDLE);
    motor_calibrate_later(CAL_SRC_SPEED);             /* skok zmierzony przy próbnej prędkości -> zmierz ponownie */
}

void autotune_preempt(uint8_t src)
{
    if (s_state != AT_RUNNING || src == CAL_SRC_AUTOTUNE) return;
    s_hold = 0;
    restore();                                        /* trwająca kalibracja ruszy już z poprzednimi ustawieniami */
    set_state(AT_IDLE);
}

uint8_t autotune_state(void){ return s_state; }

/* DP 39: stan w jednej wartości (raport ustawień moduł dzieli na kilka wiadomości — osobne DP mieszały
 * się między próbami): trwałość<<6 | nr próby (6 b) | prędkość | czułość następnej (półpróbki)
 * | min(try,3)<<6 | dir<<4 | pass<<2 | wynik ostatniej */
uint32_t autotune_trace(void)
{
    uint8_t t = (s_try > 3) ? 3 : s_try;
    uint8_t b = (uint8_t)((t << 6) | (s_dir << 4) | (s_pass << 2) | (s_last_f & 3));
    uint8_t h = (uint8_t)((s_per << 6) | (s_trial & 0x3F));
    return ((uint32_t)h << 24) | ((uint32_t)s_spd << 16) | ((uint16_t)s_sens << 8) | b;
}
