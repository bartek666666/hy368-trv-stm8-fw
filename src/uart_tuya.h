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
#define DP_STALL_SENS 7   /* set (zgodność ze starym konwerterem): czułość w próbkach 0,1 ms 3..10 -> ×2; v1.0.4 nie raportuje */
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
/* raport ostatniej kalibracji (wysyłany z ustawieniami, też sam po każdej kalibracji) */
#define DP_CAL_OPEN1 29   /* report: czas fazy 1 (otwieranie) [ms], 0 = nieosiągnięta */
#define DP_CAL_CLOSE 30   /* report: czas fazy 2 (zamykanie = skok) [ms] */
#define DP_CAL_OPEN2 31   /* report: czas fazy 3 (otwieranie) [ms] */
#define DP_CAL_SPEED 32   /* report: prędkość [%] w tej kalibracji */
#define DP_CAL_SENS  33   /* report: czułość krańca w tej kalibracji */
#define DP_CAL_MINMV 34   /* report: minimum napięcia baterii pod obciążeniem [mV] (~0,2 V) */
#define DP_CAL_RESULT 36  /* report: wynik ostatniej kalibracji enum 0 OK, 1 fałszywy kraniec, 2 kraniec niewykryty */
#define DP_AT_MIN_SPEED 37 /* set/report: minimalna prędkość autodoboru [%] 40..90 co 10 (= menu U) */
#define DP_AT_TRACE  39   /* report: stan autodoboru spakowany (autotune_trace()) — diagnostyka */
#define DP_FALSE_ENDS 38  /* report: fałszywe krańce w normalnej pracy od startu FW (seria 3 = ping-pong) */
#define DP_TX_LOST   40   /* report: ramki do modułu porzucone bez potwierdzenia od startu FW (diag) */
#define DP_TX_OVF    41   /* report: ramki wyrzucone z pełnej kolejki, zanim poszły, od startu FW (diag) */
#define DP_ACK_MAX   42   /* report: najdłuższy czas potwierdzenia ramki przez moduł [ms] od startu FW (diag) */
#define DP_ACK_LATE  43   /* report: potwierdzenia po porzuceniu ramki (spóźnione) od startu FW (diag) */
#define DP_ACK_SEQ   44   /* report: potwierdzenia z innym seq niż ramka w locie od startu FW (diag) */
#define DP_STALL_PER 45   /* set/report: kraniec po N kolejnych oknach PWM (×10 ms) z zatrzymaniem, 1..5 */
#define DP_CAL_PER   46   /* report: trwałość krańca w ostatniej kalibracji */
/* v1.0.4: czułość w półpróbkach na nowych DP — DP 7/33 zostają w starych jednostkach, bo jeden konwerter
 * obsługuje też głowice na starszym FW (inaczej HA pokazywałby im połowę, a zapis z HA podwajał) */
#define DP_STALL_SENS2 47  /* set/report: kraniec = N kolejnych półpróbek PC2 po 0,05 ms (6..20, g_cfg.stall_debounce) */
#define DP_CAL_SENS2   48  /* report: czułość (półpróbki) w ostatniej kalibracji */
#define DP_UNJAM     49   /* set trigger: odklinowanie (zamknij 3 s pełną mocą bez krańca) + bazowanie; report 1 w trakcie */
#define DP_RX_BAD    50   /* report: ramki od modułu odrzucone (suma / długość / urwane) od startu FW (diag) */
#define DP_RX_JUNK   51   /* report: bajty od modułu poza ramką od startu FW (diag; zgubiony początek ramki) */
#define DP_MOD_WAKES 52   /* report: wybudzenia MCU przez moduł (linia WAKE_IN) od startu FW (diag) */
#define DP_RX_CMDS   53   /* report: poprawne polecenia DP_SET od modułu od startu FW (diag) */
#define DP_OTA_RESULT 54  /* report: wynik ostatniego OTA (0 OK, 1 CRC, 2 timeout, 3 rozmiar, 4 bramka, 255 brak) (diag) */
#define DP_OTA_SECS  55   /* report: czas ostatniego OTA [s] (diag) */
#define DP_OTA_RETRY 56   /* report: ponowione prośby o blok w ostatnim OTA (diag) */
#define DP_AUTOTUNE  35   /* set 1 = start autodoboru; report enum 0 idle, 1 trwa, 2 OK, 3 nieudany */

void uart_init(void);
void uart_poll(void);
void uart_rx_isr(void) __interrupt(IRQ_USART1_RX);
void uart_request_report(void);   /* zaznacz do wysłania raport stanu */
void uart_request_settings(void); /* zaznacz do wysłania raport ustawień (menu) */
void uart_request_cal(uint8_t repeat); /* wynik kalibracji/autodoboru (DP 29–40); repeat = powtórki po 30 s i 120 s */
uint8_t uart_idle(void);          /* 1 = można spać (brak ruchu na UART) */
void uart_request_pairing(void);  /* każ modułowi wejść w tryb parowania (re-join) */
uint8_t uart_net_joined(void);    /* 1 = moduł zgłasza dołączenie do sieci */
uint8_t uart_ota_busy(void);      /* 1 = trwa transfer OTA na sucho (OTA_DRY_RUN) — zawór stoi, MCU nie śpi */

#endif
