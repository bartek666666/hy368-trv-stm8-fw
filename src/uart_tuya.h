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
#define DP_STALL_SENS 7   /* set/report: kraniec = N kolejnych próbek PC2 (3..30, g_cfg.stall_debounce) */
#define DP_BATT_MV    8   /* report mV (diag) */
#define DP_OFFSET     9   /* set/report korekta temperatury ×10 (= menu 1, trwała, −90..90) */
#define DP_MODE      10   /* set tryb: 0=AUTO (termostat), 1=MANUAL_POS (%) */
#define DP_PBAND     11   /* set/report pasmo proporcjonalne regulatora (×10 °C, 5..60, = menu P) */
#define DP_WINDOW    12   /* report: wykryto otwarte okno (zawór zamknięty) */
#define DP_WIN_TIME  13   /* set/report: okno — czas zamknięcia [min] 0 = wył., 5..60 (= menu 2) */
#define DP_CHILD_LOCK 16  /* set/report: blokada klawiatury (0/1) */
#define DP_BOOST     17   /* set/report: BOOST (0/1) */
/* ustawienia z menu (raport „ustawienia”: po starcie, zapytaniu 0x08, zmianie) */
#define DP_AUTOLOCK  18   /* menu 3: auto-blokada (0/1) */
#define DP_SP_MIN    19   /* menu 4: min. nastawa [°C] 5..15 */
#define DP_SP_MAX    20   /* menu 5: max. nastawa [°C] 16..35 */
#define DP_BOOST_T   21   /* menu 6: czas BOOST [s] 100..900 co 100 */
#define DP_DESCALE   22   /* menu 8: odkamienianie co N dni, 0 = wył., 1..14 */
#define DP_FLIP      23   /* menu 9: obrót ekranu (0/1) */
#define DP_LCD_ON    24   /* menu L: stałe podświetlenie (0/1) */
#define DP_SPEED     25   /* menu n: prędkość silnika [%] 10..90 co 10 (zmiana -> kalibracja) */
#define DP_BRIGHT    26   /* menu J: jasność ekranu 1..8 */
#define DP_BAT_TYPE  27   /* menu b: typ baterii enum 0 = AA, 1 = LiFePO4 */
#define DP_FAILSAFE  28   /* menu F: czas failsafe w półgodzinach 1..24 */

void uart_init(void);
void uart_poll(void);
void uart_rx_isr(void) __interrupt(IRQ_USART1_RX);
void uart_request_report(void);   /* zaznacz do wysłania raport stanu */
void uart_request_settings(void); /* zaznacz do wysłania raport ustawień (menu) */
uint8_t uart_idle(void);          /* 1 = można spać (brak ruchu na UART) */
void uart_request_pairing(void);  /* każ modułowi wejść w tryb parowania (re-join) */
uint8_t uart_net_joined(void);    /* 1 = moduł zgłasza dołączenie do sieci */

#endif
