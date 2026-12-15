/* motor.c — maszyna stanów zaworu.
 * Mostek H (PE0-3 + PE6 EN, fazy z RE), PWM przez tick, detekcja stall na PC2
 * z debounce i "blankiem" rozruchu kompensowanym napięciem baterii, pozycja czasowa.
 */
#include "stm8l052.h"
#include "config.h"
#include "cfg.h"
#include "battery.h"
#include "motor.h"
#include "power.h"
#include "uart_tuya.h"
#include "autotune.h"

#define CAL_POS_REF 60000u   /* pozycja nadawana na krańcu otwarcia w kalibracji; zamykanie liczy w dół */

typedef enum { ST_IDLE, ST_OPEN, ST_CLOSE, ST_CAL_CLOSE, ST_CAL_OPEN, ST_CAL_OPEN2, ST_HOME, ST_UNJAM, ST_BRAKE, ST_ERR } mstate_t;

static volatile mstate_t s_state = ST_IDLE;
static volatile uint16_t s_pos_ms   = 0;     /* pozycja: czas od pełnego zamknięcia */
static volatile uint16_t s_target_ms= 0;     /* docelowa pozycja w ms */
static volatile uint16_t s_run_ms   = 0;     /* czas trwania bieżącego ruchu */
static volatile uint8_t  s_stall_cnt= 0;     /* kolejne półpróbki „brak EMF” w bieżącym oknie; 0xFF = kraniec */
static volatile uint8_t  s_stall_per= 0;     /* kolejne okna z zatrzymaniem (trwałość krańca) */
static volatile uint8_t  s_win_hit  = 0;     /* 1 = w bieżącym oknie osiągnięto próg czułości */
static volatile uint8_t  s_brake_ms = 0;
static mstate_t s_next = ST_IDLE;            /* ruch po hamowaniu (pauza między fazami kalibracji) */
static volatile uint8_t  s_moving   = 0;     /* 1 = mostek prowadzony przez motor_fast_tick() */
static volatile uint8_t  s_dir_open = 0;     /* kierunek bieżącego ruchu (1 = otwieranie) */
static volatile uint8_t  s_pwm_sub  = 0;     /* 0..199: pozycja w okresie PWM (×0,05 ms) */
static uint8_t  s_pwm_on   = 180;            /* ticki jazdy w okresie = 2 × wypełnienie % (g_cfg.motor_pwm) */
static volatile uint16_t s_blank_t = 0;      /* blank rozruchu bieżącego ruchu (×0,05 ms, odliczany) */
static uint8_t  s_tdiv = 0, s_tdiv_n = 1;     /* dzielnik taktu pozycji: 1 jedn. = s_tdiv_n ms */
/* otwieranie jest szybsze od zamykania: pozycja (w jednostkach czasu zamykania) rośnie przy otwieraniu
 * o valve_max_ms/valve_open_ms na jednostkę — Q8, reszta w akumulatorze */
static uint16_t s_open_q8 = 256;
static uint16_t s_acc8 = 0;
static uint8_t  s_retry = 0;
static motor_fault_t s_fault = MF_OK;
static uint8_t  s_target_pct = 0;
static cal_report_t s_rep;                   /* raport ostatniej kalibracji (DP 29–34, EEPROM diag) */
static uint8_t  s_rep_cnt = 0;               /* licznik zakończonych kalibracji (autodobór czeka na zmianę) */
static uint8_t  s_false_cnt = 0;             /* fałszywe krańce w ST_OPEN/ST_CLOSE od ostatniej udanej kalibracji (DP 38) */
static uint8_t  s_false_run = 0;             /* ... pod rząd (zeruje dojazd do celu / prawdziwy kraniec) */
static uint8_t  s_pp_recal = 0;              /* 1 = rekalibracja po ping-pongu już zużyta (do udanej kalibracji) */
static uint16_t s_ref_max = 0;               /* skok sprzed kalibracji (0 = brak) — odniesienie wiarygodności */
static uint8_t  s_cal_strict = 0;            /* 1 = kalibracja automatyczna: skok < połowy odniesienia = fałszywy kraniec */

