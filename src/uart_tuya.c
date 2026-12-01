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
#include "uart_tuya.h"

#define RXBUF 48

static volatile uint8_t rxb[RXBUF];
static volatile uint8_t rxh=0, rxt=0;        /* pierścień */
static uint8_t frame[RXBUF];
static uint8_t flen=0;
static uint8_t report_req=0;
static uint8_t settings_req=1;               /* ustawienia po starcie */
static volatile uint16_t s_rx_t=0;           /* g_ms ostatniego bajtu RX (czuwanie po ramce) */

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
static uint8_t s_txb[DP_CHUNK + 8];
static uint8_t s_txn;
static void dp_flush(uint8_t cmd){ if (s_txn) { send_own(cmd, s_txb, s_txn); s_txn = 0; } }
static void dp_add(uint8_t cmd, uint8_t dpid, uint8_t type, uint32_t val, uint8_t vlen)
{
    if (s_txn + 4 + vlen > DP_CHUNK) dp_flush(cmd);
    s_txn += put_dp_val(s_txb + s_txn, dpid, type, val, vlen);
}

static void report_all(void)
{
    uint8_t c = s_report_cmd;
    s_report_cmd = CMD_DP_REPORT;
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
      dp_add(c, DP_CALIBRATE, 0x01, ph >= 1 && ph <= 3, 1); }
    dp_add(c, DP_BATT_MV,    0x02, battery_get_mv(), 4);
    dp_flush(c);
}

/* ustawienia z menu — rzadko (start, zapytanie modułu, zmiana), żeby nie mielić radia */
static void report_settings(void)
{
    const uint8_t c = CMD_DP_REPORT;
    dp_add(c, DP_OFFSET,    0x02, (uint32_t)(int32_t)g_cfg.temp_corr_x10, 4);
    dp_add(c, DP_PBAND,     0x02, g_cfg.pband_x10, 4);
    dp_add(c, DP_WIN_TIME,  0x02, g_cfg.win_min, 4);
    dp_add(c, DP_STALL_SENS,0x02, g_cfg.stall_debounce, 4);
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
    dp_flush(c);
}

void uart_request_report(void){ report_req = 1; }
void uart_request_settings(void){ settings_req = 1; }

/* 1 = UART bezczynny: nic do odebrania/wysłania, nadawanie skończone, 100 ms ciszy na linii */
uint8_t uart_idle(void)
{
    if (rxt != rxh || flen || report_req || settings_req || !(USART_SR & USART_SR_TC)) return 0;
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
            /* ustawienia (poza zakresem = bez zmian; raport zwrotny pokaże stan faktyczny) */
            case DP_OFFSET:    thermostat_set_offset((int16_t)(int32_t)val); set=1; break;
            case DP_PBAND:     thermostat_set_pband((uint8_t)val); set=1; break;
            case DP_STALL_SENS: if (val>=3 && val<=30) g_cfg.stall_debounce=(uint8_t)val; set=1; break;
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
            case DP_FAILSAFE:  if (val>=1 && val<=24) g_cfg.failsafe_h2=(uint8_t)val; set=1; break;
            case DP_SPEED:     if (val>=MOTOR_PWM_MIN && val<=MOTOR_PWM_MAX && !(val%10) && val!=g_cfg.motor_pwm) {
                                   g_cfg.motor_pwm=(uint8_t)val; cfg_save(); motor_calibrate_later(CAL_SRC_SPEED); }
                               set=1; break;
            default: break;
        }
        i += 4+vlen;
    }
    if (set) {
        thermostat_set_target(thermostat_get_target());   /* nowe min/max przytnij nastawę */
        cfg_save(); uart_request_settings();
    }
    s_report_cmd = CMD_DP_RESP;              /* stan po komendzie -> 0x05 (OFW c6ec) */
    uart_request_report();
}

/* product info jak OFW ({"p":"ckud7u2l","v":"2.0.0"}): moduł zgłasza _TZE200_<PID> —
 * własny PID = własny fingerprint w Z2M (produkcyjne głowice: _TZE200_cwnjrr72) */
static const char PRODUCT_JSON[] = "{\"p\":\"trvstm8d\",\"v\":\"2.0.0\"}";

static void dispatch(void)
{
    uint16_t seq = ((uint16_t)frame[3] << 8) | frame[4];
    uint8_t cmd = frame[5];
    uint8_t len = frame[7];                 /* len_lo (len_hi = 0 sprawdzone w parserze) */
    const uint8_t *data = &frame[8];
    thermostat_notify_rx();                 /* ramka z modułu = komunikacja żyje (reset failsafe) */
    switch (cmd) {
        case CMD_PRODUCT:                   /* zwróć JSON product info */
            send_frame(CMD_PRODUCT, seq, (const uint8_t*)PRODUCT_JSON, sizeof(PRODUCT_JSON)-1);
            break;
        case CMD_NET_STATUS:                /* 1 = dołączony (OFW bbe9) */
            if (len >= 1) {
                uint8_t j = (data[0] == 1) ? 1 : 0;
                if (j && !s_net_joined) uart_request_report();
                s_net_joined = j;
            }
            send_frame(CMD_NET_STATUS, seq, 0, 0);
            break;
        case CMD_DP_SET:                    /* ustaw DP (pozycja/target/offset/tryb/...) */
            s_net_joined = 1;
            handle_dp_set(data, len);
            break;
        case CMD_DP_RESP:                   /* moduł potwierdza nasz raport (data[0] = 1) => jest w sieci */
        case CMD_DP_REPORT:
            if (len >= 1 && data[0] == 1) s_net_joined = 1;
            break;
        case CMD_QUERY_STATE:               /* moduł prosi o stan */
            uart_request_report(); uart_request_settings();
            break;
        default: break;                     /* 0x03 (odp. na parowanie), 0x24 czas, inne: milcz */
    }
}

void uart_poll(void)
{
    /* złóż ramkę z pierścienia: 55 AA ver seq(2) cmd len(2) dane suma */
    while (rxt != rxh) {
        uint8_t c = rxb[rxt]; rxt=(uint8_t)(rxt+1); if(rxt>=RXBUF) rxt=0;
        if (flen==0 && c!=0x55) continue;
        if (flen==1 && c!=0xAA) { flen=0; continue; }
        if (flen < sizeof(frame)) frame[flen++]=c;
        if (flen>=8) {
            uint8_t total;
            if (frame[6] || frame[7] > sizeof(frame) - 9) { flen=0; continue; }   /* za długa */
            total = (uint8_t)(9 + frame[7]);      /* nagłówek 8 + dane + suma */
            if (flen >= total) {
                uint8_t sum=0,i;
                for (i=0;i<total-1;i++) sum+=frame[i];
                if (sum==frame[total-1]) dispatch();
                flen=0;
            }
        }
    }
    /* OFW raportuje tylko po „dołączony” (0x02), ale po restarcie samego MCU moduł już w sieci
     * nie powtarza stanu — więc raport zawsze; poza siecią moduł go odrzuca */
    if (report_req) { report_req=0; report_all(); }
    else if (settings_req) { settings_req=0; report_settings(); }   /* osobną ramką, po stanie */
}
