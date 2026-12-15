/* uart_tuya.c — Tuya MCU serial, wariant **Zigbee** (9600 8N1): parser RX, dispatch komend/DP, TX.
 * Ramka (RE OFW 2026-11-29, RX e086 / TX bc9f, c95a):
 *   55 AA | 02 | seq(hi,lo) | komenda | len(hi,lo) | dane[] | suma (bajty od 0x55, mod 256)
 * Odpowiedź na ramkę modułu niesie jej seq; ramki z inicjatywy MCU — własny licznik.
 */
#include "stm8l052.h"
#include "config.h"
#include "cfg.h"
#include "motor.h"
#include "ntc.h"
#include "battery.h"
#include "thermostat.h"
#include "power.h"
#include "autotune.h"
#include "ota_xfer.h"
#include "ota_state.h"
#include "uart_tuya.h"

#define RXBUF 80                              /* blok OTA: 9 ramka + 14 nagłówek + OTA_BLOCK 48 */

static volatile uint8_t rxb[RXBUF];
static volatile uint8_t rxh=0, rxt=0;        /* pierścień */
static uint8_t frame[RXBUF];
static uint8_t flen=0;
static uint8_t report_req=0;
static uint8_t settings_req=1;               /* ustawienia po starcie */
static volatile uint16_t s_rx_t=0;           /* g_ms ostatniego bajtu RX (czuwanie po ramce) */
static uint16_t s_rx_bad;                    /* ramki odrzucone: zła suma / za długa / urwana, od startu (DP 50) */
static uint16_t s_rx_junk;                   /* bajty poza ramką (np. zgubione 55 AA), od startu (DP 51) */
static uint16_t s_rx_cmds;                   /* poprawne polecenia DP_SET od modułu, od startu (DP 53) */
#define RX_GAP_MS 50                          /* przerwa w ramce dłuższa niż to = ramka urwana (9600 bd: 1 B ≈ 1 ms) */

/* --- komendy Tuya Zigbee (dispatch OFW bac8, nadawanie c95a) --- */
#define FRAME_VER       0x02
#define CMD_PRODUCT     0x01  /* moduł->MCU: product info; MCU odpowiada JSON */
#define CMD_NET_STATUS  0x02  /* moduł->MCU: stan sieci (1 B: 0 brak, 1 dołączony); MCU: pusta odp. */
#define CMD_NET_CONFIG  0x03  /* MCU->moduł: 1 B 0x01 = wejdź w parowanie (moduł odsyła 0x03) */
#define CMD_DP_SET      0x04  /* moduł->MCU: ustaw DP (bez odpowiedzi, potem raport 0x05) */
#define CMD_DP_RESP     0x05  /* MCU->moduł: raport DP po komendzie 0x04 */
#define CMD_DP_REPORT   0x06  /* MCU->moduł: raport DP z własnej inicjatywy */
#define CMD_QUERY_STATE 0x08  /* moduł->MCU: zapytanie o stan -> raport 0x06 */
#define CMD_TIME        0x24  /* czas — ignorujemy (FW bezczasowy) */

static uint8_t  s_net_joined = 0; /* sieć Zigbee dołączona (z CMD_NET_STATUS) */
static uint16_t s_seq = 0;        /* licznik seq ramek MCU */
static uint8_t  s_report_cmd = CMD_DP_REPORT;

void uart_init(void)
{
    /* jak OFW: USART1 przemapowany na PA2 (TX) / PA3 (RX); domyślne PC3/PC2 kolidują
     * z czujnikiem stall (PC2) i PC3 (stale HIGH w OFW) */
    SYSCFG_RMPCR1 = (uint8_t)((SYSCFG_RMPCR1 & ~0x30) | 0x10);
    P_ODR(GPIOA) |= 0x04; P_DDR(GPIOA) |= 0x04; P_CR1(GPIOA) |= 0x04;   /* PA2 TX: wyjście PP, idle HIGH */
    P_DDR(GPIOA) &= (uint8_t)~0x08; P_CR1(GPIOA) |= 0x08;               /* PA3 RX: wejście z pull-upem */
    USART_BRR2 = UART_BRR2; USART_BRR1 = UART_BRR1;
    USART_CR2 = USART_CR2_TEN | USART_CR2_REN | USART_CR2_RIEN;
}