/* ---- warstwa mostka H (fazy z RE) ---- */
/* spoczynek = stan OFW (bf51): PE0=0 PE1=1 PE2=0 PE3=1 — wszystkie klucze wyłączone.
 * (0000 włączało oba górne klucze = hamowanie do VDD, nie „coast”.) */
static void bridge_coast(void){ P_ODR(MOT_PORT) = (uint8_t)((P_ODR(MOT_PORT) & ~MOT_INMASK) | MOT_IN1 | MOT_IN3); }
static void bridge_brake(void){ P_ODR(MOT_PORT) |= MOT_INMASK; }      /* 1111 = zwarcie */
/* kierunek POTWIERDZONY na HW 2026-11-28: PE0,1 wysuwa trzpień (= zamyka zawór),
 * PE2,3 chowa trzpień (= otwiera). Wcześniej było odwrotnie. */
static void bridge_set(uint8_t pat){ P_ODR(MOT_PORT) = (uint8_t)((P_ODR(MOT_PORT) & ~MOT_INMASK) | pat); }
/* Wzorce z OFW (FUN_00bd05, stany 3/4 i 7/8). Przerwa PWM = jedna gałąź rozłączona (01),
 * druga dalej prowadzona; wtedy PC2 widzi napięcie indukowane silnika: kręci się -> PC2=0,
 * zablokowany -> PC2=1. Przy ciągłej jeździe PC2 zawsze 0 (probe20/21, HW 2026-11-29). */
#define PAT_OPEN_ON   (MOT_IN2 | MOT_IN3)             /* 0x0C: trzpień się chowa */
#define PAT_OPEN_OFF  (MOT_IN1 | MOT_IN2 | MOT_IN3)   /* 0x0E: przerwa + próbka PC2 */
#define PAT_CLOSE_ON  (MOT_IN0 | MOT_IN1)             /* 0x03: trzpień się wysuwa */
#define PAT_CLOSE_OFF (MOT_IN0 | MOT_IN1 | MOT_IN3)   /* 0x0B: przerwa + próbka PC2 */
#define PWM_PERIOD  200   /* ×0,05 ms = 10 ms (OFW: 100 ticków ~0,104 ms) */
#define PWM_SAMPLE   20   /* okno: próbkuj PC2 tylko w pierwszym 1 ms przerwy (silnik jeszcze nie zwolnił) */
static void motor_en(uint8_t on){ if(on) P_ODR(MOT_PORT)|=MOT_EN; else P_ODR(MOT_PORT)&=~MOT_EN; }

/* blank rozruchu: ignoruj stall przez N ms (prąd rozruchowy); dłużej przy słabej baterii */
static uint8_t inrush_blank_ms(void)
{
    uint16_t mv = battery_get_mv();
    if (mv < 2600) return 150;   /* słaba bateria: dłuższy rozbieg, mniej fałszywych stall */
    if (mv < 2900) return 120;
    return 104;                  /* OFW: 1000 ticków pełnej fazy na rozbieg (stan 3/7) */
}

/* ruszanie z krańca: mechanizm dociśnięty do oporu nie rusza w 104 ms, a v1.0.4 (licznik zerowany
 * w oknie) bierze to za kraniec — AU 12.2026: faza zamykania kończona po 0,1–0,7 s przy każdej
 * prędkości/czułości (Wiatrołap 43 próby -> failed), Ł2 podłogówka: fałszywe krańce przy ruszaniu z 0 % */
#define END_BLANK_MS   400u
#define PHASE_PAUSE_MS 200u      /* hamowanie między fazami kalibracji (dawniej zawracanie wprost) */
/* odklinowanie (menu „od” / DP 49): zamykanie pełną mocą przez stały czas, bez krańca, potem bazowanie.
 * Wiatrołap 12.2026: trzpień zakleszczony głębiej niż zamknięcie — każdy ruch kończył się „krańcem” zaraz
 * po blanku, w obu kierunkach; wyrwała go dopiero kalibracja z czułością 10 (silnik pchał dalej) */
