/* uart_tuya.c — Tuya MCU serial (55 AA, 9600 8N1): parser RX, dispatch komend/DP, TX.
 * Format ramki: 55 AA | wersja | komenda | len(hi,lo) | dane[] | suma.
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
#define TXBUF 72   /* raport_all: 4×(4+4) + 6×(4+1) = 62 B (było 48 = przepełnienie) */

static volatile uint8_t rxb[RXBUF];
static volatile uint8_t rxh=0, rxt=0;        /* pierścień */
static uint8_t frame[RXBUF];
static uint8_t flen=0;
static uint8_t report_req=0;
static volatile uint16_t s_rx_t=0;           /* g_ms ostatniego bajtu RX (czuwanie po ramce) */

/* --- komendy Tuya --- */
#define CMD_HEARTBEAT   0x00  /* moduł->MCU co ~15 s; MCU odpowiada (0x00 po restarcie, potem 0x01) */
#define CMD_PRODUCT     0x01  /* moduł pyta o product info; MCU zwraca JSON */
#define CMD_WORKMODE    0x02  /* moduł pyta o tryb pracy; MCU zwraca puste (moduł sam zarządza siecią) */
#define CMD_NET_STATUS  0x03  /* moduł->MCU: stan sieci Zigbee */
#define CMD_NET_RESET   0x04  /* MCU->moduł: reset sieci / wejdź w parowanie (// ? do weryfikacji na module) */
#define CMD_DP_SET      0x06  /* moduł->MCU: ustaw DP */
#define CMD_DP_REPORT   0x07  /* MCU->moduł: raport DP */
#define CMD_QUERY_STATE 0x08  /* moduł->MCU: podaj wszystkie DP */
#define CMD_TIME        0x1C  /* czas — ignorujemy (FW bezczasowy) */

static uint8_t s_first_hb = 1;   /* pierwszy heartbeat po restarcie */
static uint8_t s_net_joined = 0; /* sieć Zigbee dołączona (z CMD_NET_STATUS) */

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

static void send_frame(uint8_t cmd, const uint8_t *data, uint8_t len)
{
    uint8_t sum, i;
    uint8_t hdr[6] = {0x55,0xAA,0x00,cmd,0x00,len};
    power_wake_module();                     /* obudź moduł Zigbee przed transmisją */
    sum=0;
    for (i=0;i<6;i++){ tx_byte(hdr[i]); sum+=hdr[i]; }
    for (i=0;i<len;i++){ tx_byte(data[i]); sum+=data[i]; }
    tx_byte(sum);
}

/* zbuduj DP (bool/value) do bufora */
static uint8_t put_dp_val(uint8_t *b, uint8_t dpid, uint8_t type, uint32_t val, uint8_t vlen)
{
    uint8_t i;
    b[0]=dpid; b[1]=type; b[2]=0; b[3]=vlen;
    for (i=0;i<vlen;i++) b[4+i] = (uint8_t)(val >> (8*(vlen-1-i)));
    return 4+vlen;
}

static void report_all(void)
{
    uint8_t buf[TXBUF]; uint8_t n=0;
    n += put_dp_val(buf+n, DP_LOCAL_TEMP, 0x02, (uint32_t)(uint16_t)thermostat_get_temp(), 4);
    n += put_dp_val(buf+n, DP_TARGET,     0x02, (uint32_t)(uint16_t)thermostat_get_target(), 4);
    n += put_dp_val(buf+n, DP_POSITION,   0x02, motor_get_percent(), 4);
    n += put_dp_val(buf+n, DP_BATTERY,    0x02, battery_get_pct(), 4);
    n += put_dp_val(buf+n, DP_MODE,       0x04, (uint8_t)thermostat_get_mode(), 1);
    n += put_dp_val(buf+n, DP_WINDOW,     0x01, thermostat_window_open(), 1);
    n += put_dp_val(buf+n, DP_NET,        0x01, s_net_joined, 1);
    n += put_dp_val(buf+n, DP_FAULT,      0x04, ntc_fault() ? 3 : (uint8_t)motor_get_fault(), 1);
    n += put_dp_val(buf+n, DP_CHILD_LOCK, 0x01, g_cfg.key_lock, 1);
    n += put_dp_val(buf+n, DP_BOOST,      0x01, thermostat_boost_active(), 1);
    send_frame(CMD_DP_REPORT, buf, n);
}

void uart_request_report(void){ report_req = 1; }

/* 1 = UART bezczynny: nic do odebrania/wysłania, nadawanie skończone, 100 ms ciszy na linii */
uint8_t uart_idle(void)
{
    if (rxt != rxh || flen || report_req || !(USART_SR & USART_SR_TC)) return 0;
    return (uint16_t)((uint16_t)g_ms - s_rx_t) >= 100;
}
void uart_request_pairing(void){ send_frame(CMD_NET_RESET, 0, 0); } /* moduł wchodzi w re-join */
uint8_t uart_net_joined(void){ return s_net_joined; }