void uart_rx_isr(void) __interrupt(IRQ_USART1_RX)
{
    uint8_t c = USART_DR;
    uint8_t nh = (uint8_t)(rxh+1); if (nh>=RXBUF) nh=0;
    if (nh != rxt) { rxb[rxh] = c; rxh = nh; }   /* drop przy przepełnieniu */
    s_rx_t = (uint16_t)g_ms;
}

static void tx_byte(uint8_t b){ while(!(USART_SR & USART_SR_TXE)); USART_DR = b; }

static void send_frame(uint8_t cmd, uint16_t seq, const uint8_t *data, uint8_t len)
{
    uint8_t sum, i;
    uint8_t hdr[8];
    hdr[0]=0x55; hdr[1]=0xAA; hdr[2]=FRAME_VER; hdr[3]=(uint8_t)(seq>>8); hdr[4]=(uint8_t)seq;
    hdr[5]=cmd; hdr[6]=0; hdr[7]=len;
    power_wake_module();                     /* obudź moduł Zigbee przed transmisją */
    sum=0;
    for (i=0;i<8;i++){ tx_byte(hdr[i]); sum+=hdr[i]; }
    for (i=0;i<len;i++){ tx_byte(data[i]); sum+=data[i]; }
    tx_byte(sum);
}
static void send_own(uint8_t cmd, const uint8_t *data, uint8_t len){ send_frame(cmd, ++s_seq, data, len); }

/* zbuduj DP (bool/value) do bufora: dpid, typ, len(hi,lo), wartość big-endian */
static uint8_t put_dp_val(uint8_t *b, uint8_t dpid, uint8_t type, uint32_t val, uint8_t vlen)
{
    uint8_t i;
    b[0]=dpid; b[1]=type; b[2]=0; b[3]=vlen;
    for (i=0;i<vlen;i++) b[4+i] = (uint8_t)(val >> (8*(vlen-1-i)));
    return 4+vlen;
}

/* Raport DP w kawałkach: moduł nie potwierdzał ramek z 65 B / 87 B danych (HW 2026-11-29),
 * 62 B przechodziło — więc ramka najwyżej DP_CHUNK B danych, reszta w kolejnej */
#define DP_CHUNK 48

/* Kolejka nadawania z potwierdzeniem (test7): moduł przepuszcza ~1 wiadomość / 5 s, a seria ramek
 * wysłana na ślepo gubiła koniec — wynik kalibracji docierał po 24 min albo wcale (Wiatrołap,
 * Ł2 podłogówka 12.2026). Jedna ramka w locie, potwierdzenie 0x05/0x06 z danymi 01 zdejmuje ją,
 * brak w TX_ACK_MS -> ponowienie (ten sam seq), po TX_RETRIES porzucona (DP 40); pełna kolejka
 * wyrzuca najstarszą niewysłaną (DP 41).
 * Znacznik = grupa raportu + nr kawałka: nowszy raport tej samej grupy nadpisuje czekający. */
#define TXQ_N      8
/* test9 (1 s × 2): 31 bez ack; test10 (5 s × 1): 10 bez ack + 12 przepełnień, ack najpóźniej 5,9 s = zaraz po
 * ponowieniu; test11 (1,5 s × 4): 3 bez ack, ale 8–12 ack-ów kopii (obcy seq) = zbędne ponowienia ⇒ 3 s */
#define TX_ACK_MS  3000u
#define TX_RETRIES 4
#define TAG_STATE  0x10
#define TAG_SET    0x20
#define TAG_CAL    0x30
#define TAG_DIAG   0x40
typedef struct { uint8_t tag, cmd, len; uint8_t d[DP_CHUNK]; } txf_t;
static txf_t    s_q[TXQ_N];               /* s_q[0] = głowa */
static uint8_t  s_qn;                     /* ramek w kolejce */
static uint8_t  s_wait;                   /* 1 = głowa wysłana, czeka na potwierdzenie */
static uint8_t  s_tries;
static uint16_t s_wseq;                   /* seq ramki w locie */
static uint16_t s_tx_t;                   /* g_ms wysłania */
static uint16_t s_tx0;                    /* g_ms pierwszego wysłania ramki w locie */
static uint16_t s_lost;                   /* ramki bez potwierdzenia po ponowieniach, od startu (DP 40) */
static uint16_t s_ovf;                    /* ramki wyrzucone z pełnej kolejki, od startu (DP 41) */
static uint16_t s_ack_max;                /* najdłuższe potwierdzenie [ms] (DP 42) */
static uint16_t s_ack_late;               /* potwierdzenia bez ramki w locie (DP 43) */
static uint16_t s_ack_seq;                /* potwierdzenia z innym seq (DP 44) */