#define UNJAM_MS      3000u

void motor_init(void){ bridge_coast(); motor_en(0); s_state = ST_IDLE; }

/* ---- ISR 1 ms: faza mostka + pozycja + czas ---- */
void motor_tick(void)
{
    if (s_state == ST_BRAKE || s_state == ST_ERR) { if (s_brake_ms) s_brake_ms--; return; }
    if (!s_moving) return;
    if (++s_tdiv < s_tdiv_n) return;
    s_tdiv = 0;

    s_run_ms++;                    /* mostek prowadzi motor_fast_tick() (PWM 0,1 ms) */

    /* pozycja */
    if (s_dir_open) {
        s_acc8 += s_open_q8;
        s_pos_ms += (uint8_t)(s_acc8 >> 8); s_acc8 &= 0xFF;
        if (s_pos_ms > 65000) s_pos_ms = 65000;
    }
    else { if (s_pos_ms) s_pos_ms--; }
}

/* ---- ISR 0,05 ms (w jeździe): PWM mostka + próbkowanie stall (schemat OFW FUN_00bd05) ----
 * rozbieg s_blank_t: pełna faza, bez próbkowania; potem okres 10 ms: jazda, przerwa (przy 90 %: 1 ms).
 * Okno = pierwsze PWM_SAMPLE ticków przerwy: PC2=1 (brak napięcia indukowanego) przez stall_debounce
 * półpróbek z rzędu = zatrzymanie w tym oknie; licznik zerowany na początku okna (v1.0.3 przechodził
 * przez przerwy — czułość ≥ okna prawie nigdy nie wykrywała krańca: 1 ok / 19 brak, HA 3–10.12.2026).
 * Kraniec = zatrzymanie w stall_periods kolejnych oknach (zacięcie zaworu chwilowe, kraniec trwały);
 * przy 1 — w tej samej chwili co dawniej. */
void motor_fast_tick(void)
{
    uint8_t on_pat, off_pat;
    if (!s_moving) return;
    if (s_dir_open) { on_pat = PAT_OPEN_ON;  off_pat = PAT_OPEN_OFF; }
    else            { on_pat = PAT_CLOSE_ON; off_pat = PAT_CLOSE_OFF; }
    if (s_blank_t) { s_blank_t--; bridge_set(on_pat); s_pwm_sub = 0; return; }
    if (++s_pwm_sub >= PWM_PERIOD) {
        s_pwm_sub = 0;
        if (!s_win_hit) s_stall_per = 0;            /* okno bez zatrzymania przerywa serię */
        s_win_hit = 0;
    }
    if (s_pwm_sub < s_pwm_on) { bridge_set(on_pat); return; }
    bridge_set(off_pat);
    if (s_stall_cnt == 0xFF) return;
    if (s_pwm_sub == s_pwm_on) s_stall_cnt = 0;     /* nowe okno */
    if (s_win_hit || s_pwm_sub >= s_pwm_on + PWM_SAMPLE) return;
    if (P_IDR(STALL_PORT) & STALL_PIN) {
        if (++s_stall_cnt >= g_cfg.stall_debounce) {
            s_win_hit = 1;
            if (++s_stall_per >= g_cfg.stall_periods) s_stall_cnt = 0xFF;   /* flaga stall (zatrzaśnięta) */
        }
    } else {
        s_stall_cnt = 0;
    }
}

uint8_t motor_moving(void){ return s_moving; }

