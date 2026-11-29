/* uart_tuya.h — protokół Tuya MCU (wariant Zigbee: 55 AA 02 seq cmd len) + własne DP. */
#ifndef UART_TUYA_H
#define UART_TUYA_H
#include "stm8l052.h"
#include <stdint.h>

/* własne DP (external converter Z2M) */
#define DP_POSITION   1   /* set/report % otwarcia */
#define DP_LOCAL_TEMP 2   /* report °C×10 */
#define DP_TARGET     3   /* set/report target ×2 */
#define DP_BATTERY    4   /* report % */
#define DP_FAULT      5   /* report kod błędu: 0 OK, 1/2 silnik (E1), 3 czujnik (E2) */
#define DP_CALIBRATE  6   /* set trigger */
#define DP_STALL_THR  7   /* set próg stall */
#define DP_BATT_MV    8   /* report mV (diag) */
#define DP_OFFSET     9   /* set korekta temperatury (×10, od HA/zewn. czujnika) */
#define DP_MODE      10   /* set tryb: 0=AUTO (termostat), 1=MANUAL_POS (%) */
#define DP_PBAND     11   /* set pasmo proporcjonalne regulatora (×10 °C, 5..60) */
#define DP_WINDOW    12   /* report: wykryto otwarte okno (zawór zamknięty) */
#define DP_WINDOW_EN 13   /* set: włącz/wyłącz detekcję otwartego okna */
#define DP_PAIRING   14   /* set: wyzwól ponowne parowanie Zigbee (re-join) */
#define DP_NET       15   /* report: stan sieci (0=brak, 1=dołączony) */
#define DP_CHILD_LOCK 16  /* set/report: blokada klawiatury (0/1) */
#define DP_BOOST     17   /* set/report: BOOST (0/1) */

void uart_init(void);
void uart_poll(void);
void uart_rx_isr(void) __interrupt(IRQ_USART1_RX);
void uart_request_report(void);   /* zaznacz do wysłania raport DP */
uint8_t uart_idle(void);          /* 1 = można spać (brak ruchu na UART) */
void uart_request_pairing(void);  /* każ modułowi wejść w tryb parowania (re-join) */
uint8_t uart_net_joined(void);    /* 1 = moduł zgłasza dołączenie do sieci */

#endif