static uint8_t s_txb[DP_CHUNK + 8];
static uint8_t s_txn;
static uint8_t s_tag;

static void q_pop(uint8_t i)
{
    for (; i + 1 < s_qn; i++) s_q[i] = s_q[i + 1];
    s_qn--;
}
static void q_push(uint8_t cmd)
{
    uint8_t i, k;
    txf_t *f;
    for (i = s_wait; i < s_qn; i++) if (s_q[i].tag == s_tag) break;   /* ta sama grupa czeka -> nadpisz */
    if (i == s_qn) {
        if (s_qn == TXQ_N) { q_pop(s_wait); s_ovf++; i = TXQ_N - 1; }   /* pełna: porzuć najstarszą nie w locie */
        s_qn++;
    }
    f = &s_q[i];
    f->tag = s_tag; f->cmd = cmd; f->len = s_txn;
    for (k = 0; k < s_txn; k++) f->d[k] = s_txb[k];
}
static void dp_flush(uint8_t cmd)
{
    if (!s_txn) return;
    q_push(cmd);
    s_tag++;
    s_txn = 0;
}
static void dp_add(uint8_t cmd, uint8_t dpid, uint8_t type, uint32_t val, uint8_t vlen)
{
    if (s_txn + 4 + vlen > DP_CHUNK) dp_flush(cmd);
    s_txn += put_dp_val(s_txb + s_txn, dpid, type, val, vlen);
}

static void tx_service(void)
{
    if (s_wait) {
        if ((uint16_t)((uint16_t)g_ms - s_tx_t) < TX_ACK_MS) return;
        if (s_tries >= TX_RETRIES) { s_wait = 0; q_pop(0); s_lost++; }
        else {
            s_tries++;
            send_frame(s_q[0].cmd, s_wseq, s_q[0].d, s_q[0].len);
            s_tx_t = (uint16_t)g_ms;
            return;
        }
    }
    if (!s_qn) return;
    s_wseq = ++s_seq;
    send_frame(s_q[0].cmd, s_wseq, s_q[0].d, s_q[0].len);
    s_wait = 1; s_tries = 0; s_tx_t = (uint16_t)g_ms; s_tx0 = s_tx_t;
}

/* potwierdzenie modułu (ok = dane 01); inne niż 01 -> ponowienie od razu; obcy seq -> ignoruj (DP 44) */
static void tx_ack(uint8_t ok, uint16_t seq)
{
    uint16_t dt;
    if (!s_wait) { s_ack_late++; return; }
    if (seq != s_wseq) { s_ack_seq++; return; }   /* test10: moduł odsyła nasz seq (0 niezgodnych) */
    if (ok) {
        dt = (uint16_t)g_ms - s_tx0;
        if (dt > s_ack_max) s_ack_max = dt;
        s_wait = 0; q_pop(0);
    }
    else s_tx_t = (uint16_t)((uint16_t)g_ms - TX_ACK_MS);
}