static void enter_brake(void){ s_moving = 0; bridge_brake(); s_brake_ms = 30; s_next = ST_IDLE; s_state = ST_BRAKE; }
static void start_move(mstate_t st){
    uint16_t blank = inrush_blank_ms();
    s_moving = 0;                                   /* ISR nie rusza mostka w trakcie zmiany */
    s_next = ST_IDLE;
    /* z krańca: fazy kalibracji, homing, zwykła jazda z pozycji 0 / max */
    if (st != ST_OPEN && st != ST_CLOSE) blank = END_BLANK_MS;
    else if (s_pos_ms == 0 || s_pos_ms >= g_cfg.valve_max_ms) blank = END_BLANK_MS;
    s_run_ms = 0; s_stall_cnt = 0; s_stall_per = 0; s_win_hit = 0; s_pwm_sub = 0;
    s_blank_t = blank * 20;
    s_pwm_on = (uint8_t)(g_cfg.motor_pwm * 2);
    s_tdiv = 0; s_tdiv_n = (g_cfg.motor_pwm >= 60) ? 1 : (g_cfg.motor_pwm >= 30) ? 2 : 4;   /* progi w %, nie w tickach */
    if (st == ST_UNJAM) { s_pwm_on = PWM_PERIOD; s_tdiv_n = 1; }   /* 100 %: bez przerwy PWM nie ma próbkowania krańca */
    s_dir_open = (st == ST_OPEN || st == ST_CAL_OPEN || st == ST_CAL_OPEN2 || st == ST_HOME);
    s_acc8 = 0; s_open_q8 = 256;
    if (st == ST_OPEN && g_cfg.valve_open_ms && g_cfg.valve_max_ms) {
        uint32_t q = ((uint32_t)g_cfg.valve_max_ms << 8) / g_cfg.valve_open_ms;
        s_open_q8 = (q < 128) ? 128 : (q > 1024) ? 1024 : (uint16_t)q;   /* ×0,5..×4: poza = błędny pomiar */
    }
    s_state = st; motor_en(1);
    s_moving = 1;
}
/* następna faza kalibracji / bazowanie po pauzie z hamowaniem (motor_service, ST_BRAKE) */
static void brake_then(mstate_t st){ enter_brake(); s_brake_ms = PHASE_PAUSE_MS; s_next = st; }

/* cel w jednostkach czasu z % i AKTUALNEGO skoku — przeliczany też po kalibracji: cel ze starego
 * (dłuższego) skoku był > valve_max_ms -> jazda w kraniec, stall, znowu jazda (drgania po kalibracji) */
static void target_update(void)
{
    uint8_t pct = s_target_pct;
    s_target_ms = (uint16_t)(((uint32_t)pct * g_cfg.valve_max_ms) / 100u);
    /* 100 % = stop po pozycji, 2 % przed krańcem otwarcia (bez pchania w kraniec — przy celu 100 %
     * głowica jeździła w tę i z powrotem, przy 99 % nie; HW 2026-11-29). 0 % dalej do krańca = szczelność. */
    if (pct == 100) s_target_ms -= g_cfg.valve_max_ms / 50u;
}

void motor_set_percent(uint8_t pct)
{
    if (pct > 100) pct = 100;
    s_target_pct = pct;
    target_update();
}

/* kalibracja: jak stock do pełnego OTWARCIA (kraniec/stall), potem do pełnego ZAMKNIĘCIA — czas
 * = skok zaworu (valve_max_ms); faza 3: znów do OTWARCIA — czas = valve_open_ms (chowanie szybsze).
 * Kończy otwarty (pozycja max), dalej jazda do celu. */
volatile uint8_t g_cal_src, g_cal_cnt;
void motor_calibrate(uint8_t src)
{
    autotune_preempt(src);                  /* inna kalibracja w trakcie autodoboru: przywróć ustawienia */
    g_cal_src = src; g_cal_cnt++; diag_cal(src); s_retry = 0; s_fault = MF_OK;
    /* ręczna (Ad, HA, reset, pierwszy start) bez sprawdzania — głowica na innym zaworze musi dać się skalibrować */
    s_cal_strict = (src != CAL_SRC_MENU_AD && src != CAL_SRC_DP && src != CAL_SRC_RESET && src != CAL_SRC_BOOT);
    s_ref_max = (g_cfg.valve_max_ms >= MIN_STROKE_MS && g_cfg.valve_max_ms <= 60000u) ? g_cfg.valve_max_ms : 0;
    s_rep.open1 = s_rep.close = s_rep.open2 = 0;
    s_rep.speed = g_cfg.motor_pwm; s_rep.sens = g_cfg.stall_debounce; s_rep.periods = g_cfg.stall_periods;
    battery_track_start();                  /* minimum napięcia pod obciążeniem przez całą kalibrację */
    start_move(ST_CAL_OPEN);
    s_rep.tdiv = s_tdiv_n;                  /* czasy faz w jednostkach s_tdiv_n ms (stała w kalibracji) */
}