/* obsługa pojedynczego DP przychodzącego (set) */
static void handle_dp_set(const uint8_t *p, uint8_t len)
{
    uint8_t i=0;
    while (i+4 <= len) {
        uint8_t dpid=p[i], type=p[i+1], vlen=p[i+3];
        const uint8_t *v=&p[i+4];
        uint32_t val=0; uint8_t k;
        for (k=0;k<vlen && k<4;k++) val=(val<<8)|v[k];
        switch (dpid) {
            case DP_POSITION:  thermostat_set_manual_pos((uint8_t)val); break; /* -> MANUAL */
            case DP_TARGET:    thermostat_set_target((int16_t)val); break;      /* ×10 °C */
            case DP_OFFSET:    thermostat_set_offset((int16_t)val); break;      /* korekta */
            case DP_MODE:      thermostat_set_mode((tmode_t)(val & 1)); break;
            case DP_PBAND:     thermostat_set_pband((uint8_t)val); cfg_save(); break;
            case DP_WINDOW_EN: thermostat_set_window_enable((uint8_t)val); break;
            case DP_PAIRING:   if (val) uart_request_pairing(); break;   /* tylko „ON” */
            case DP_CHILD_LOCK: g_cfg.key_lock = val ? 1 : 0; cfg_save(); break;
            case DP_BOOST:     thermostat_boost(val ? 1 : 0); break;
            case DP_CALIBRATE: if (val) motor_calibrate(CAL_SRC_DP); break;   /* tylko „ON” (0 = nic) */
            case DP_STALL_THR: g_cfg.stall_thresh=(uint16_t)val;
                               if(val>>8) g_cfg.stall_debounce=(uint8_t)(val>>8);
                               cfg_save(); break;
            default: break;
        }
        (void)type;
        i += 4+vlen;
    }
    uart_request_report();
}

/* product info w formacie Tuya: {"p":"<product key>","v":"<wersja MCU>","m":0} */
static const char PRODUCT_JSON[] = "{\"p\":\"trvstm8diy000000\",\"v\":\"1.0.0\",\"m\":0}";

static void dispatch(void)
{
    uint8_t cmd = frame[3];
    uint8_t len = frame[5];                 /* len_lo (ramki <256 B) */
    const uint8_t *data = &frame[6];
    thermostat_notify_rx();                 /* ramka z modułu = komunikacja żyje (reset failsafe) */
    switch (cmd) {
        case CMD_HEARTBEAT:                 /* odpowiedz: 0x00 po restarcie, potem 0x01 */
            { uint8_t b = s_first_hb ? 0 : 1; s_first_hb = 0; send_frame(CMD_HEARTBEAT,&b,1); }
            break;
        case CMD_PRODUCT:                   /* zwróć JSON product info */
            send_frame(CMD_PRODUCT, (const uint8_t*)PRODUCT_JSON, sizeof(PRODUCT_JSON)-1);
            break;
        case CMD_WORKMODE:                  /* puste = moduł sam steruje wskaźnikami sieci */
            send_frame(CMD_WORKMODE, 0, 0);
            break;
        case CMD_NET_STATUS:                /* przyjmij stan sieci (data[0]); połączony => HA żyje */
            if (len >= 1) s_net_joined = (data[0] >= 0x03) ? 1 : 0;
            send_frame(CMD_NET_STATUS, 0, 0);     /* ACK */
            break;
        case CMD_QUERY_STATE:               /* moduł prosi o wszystkie DP */
            report_all();
            break;
        case CMD_DP_SET:                    /* ustaw DP (pozycja/target/offset/tryb/...) */
            handle_dp_set(data, len);
            break;
        case CMD_TIME:                      /* czas — ignorujemy (bezczasowy); grzeczny ACK */
            send_frame(CMD_TIME, 0, 0);
            break;
        default: break;                     /* nieznane komendy: milcz (nie blokuj) */
    }
}

void uart_poll(void)
{
    /* złóż ramkę z pierścienia; nagłówek 55 AA, len w bajcie 5, suma na końcu */
    while (rxt != rxh) {
        uint8_t c = rxb[rxt]; rxt=(uint8_t)(rxt+1); if(rxt>=RXBUF) rxt=0;
        if (flen==0 && c!=0x55) continue;
        if (flen==1 && c!=0xAA) { flen=0; continue; }
        if (flen < sizeof(frame)) frame[flen++]=c;
        if (flen>=6) {
            uint8_t total = 6 + frame[5] + 1;     /* nagłówek+dane+suma */
            if (flen >= total) {
                uint8_t sum=0,i;
                for (i=0;i<total-1;i++) sum+=frame[i];
                if (sum==frame[total-1]) dispatch();
                flen=0;
            }
        }
    }
    if (report_req) { report_req=0; report_all(); }
}