static void report_all(void)
{
    uint8_t c = s_report_cmd;
    s_report_cmd = CMD_DP_REPORT;
    s_tag = TAG_STATE;
    dp_add(c, DP_LOCAL_TEMP, 0x02, (uint32_t)(uint16_t)thermostat_get_temp(), 4);
    dp_add(c, DP_TARGET,     0x02, (uint32_t)(uint16_t)thermostat_get_report_target(), 4);
    dp_add(c, DP_POSITION,   0x02, motor_get_percent(), 4);
    dp_add(c, DP_BATTERY,    0x02, battery_get_pct(), 4);
    dp_add(c, DP_MODE,       0x04, (uint8_t)thermostat_get_mode(), 1);
    dp_add(c, DP_WINDOW,     0x01, thermostat_window_open(), 1);
    dp_add(c, DP_FAULT,      0x04, ntc_fault() ? 3 : (uint8_t)motor_get_fault(), 1);
    dp_add(c, DP_CHILD_LOCK, 0x01, g_cfg.key_lock, 1);
    dp_add(c, DP_BOOST,      0x01, thermostat_boost_active(), 1);
    { uint8_t ph = motor_cal_phase();      /* kalibracja w toku (fazy 1–3; 4 = bazowanie) — przełącznik w HA wraca na OFF */
      dp_add(c, DP_CALIBRATE, 0x01, ph >= 1 && ph <= 3, 1);
      dp_add(c, DP_UNJAM,     0x01, ph == 5, 1); }       /* odklinowanie w toku — przełącznik w HA wraca na OFF */
    dp_add(c, DP_BATT_MV,    0x02, battery_get_mv(), 4);
    dp_flush(c);
}

/* ustawienia z menu — rzadko (start, zapytanie modułu, zmiana), żeby nie mielić radia */
static void report_settings(void)
{
    const uint8_t c = CMD_DP_REPORT;
    s_tag = TAG_SET;
    dp_add(c, DP_OFFSET,    0x02, (uint32_t)(int32_t)g_cfg.temp_corr_x10, 4);
    dp_add(c, DP_PBAND,     0x02, g_cfg.pband_x10, 4);
    dp_add(c, DP_WIN_TIME,  0x02, g_cfg.win_min, 4);
    dp_add(c, DP_STALL_SENS2,0x02, g_cfg.stall_debounce, 4);
    dp_add(c, DP_STALL_PER, 0x02, g_cfg.stall_periods, 4);
    dp_add(c, DP_SP_MIN,    0x02, g_cfg.sp_min, 4);
    dp_add(c, DP_SP_MAX,    0x02, g_cfg.sp_max, 4);
    dp_add(c, DP_BOOST_T,   0x02, (uint16_t)g_cfg.boost_10s * 10, 4);
    dp_add(c, DP_DESCALE,   0x02, g_cfg.descale_d, 4);
    dp_add(c, DP_SPEED,     0x02, g_cfg.motor_pwm, 4);
    dp_add(c, DP_BRIGHT,    0x02, g_cfg.lcd_bright, 4);
    dp_add(c, DP_BAT_TYPE,  0x04, g_cfg.bat_type, 1);
    dp_add(c, DP_FAILSAFE,  0x02, g_cfg.failsafe_h2, 4);
    dp_add(c, DP_AUTOLOCK,  0x01, g_cfg.autolock, 1);
    dp_add(c, DP_FLIP,      0x01, g_cfg.flip, 1);
    dp_add(c, DP_LCD_ON,    0x01, g_cfg.lcd_always, 1);
    dp_add(c, DP_AT_MIN_SPEED, 0x02, g_cfg.at_min_pwm, 4);
    dp_flush(c);
}

/* wynik kalibracji / autodoboru — osobno (2 ramki), żeby nie czekał za ustawieniami */
static void report_cal(void)
{
    const uint8_t c = CMD_DP_REPORT;
    s_tag = TAG_CAL;
    {   const cal_report_t *r = motor_cal_report();
        dp_add(c, DP_CAL_OPEN1, 0x02, (uint32_t)r->open1 * r->tdiv, 4);
        dp_add(c, DP_CAL_CLOSE, 0x02, (uint32_t)r->close * r->tdiv, 4);
        dp_add(c, DP_CAL_OPEN2, 0x02, (uint32_t)r->open2 * r->tdiv, 4);
        dp_add(c, DP_CAL_SPEED, 0x02, r->speed, 4);
        dp_add(c, DP_CAL_SENS2, 0x02, r->sens, 4);
        dp_add(c, DP_CAL_PER,   0x02, r->periods, 4);
        dp_add(c, DP_CAL_MINMV, 0x02, r->min_mv, 4);
        dp_add(c, DP_CAL_RESULT,0x04, r->fault, 1);
    }
    dp_add(c, DP_AUTOTUNE,  0x04, autotune_state(), 1);
    dp_add(c, DP_FALSE_ENDS, 0x02, motor_false_end_cnt(), 4);
    dp_add(c, DP_AT_TRACE,   0x02, autotune_trace(), 4);
    dp_flush(c);
}

