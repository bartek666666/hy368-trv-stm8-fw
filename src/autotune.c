/* autotune.c — autodobór prędkości/czułości silnika, tylko na wyraźne polecenie (menu „AU” / DP35).
 * Cel: najciszej. Prędkość od g_cfg.at_min_pwm (menu „U” / DP37, domyślnie 40) do 90 co 10; przy każdej czułość zaczyna od 8 i idzie wg typu błędu:
 *   fałszywy kraniec (MF_STALL_UNEXPECTED, albo skoki niezgodne) -> wyżej: 10, 12, 16
 *   kraniec niewykryty (MF_NO_MOVE, limit fazy)                     -> niżej: 6, 5 (Kuchnia V7.2: 9 -> E1, 5 OK)
 * Czułość 3..10 = kraniec w jednej przerwie PWM, 11..20 = dwie z rzędu — stąd 10 przed 12.
 * Zmiana kierunku albo 3 próby przy jednej prędkości -> następna prędkość.
 * Zestaw udany = 2 kalibracje bez błędu, skok (czas zamykania) zgodny ±10 %. Pierwszy udany wygrywa.
 * Żaden nie przeszedł -> poprzednie ustawienia, kalibracja z nimi i stan AT_FAILED.
 * Każda próba wysyła raport kalibracji (DP 29–34), więc przebieg widać w historii HA — następna
 * kalibracja rusza dopiero AT_GAP_MS później (motor_calibrate() zeruje raport; bez przerwy ginął przed wysłaniem).
 */
#include "config.h"
#include "cfg.h"
#include "motor.h"
#include "uart_tuya.h"
#include "power.h"
#include "autotune.h"

#define AT_PWM_MAX 90
#define AT_TRIES  3                               /* prób na prędkość */
static const uint8_t SENS_UP[3] = { 10, 12, 16 };
static const uint8_t SENS_DN[2] = { 6, 5 };
#define AT_GAP_MS 3000u                           /* przerwa po kalibracji: raport zdąży wyjść przez UART */

static uint8_t  s_state = AT_IDLE;
static uint8_t  s_spd, s_sens, s_try, s_ui, s_di, s_dir;   /* s_dir: 0 start, 1 w górę, 2 w dół */
static uint8_t  s_pass, s_cnt, s_restore;
static uint8_t  s_prev_pwm, s_prev_sens;
static uint16_t s_close1;
static uint8_t  s_hold;                           /* 1 = kalibracja czeka do s_at */
static uint32_t s_at;
static uint8_t  s_trial;                          /* numer próby (kalibracji) od startu — DP 39 */
static uint8_t  s_last_f;                         /* wynik ostatniej: fault 0..2, 3 = skoki niezgodne */

static void set_state(uint8_t st){ s_state = st; uart_request_cal(st == AT_OK || st == AT_FAILED); }   /* koniec z powtórkami */

static void restore(void)
{
    g_cfg.motor_pwm = s_prev_pwm; g_cfg.stall_debounce = s_prev_sens;
    cfg_save(); uart_request_settings();
}

static void calibrate(void){ s_cnt = motor_cal_done_cnt(); s_trial++; motor_calibrate(CAL_SRC_AUTOTUNE); }
static void calibrate_later(void){ s_hold = 1; s_at = g_ms + AT_GAP_MS; }

static void try_start(void)
{
    g_cfg.motor_pwm = s_spd;
    g_cfg.stall_debounce = s_sens;
    s_pass = 1;
    calibrate_later();
}

static void speed_reset(void){ s_sens = 8; s_try = 0; s_ui = 0; s_di = 0; s_dir = 0; }

/* próba nieudana: up = 1 -> czułość w górę (fałszywy kraniec), 0 -> w dół (kraniec niewykryty) */
static void next_try(uint8_t up)
{
    uint8_t ok;
    if (up) { ok = s_dir != 2 && s_ui < sizeof(SENS_UP); if (ok) { s_dir = 1; s_sens = SENS_UP[s_ui++]; } }
    else    { ok = s_dir != 1 && s_di < sizeof(SENS_DN); if (ok) { s_dir = 2; s_sens = SENS_DN[s_di++]; } }
    if (!ok || ++s_try >= AT_TRIES) {
        /* osobno: SDCC 4.x przy `(s_spd += 10) > MAX` zapisywał s_spd tylko w gałęzi > MAX — prędkość stała
         * w miejscu, autodobór krążył 40/8 -> 40/10 bez końca (HW 2026-12-06, Ł2 podłogówka) */
        s_spd += 10;
        if (s_spd > AT_PWM_MAX) { restore(); s_restore = 1; calibrate_later(); return; }   /* nic nie przeszło */
        speed_reset();
    }
    try_start();
}

void autotune_start(void)
{
    if (s_state == AT_RUNNING) return;
    s_prev_pwm = g_cfg.motor_pwm; s_prev_sens = g_cfg.stall_debounce;
    s_spd = g_cfg.at_min_pwm; speed_reset(); s_restore = 0; s_trial = 0; s_last_f = 0;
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
    if (r->fault == 0) {
        if (s_pass == 1) { s_close1 = r->close; s_pass = 2; calibrate_later(); return; }
        if ((r->close > s_close1 ? r->close - s_close1 : s_close1 - r->close) <= s_close1 / 10) {
            cfg_save(); uart_request_settings();      /* zestaw udany: prędkość + czułość zostają (+ raport DP 25/…) */
            set_state(AT_OK);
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
 * się między próbami): nr próby | prędkość i czułość następnej | try<<6 | dir<<4 | pass<<2 | wynik ostatniej */
uint32_t autotune_trace(void)
{
    uint8_t b = (uint8_t)((s_try << 6) | (s_dir << 4) | (s_pass << 2) | (s_last_f & 3));
    return ((uint32_t)s_trial << 24) | ((uint32_t)s_spd << 16) | ((uint16_t)s_sens << 8) | b;
}