/* koniec kalibracji (OK lub błąd): raport do EEPROM i do HA */
static void cal_end(motor_fault_t f)
{
    s_fault = f;
    enter_brake();
    if (f != MF_OK) s_state = ST_ERR;
    else { s_pp_recal = 0; s_false_run = 0; s_false_cnt = 0; }   /* udana: licznik od nowa — widać, czy nowe ustawienia pomogły */
    s_rep.min_mv = battery_track_stop();
    s_rep.fault = (uint8_t)f;
    diag_cal_report_save(&s_rep);
    s_rep_cnt++;
    uart_request_cal(1);                    /* z powtórkami po 30 s / 120 s — wynik ginął w module (test7) */
}
const cal_report_t *motor_cal_report(void){ return &s_rep; }
void motor_cal_report_load(void){ diag_cal_report_load(&s_rep); }
uint8_t motor_cal_done_cnt(void){ return s_rep_cnt; }
uint8_t motor_false_end_cnt(void){ return s_false_cnt; }

/* kalibracja odroczona: suwak w HA przy przeciąganiu wysyła kilka prędkości pod rząd (20 -> 70 -> 60);
 * każda zmiana przesuwa start o CAL_DEFER_MS, kalibruje dopiero ostatnia wartość */
#define CAL_DEFER_MS 5000u
static uint8_t  s_cal_req = 0;
static uint32_t s_cal_at;
void motor_calibrate_later(uint8_t src){ s_cal_req = src; s_cal_at = g_ms + CAL_DEFER_MS; }

/* odklinowanie: przerywa autodobór i odroczoną kalibrację, kasuje błąd (E1/E3), skok w EEPROM bez zmian */
void motor_unjam(void)
{
    autotune_preempt(CAL_SRC_UNJAM);
    s_cal_req = 0; s_retry = 0;
    motor_clear_fault();
    start_move(ST_UNJAM);
}

/* auto-start po resecie — bez ingerencji użytkownika (naprawia bolączkę stocku).
 * Mamy kalibrację w EEPROM -> szybki homing do OTWARCIA (= pozycja max): trzpień schowany do montażu,
 * mniejsze obciążenie niż przy zamykaniu (sprężyna zaworu), awaria = kaloryfer otwarty.
 * Brak kalibracji (pierwszy start) -> pełna auto-kalibracja skoku. */
void motor_autostart(void)
{
    if (g_cfg.valve_max_ms >= 1000 && g_cfg.valve_max_ms <= 60000 && g_cfg.valve_open_ms)
        start_move(ST_HOME);
    else motor_calibrate(CAL_SRC_BOOT);
}

uint8_t motor_get_percent(void)
{
    uint16_t d;
    if (!g_cfg.valve_max_ms) return 0;
    d = (s_pos_ms > s_target_ms) ? s_pos_ms - s_target_ms : s_target_ms - s_pos_ms;
    if (s_state == ST_IDLE && d <= 50) return s_target_pct;   /* stoi u celu: raportuj cel (100 %, nie 98 %) */
    /* w kalibracji pozycja liczona do starego skoku może go przekroczyć (raporty co 3 s pokazały 166 %) */
    if (s_pos_ms >= g_cfg.valve_max_ms) return 100;
    /* zaokrąglenie, nie obcięcie: po zamykaniu pozycja stoi tuż pod celem i obcięcie dawało cel−1 % (84 -> 83) */
    return (uint8_t)(((uint32_t)s_pos_ms * 100u + g_cfg.valve_max_ms / 2u) / g_cfg.valve_max_ms);
}
uint8_t motor_cal_phase(void){ return s_state==ST_CAL_OPEN ? 1 : s_state==ST_CAL_CLOSE ? 2 : s_state==ST_CAL_OPEN2 ? 3 : s_state==ST_HOME ? 4 : s_state==ST_UNJAM ? 5 : 0; }
uint8_t motor_is_busy(void){ return (s_state!=ST_IDLE && s_state!=ST_ERR); }
motor_fault_t motor_get_fault(void){ return s_fault; }
void motor_clear_fault(void){ s_fault = MF_OK; if (s_state==ST_ERR) s_state=ST_IDLE; }