/* liczniki kanału do modułu — osobno i rzadko (ostatnia powtórka wyniku, zapytanie modułu):
 * w raporcie wyniku dokładały trzecią ramkę do paczki, która i tak nie mieściła się w kolejce */
static void report_diag(void)
{
    const uint8_t c = CMD_DP_REPORT;
    s_tag = TAG_DIAG;
    dp_add(c, DP_TX_LOST,    0x02, s_lost, 4);
    dp_add(c, DP_TX_OVF,     0x02, s_ovf, 4);
    dp_add(c, DP_ACK_MAX,    0x02, s_ack_max, 4);
    dp_add(c, DP_ACK_LATE,   0x02, s_ack_late, 4);
    dp_add(c, DP_ACK_SEQ,    0x02, s_ack_seq, 4);
    dp_add(c, DP_RX_BAD,     0x02, s_rx_bad, 4);
    dp_add(c, DP_RX_JUNK,    0x02, s_rx_junk, 4);
    dp_add(c, DP_MOD_WAKES,  0x02, g_mod_wakes, 4);
    dp_add(c, DP_RX_CMDS,    0x02, s_rx_cmds, 4);
#ifdef OTA_DRY_RUN
    dp_add(c, DP_OTA_RESULT, 0x02, g_ota_last, 4);
    dp_add(c, DP_OTA_SECS,   0x02, g_ota_secs, 4);
    dp_add(c, DP_OTA_RETRY,  0x02, g_ota_retries, 4);
#endif
    dp_flush(c);
}

/* powtórki wyniku: po CAL_REP1_MS i CAL_REP2_MS od zgłoszenia (g_ms nadrabiany w active-halt,
 * uart_poll() chodzi po każdym tiku RTC 0,5 s — powtórki nie trzymają MCU w czuwaniu) */
#define CAL_REP1_MS 30000u
#define CAL_REP2_MS 120000u
static uint8_t  cal_req = 1;                 /* wynik po starcie */
static uint8_t  diag_req;
static uint8_t  s_cal_rep;                   /* zostało powtórek (2, 1, 0) */
static uint32_t s_cal_t;

void uart_request_report(void){ report_req = 1; }
void uart_request_settings(void){ settings_req = 1; }
void uart_request_cal(uint8_t repeat)
{
    cal_req = 1;
    if (repeat) { s_cal_rep = 2; s_cal_t = g_ms; }
}

/* 1 = UART bezczynny: nic do odebrania/wysłania, nadawanie skończone, 100 ms ciszy na linii */
uint8_t uart_idle(void)
{
    if (rxt != rxh || flen || uart_ota_busy() || report_req || settings_req || cal_req || diag_req || s_qn || !(USART_SR & USART_SR_TC)) return 0;
    return (uint16_t)((uint16_t)g_ms - s_rx_t) >= 100;
}
void uart_request_pairing(void){ static const uint8_t b = 0x01; s_net_joined = 0; send_own(CMD_NET_CONFIG, &b, 1); }   /* jak OFW c9be */
uint8_t uart_net_joined(void){ return s_net_joined; }

/* obsługa pojedynczego DP przychodzącego (set) */
static void handle_dp_set(const uint8_t *p, uint8_t len)
{
    uint8_t i=0, set=0;                     /* set = zmieniono ustawienie z menu -> raport ustawień */
    while (i+4 <= len) {
        uint8_t dpid=p[i], vlen=p[i+3];
        const uint8_t *v=&p[i+4];
        uint32_t val=0; uint8_t k;
        for (k=0;k<vlen && k<4;k++) val=(val<<8)|v[k];
        switch (dpid) {
            case DP_POSITION:  thermostat_set_manual_pos((uint8_t)val); break; /* -> MANUAL */
            case DP_TARGET:    /* w MANUAL zaworem steruje BT, a jego nastawa jest „robocza” (7,5…12 °C).
                                * BT 2.0.0 rozpoznaje echo własnego zapisu i bez niego zgłasza
                                * „setpoint_not_applied” -> tylko odeślij; nastawa użytkownika (failsafe AUTO,
                                * EEPROM) bez zmian (2026-12-01; wcześniej ignorowana, 2026-11-29/30). */
                               if (thermostat_get_mode() == MODE_MANUAL_POS) thermostat_set_ha_setpoint((int16_t)val);
                               else {
                                   thermostat_set_target((int16_t)val);
                                   cfg_save();               /* nastawa z HA przetrwa reset (zapis tylko zmienionych bajtów) */
                               }
                               break;                                                /* ×10 °C */
            case DP_MODE:      if (val <= MODE_OFF) thermostat_set_mode((tmode_t)val);       /* 0 auto, 1 manual, 2 off */
                               else if (val == 3 && thermostat_get_mode() == MODE_OFF)      /* 3 = „heat” z HA/BT: */
                                   thermostat_set_mode(MODE_AUTO);                           /* tylko wyjście z OFF */
                               break;
            case DP_CHILD_LOCK: g_cfg.key_lock = val ? 1 : 0; cfg_save(); break;
            case DP_BOOST:     thermostat_boost(val ? 1 : 0); break;
            case DP_CALIBRATE: if (val) motor_calibrate(CAL_SRC_DP); break;   /* tylko „ON” (0 = nic) */
            case DP_UNJAM:     if (val) motor_unjam(); break;
            case DP_AUTOTUNE:  if (val == 1) autotune_start(); set=1; break;     /* tylko na wyraźne polecenie */
            /* ustawienia (poza zakresem = bez zmian; raport zwrotny pokaże stan faktyczny) */
            case DP_OFFSET:    thermostat_set_offset((int16_t)(int32_t)val); set=1; break;
            case DP_PBAND:     thermostat_set_pband((uint8_t)val); set=1; break;
            case DP_STALL_SENS: if (val>=3 && val<=10) { autotune_abort(); g_cfg.stall_debounce=(uint8_t)(val*2); } set=1; break;   /* stare jednostki */
            case DP_STALL_SENS2: if (val>=STALL_DEBOUNCE_MIN && val<=STALL_DEBOUNCE_MAX) { autotune_abort(); g_cfg.stall_debounce=(uint8_t)val; } set=1; break;
            case DP_STALL_PER:  if (val>=1 && val<=STALL_PERIODS_MAX) { autotune_abort(); g_cfg.stall_periods=(uint8_t)val; } set=1; break;
            case DP_WIN_TIME:  if (val==0 || (val>=5 && val<=60)) { g_cfg.win_min=(uint8_t)val;
                                   if (!val) thermostat_set_window_enable(0); } set=1; break;
            case DP_AUTOLOCK:  g_cfg.autolock = val ? 1 : 0; set=1; break;
            case DP_SP_MIN:    if (val>=5 && val<=15) g_cfg.sp_min=(uint8_t)val; set=1; break;
            case DP_SP_MAX:    if (val>=16 && val<=35) g_cfg.sp_max=(uint8_t)val; set=1; break;
            case DP_BOOST_T:   if (val>=100 && val<=900) g_cfg.boost_10s=(uint8_t)(val/100*10); set=1; break;
            case DP_DESCALE:   if (val<=14) g_cfg.descale_d=(uint8_t)val; set=1; break;
            case DP_FLIP:      g_cfg.flip = val ? 1 : 0; set=1; break;
            case DP_LCD_ON:    g_cfg.lcd_always = val ? 1 : 0; set=1; break;
            case DP_BRIGHT:    if (val>=1 && val<=8) g_cfg.lcd_bright=(uint8_t)val; set=1; break;
            case DP_BAT_TYPE:  if (val<=BAT_LIFEPO4) g_cfg.bat_type=(uint8_t)val; set=1; break;
            case DP_AT_MIN_SPEED: if (val>=40 && val<=MOTOR_PWM_MAX && !(val%10)) g_cfg.at_min_pwm=(uint8_t)val; set=1; break;
            case DP_FAILSAFE:  if (val>=1 && val<=24) g_cfg.failsafe_h2=(uint8_t)val; set=1; break;
            case DP_SPEED:     if (val>=MOTOR_PWM_MIN && val<=MOTOR_PWM_MAX && !(val%10)) autotune_abort();   /* ręczna zmiana wygrywa */
                               if (val>=MOTOR_PWM_MIN && val<=MOTOR_PWM_MAX && !(val%10) && val!=g_cfg.motor_pwm) {
                                   g_cfg.motor_pwm=(uint8_t)val; cfg_save(); motor_calibrate_later(CAL_SRC_SPEED); }
                               set=1; break;
            default: break;
        }
        i += 4+vlen;
    }
    if (set) {
        thermostat_set_target(thermostat_get_target());   /* nowe min/max przytnij nastawę */
        cfg_save(); uart_request_settings();
        uart_request_cal(0);                  /* zapis ustawienia wymusza też wynik (zapis lcd_brightness = podgląd) */
        diag_req = 1;                         /* … i liczniki kanału (podgląd bez kalibracji) */
    }
    s_report_cmd = CMD_DP_RESP;              /* stan po komendzie -> 0x05 (OFW c6ec) */
    uart_request_report();
}