/* limit czasu fazy ruchu: znany skok + 2 s marginesu (chroni silnik przed długim
   napieraniem, gdyby detekcja stall zawiodła); fazy kalibracji: zawsze CAL_TIMEOUT_MS */
static uint16_t move_timeout_ms(void)
{
    if (g_cfg.valve_max_ms >= MIN_STROKE_MS && g_cfg.valve_max_ms <= 50000)   /* ≤50 s: wynik mieści się w uint16 */
        return (uint16_t)(g_cfg.valve_max_ms + g_cfg.valve_max_ms / 4 + 2000);   /* +25% na słabszą baterię */
    return CAL_TIMEOUT_MS;
}

/* kraniec w normalnej pracy. Daleko (>25 % skoku) od krańca, do którego jedzie = fałszywy: pozycja
 * i tak się synchronizuje (pojedynczy wybacza), ale seria PINGPONG_RUN = ping-pong 0↔100 % co ~5 s
 * (Ł2 podłogówka, Wiatrołap 12.2026) -> jedna rekalibracja, a gdy wraca przed udaną kalibracją: E3 */
static void end_stop(uint8_t open)
{
    uint16_t q = g_cfg.valve_max_ms / 4;
    uint8_t fake = open ? (s_pos_ms < g_cfg.valve_max_ms - q) : (s_pos_ms > q);
    s_pos_ms = open ? g_cfg.valve_max_ms : 0;
    s_retry = 0;
    if (!fake) { s_false_run = 0; enter_brake(); return; }
    if (s_false_cnt < 255) s_false_cnt++;
    uart_request_cal(0);
    if (++s_false_run < PINGPONG_RUN) { enter_brake(); return; }
    s_false_run = 0;
    if (!s_pp_recal) { s_pp_recal = 1; motor_calibrate(CAL_SRC_PINGPONG); return; }
    s_fault = MF_PINGPONG; enter_brake(); s_state = ST_ERR;
}