/* product info jak OFW ({"p":"ckud7u2l","v":"2.0.0"}): moduł zgłasza _TZE200_<PID> —
 * własny PID = własny fingerprint w Z2M (produkcyjne głowice: _TZE200_cwnjrr72) */
static const char PRODUCT_JSON[] = PRODUCT_JSON_STR;

#ifndef OTA_DRY_RUN
/* notify OTA: zapisz go dla bootloadera, zatrzymaj silnik i daj się zresetować watchdogowi (~1,7 s) —
 * obraz pobiera bootloader; potwierdzenie 0x0C już wysłane */
static void ota_reboot_to_boot(const uint8_t *d, uint8_t len)
{
    uint8_t i;
    if (len < OTA_NOTIFY_LEN) return;
    for (i = 0; i < OTA_NOTIFY_LEN; i++) ee_write(OTA_EE_BASE + OTA_EE_NOTIFY + i, d[i]);
    ee_write(OTA_EE_BASE + OTA_EE_STATE, OTA_ST_PENDING);
    ee_write(OTA_EE_BASE + OTA_EE_MAGIC, OTA_MAGIC);
    disable_irq();
    P_ODR(MOT_PORT) &= (uint8_t)~(MOT_INMASK | MOT_EN);
    while (!(USART_SR & USART_SR_TC)) ;
    for (;;) ;
}
#endif

static void dispatch(void)
{
    uint16_t seq = ((uint16_t)frame[3] << 8) | frame[4];
    uint8_t cmd = frame[5];
    uint8_t len = frame[7];                 /* len_lo (len_hi = 0 sprawdzone w parserze) */
    const uint8_t *data = &frame[8];
    switch (cmd) {
        case CMD_PRODUCT:                   /* zwróć JSON product info */
            send_frame(CMD_PRODUCT, seq, (const uint8_t*)PRODUCT_JSON, sizeof(PRODUCT_JSON)-1);
            break;
        case CMD_NET_STATUS:                /* 1 = dołączony (OFW bbe9) */
            if (len >= 1) {
                uint8_t j = (data[0] == 1) ? 1 : 0;
                if (j && !s_net_joined) { uart_request_report(); uart_request_settings(); uart_request_cal(0); }   /* po (re)parowaniu też ustawienia */
                s_net_joined = j;
            }
            send_frame(CMD_NET_STATUS, seq, 0, 0);
            break;
        case CMD_DP_SET:                    /* ustaw DP (pozycja/target/offset/tryb/...) */
            s_net_joined = 1;
            s_rx_cmds++;
            thermostat_notify_rx();         /* polecenie z HA = reset failsafe; NIE każda ramka modułu —
                                             * status sieci / potwierdzenia raportów przychodzą też bez HA
                                             * i trzymały głowicę w MANUAL bez końca (Ł1 2026-12-14) */
            handle_dp_set(data, len);
            break;
        case CMD_DP_RESP:                   /* moduł potwierdza nasz raport (data[0] = 1) => jest w sieci */
        case CMD_DP_REPORT:
            if (len >= 1 && data[0] == 1) s_net_joined = 1;
            tx_ack(len >= 1 && data[0] == 1, seq);
            break;
        case CMD_QUERY_STATE:               /* moduł prosi o stan */
            uart_request_report(); uart_request_settings(); uart_request_cal(0); diag_req = 1;
            break;
        case CMD_MCU_VER: {                 /* wersja FW (EF00 mcuVersionRequest) */
            static const uint8_t v = FW_VERSION_BYTE;
            send_frame(CMD_MCU_VER, seq, &v, 1);
            break; }
        case CMD_OTA_NOTIFY: {              /* nowy obraz: potwierdź, potem prośby o bloki */
            static const uint8_t ok = 0;
            send_frame(CMD_OTA_NOTIFY, seq, &ok, 1);
#ifdef OTA_DRY_RUN
            ota_xfer_start(data, len, OTA_MAX_SIZE);
#else
            ota_reboot_to_boot(data, len);
#endif
            break; }
#ifdef OTA_DRY_RUN
        case CMD_OTA_BLOCK:
            ota_xfer_block(data, len);
            break;
#endif
        default: break;                     /* 0x03 (odp. na parowanie), 0x0E (ACK wyniku OTA), 0x24 czas, inne: milcz */
    }
}

void uart_poll(void)
{
    /* złóż ramkę z pierścienia: 55 AA ver seq(2) cmd len(2) dane suma */
    if (flen && rxt == rxh) {                  /* urwana: w ramce cisza > RX_GAP_MS (s_rx_t 16-bit z ISR -> odczyt bez przerwań) */
        uint16_t gap;
        disable_irq(); gap = (uint16_t)((uint16_t)g_ms - s_rx_t); enable_irq();
        if (gap >= RX_GAP_MS) { flen=0; s_rx_bad++; }
    }
    while (rxt != rxh) {
        uint8_t c = rxb[rxt]; rxt=(uint8_t)(rxt+1); if(rxt>=RXBUF) rxt=0;
        if (flen==0 && c!=0x55) { s_rx_junk++; continue; }
        if (flen==1 && c!=0xAA) { flen=0; s_rx_junk+=2; continue; }
        if (flen < sizeof(frame)) frame[flen++]=c;
        if (flen>=8) {
            uint8_t total;
            if (frame[6] || frame[7] > sizeof(frame) - 9) { flen=0; s_rx_bad++; continue; }   /* za długa */
            total = (uint8_t)(9 + frame[7]);      /* nagłówek 8 + dane + suma */
            if (flen >= total) {
                uint8_t sum=0,i;
                for (i=0;i<total-1;i++) sum+=frame[i];
                if (sum==frame[total-1]) dispatch(); else s_rx_bad++;
                flen=0;
            }
        }
    }
    /* OFW raportuje tylko po „dołączony” (0x02), ale po restarcie samego MCU moduł już w sieci
     * nie powtarza stanu — więc raport zawsze; poza siecią moduł go odrzuca */
    if (s_cal_rep && (int32_t)(g_ms - s_cal_t) >= (int32_t)(s_cal_rep == 2 ? CAL_REP1_MS : CAL_REP2_MS)) {
        s_cal_rep--;
        cal_req = 1;
        if (!s_cal_rep) diag_req = 1;          /* liczniki z całej kalibracji / autodoboru */
    }
    if (report_req) { report_req=0; report_all(); }
    if (settings_req) { settings_req=0; report_settings(); }   /* osobną ramką, po stanie */
    if (cal_req) { cal_req=0; report_cal(); }
    if (diag_req) { diag_req=0; report_diag(); }
#ifdef OTA_DRY_RUN
    ota_xfer_poll();
#endif
    tx_service();
}

#ifdef OTA_DRY_RUN
/* ---- OTA na sucho (bez bootloadera): pełny transfer z CRC, bez zapisu flash ---- */
void     ota_hw_send(uint8_t cmd, const uint8_t *d, uint8_t len){ send_own(cmd, d, len); }
uint16_t ota_hw_ms(void){ return (uint16_t)g_ms; }
uint8_t  ota_hw_write(uint32_t off, const uint8_t *d, uint8_t len){ (void)off; (void)d; (void)len; return 0; }
uint8_t  ota_hw_finish(uint8_t st, uint32_t size){ (void)size; diag_req = 1; return st; }   /* wynik też w DP 54–56 */
uint8_t  uart_ota_busy(void){ return ota_xfer_busy(); }
#else
uint8_t  uart_ota_busy(void){ return 0; }
#endif