/* ---- nadzór z pętli głównej ---- */
void motor_service(void)
{
    uint8_t stalled = (s_stall_cnt == 0xFF);

    if (s_cal_req && (int32_t)(g_ms - s_cal_at) >= 0) { uint8_t src = s_cal_req; s_cal_req = 0; motor_calibrate(src); return; }

    switch (s_state) {
    case ST_BRAKE:
        if (s_brake_ms) break;
        if (s_next != ST_IDLE) { mstate_t n = s_next; start_move(n); break; }
        bridge_coast(); motor_en(0); s_state = ST_IDLE;
        break;
    case ST_ERR:         /* po błędzie: hamowanie 30 ms, potem spoczynek (nie trzymaj mostka) */
        if (s_brake_ms == 0) { bridge_coast(); motor_en(0); }
        break;

    case ST_CAL_OPEN:    /* faza 1: do oporu = pełne otwarcie (pozycja nieistotna) */
        if (stalled) { s_rep.open1 = s_run_ms; s_pos_ms = CAL_POS_REF; brake_then(ST_CAL_CLOSE); }
        else if (s_run_ms > CAL_TIMEOUT_MS) cal_end(MF_NO_MOVE);
        break;
    case ST_CAL_CLOSE:   /* faza 2: do oporu = pełne zamknięcie; czas jazdy = skok (sanity-check) */
        if (stalled) {
            uint16_t stroke = (uint16_t)(CAL_POS_REF - s_pos_ms);
            s_pos_ms = 0;                              /* zamknięty = pozycja referencyjna 0 */
            s_rep.close = stroke;                      /* też krótki (fałszywy kraniec) — do diagnostyki */
            /* automatyczna: < połowy poprzedniego skoku = fałszywy kraniec w połowie drogi (Ł2 podłogówka:
             * 2 / 10,5 / 11 s przy realnych ~20 s, przyjmowane jako OK -> zła pozycja). Próg 50 % zostawia
             * zapas na zmianę skali jednostek z prędkością (tdiv) */
            if (s_cal_strict && s_ref_max && stroke < s_ref_max / 2) { cal_end(MF_STALL_UNEXPECTED); break; }
            if (stroke >= MIN_STROKE_MS) {             /* realny skok -> faza 3: czas otwarcia */
                g_cfg.valve_max_ms = stroke;
                brake_then(ST_CAL_OPEN2);
            } else cal_end(MF_STALL_UNEXPECTED);       /* stall za wcześnie = fałszywy (opór/osad) */
        } else if (s_run_ms > CAL_TIMEOUT_MS) cal_end(MF_NO_MOVE);
        break;
    case ST_CAL_OPEN2:   /* faza 3: z zamknięcia do oporu = pełne otwarcie; czas jazdy = valve_open_ms */
        if (stalled) {
            s_rep.open2 = s_run_ms;
            if (s_run_ms >= MIN_STROKE_MS) {
                g_cfg.valve_open_ms = s_run_ms;
                s_pos_ms = g_cfg.valve_max_ms;
                cfg_save();
                target_update();                       /* nowy skok -> przelicz cel */
                cal_end(MF_OK);
            } else cal_end(MF_STALL_UNEXPECTED);
        } else if (s_run_ms > CAL_TIMEOUT_MS) cal_end(MF_NO_MOVE);
        break;
    case ST_UNJAM:       /* stały czas pełną mocą, potem pauza i bazowanie do otwarcia */
        if (s_run_ms >= UNJAM_MS) brake_then(ST_HOME);
        break;
    case ST_HOME:        /* dojazd do otwarcia -> pozycja referencyjna max */
        if (stalled) { s_pos_ms = g_cfg.valve_max_ms; enter_brake(); }
        else if (s_run_ms > move_timeout_ms()) { s_fault = MF_NO_MOVE; enter_brake(); s_state = ST_ERR; }
        break;

    /* Jak OFW (be89/bf09): kraniec przy otwieraniu = pozycja max, przy zamykaniu = 0 — synchronizacja,
     * nie błąd. Chowanie jest szybsze od wysuwania (skok mierzony przy wysuwaniu), więc kraniec otwarcia
     * przychodzi „przed czasem” — dawniej retry -> E1 po BOOST (HW 2026-11-29).
     * Cel 0% / 100% = jazda do krańca (szczelne zamknięcie, resynchronizacja przy każdym pełnym ruchu). */
    case ST_OPEN:
        if (stalled) end_stop(1);
        else if (s_pos_ms >= s_target_ms && s_target_ms < g_cfg.valve_max_ms) { s_retry = 0; s_false_run = 0; enter_brake(); }
        else if (s_run_ms > move_timeout_ms()) { s_pos_ms = s_target_ms; enter_brake(); }   /* bez krańca: przyjmij cel */
        break;
    case ST_CLOSE:
        if (stalled) end_stop(0);
        else if (s_pos_ms <= s_target_ms && s_target_ms) { s_retry = 0; s_false_run = 0; enter_brake(); }
        else if (s_run_ms > move_timeout_ms()) { s_pos_ms = s_target_ms; enter_brake(); }
        break;

    case ST_IDLE:
        if (!g_cfg.valve_max_ms) break;          /* brak kalibracji = pozycja nieznana: stój */
        if (s_target_ms > s_pos_ms + 50) start_move(ST_OPEN);
        else if (s_target_ms + 50 < s_pos_ms) start_move(ST_CLOSE);
        break;
    default: break;
    }
}
