/* config.h — pinout (z RE stocku) i parametry FW głowicy TRV.
 * Piny mostka/stall/LCD-CLK/DATA/przyciski z reverse-engineeringu; CS LCD i kanał NTC
 * oznaczone do weryfikacji empirycznej (test-FW).
 */
#ifndef CONFIG_H
#define CONFIG_H
#include "stm8l052.h"

/* ---- Mostek H silnika (GPIOE, z RE) ---- */
#define MOT_PORT   GPIOE
#define MOT_IN0    0x01   /* PE0 */
#define MOT_IN1    0x02   /* PE1 */
#define MOT_IN2    0x04   /* PE2 */
#define MOT_IN3    0x08   /* PE3 */
#define MOT_INMASK 0x0F
#define MOT_EN     0x40   /* PE6 = enable mostka */

/* ---- Detekcja stall: komparator prądu -> wejście GPIOC PC2 (z RE) ---- */
#define STALL_PORT GPIOC
#define STALL_PIN  0x04   /* PC2 */

/* ---- LCD HT1621 (3-wire na GPIOD, z RE) ---- */
#define LCD_PORT   GPIOD
#define LCD_CLK    0x04   /* PD2 (z RE, latch na zboczu narast.) */
#define LCD_DATA   0x08   /* PD3 (z RE, LSB-first) */
#define LCD_CS     0x02   /* PD1 — ? do weryfikacji (strobe/CS) */

/* ---- Przyciski — 3 szt., CYFROWE (z RE stocku 2026-11-28: f29f = IDR&maska) ----
 * KOREKTA: NIE PC0/1/3 (to było zgadywane), NIE pojemnościowe w MCU. Stock czyta
 * trzy bity cyfrowe, aktywne WYSOKIM (wciśnięty=1), z debounce, na DWÓCH portach:
 *   PF0 (GPIOF 0x01) — kod akcji stocku 0x04
 *   PD4 (GPIOD 0x10) — kod akcji 0x08
 *   PD5 (GPIOD 0x20) — kod akcji 0x10
 * ⚠️ Które = +/−/MODE: NIEzwalidowane (brak sygnału na HW — front-board/taśma, do
 * sprawdzenia analizatorem). Pojemniościowość (jeśli jest) robiona poza MCU; MCU widzi poziom. */
#define BTN_PLUS_PORT  GPIOF
#define BTN_PLUS_PIN   0x01   /* PF0 (przypisanie +/−/MODE do potwierdzenia na HW) */
#define BTN_A_PORT     GPIOD
#define BTN_A_PIN      0x10   /* PD4 */
#define BTN_B_PORT     GPIOD
#define BTN_B_PIN      0x20   /* PD5 */
/* Placeholdery dla kompilacji buttons.c/main.c (touch_scan=0, więc nieaktywne).
 * Do przerobienia na realny odczyt PF0/PD4/PD5 (2 porty) gdy touch zwalidowany analizatorem. */
#define BTN_PORT   GPIOC
#define BTN_PLUS   0x01
#define BTN_MINUS  0x02
#define BTN_MODE   0x08
#define BTN_MASK   (BTN_PLUS|BTN_MINUS|BTN_MODE)

/* ---- NTC na ADC ---- */
#define ADC_CH_NTC 3      /* Z RE stocku 2026-11-27 (FUN_00d2ae: jedyny kanał ADC -> LUT temp @0xCD1C).
                           * KOREKTA: wcześniejsze "ch6" było artefaktem — skanowałem przy
                           * NIEZASILANYM dzielniku NTC. Do potwierdzenia na HW z podanym PE7. */
/* Zasilanie dzielnika NTC: PE7 wysoki tylko na czas pomiaru (stock f298 ON / f2f3 OFF) */
#define NTC_PWR_PORT  GPIOE
#define NTC_PWR_PIN   0x80   /* PE7 */
/* ADC: wymagane DMAOFF (SQR1|0x80), START=CR1|0x02 (nie 2×ADON!), MAX sample-time
 * (CR2 SMTP1=7 dla kanałów zwykłych, CR3 SMTP2=7 dla wewn.) — stock używa SMTP1=7 */
#define ADC_SMTP1_MAX 0x07
#define ADC_SMTP2_MAX 0xE0
#define ADC_CR2_NTC   0x87   /* config CR2 stocku dla NTC: bit7 + SMTP1=7 (z RE klastra ch3) */
/* Indeks tablicy NTC (ntc_table.h, ze stocku) -> temperatura ×10 [°C]:
 *   temp_x10 = indeks * NTC_STEP_X10 + NTC_BASE_X10
 * Krok 0,5 °C (standard Tuya TRV). BASE zakotwiczony: HW pokój ~21 °C = indeks ~47.
 * ⚠️ do potwierdzenia termometrem (1 punkt wystarczy do korekty BASE). */
#define NTC_STEP_X10  5
#define NTC_BASE_X10  (-25)   /* indeks 0 = -2,5 °C; indeks 47 = 21,0 °C */

/* ---- Linie wake modułu Zigbee (config TYZS5: oba aktywne NISKIM, lv:0) ---- */
/* Numery GPIO STM8 do ustalenia z RE/schematu (// ?) — wolne piny GPIOB */
#define WAKE_OUT_PORT GPIOB   /* ? MCU->moduł (odpowiada soc pin4) */
#define WAKE_OUT_PIN  0x80    /* ? PB7 */
#define WAKE_IN_PORT  GPIOB   /* ? moduł->MCU (odpowiada mcu pin5, EXTI) */
#define WAKE_IN_PIN   0x40    /* ? PB6 */

/* ---- UART (moduł Zigbee Tuya) ---- */
#define UART_BAUD 9600u
/* BRR @16MHz: 16e6/9600 = 1666 = 0x0682 -> BRR1=0x68, BRR2=0x02 */
#define UART_BRR1 0x68
#define UART_BRR2 0x02

/* ---- Tick systemowy ---- */
#define TICK_HZ 1000u     /* 1 ms */

/* ---- Parametry sterowania (domyślne, nadpisywalne z HA / EEPROM) ---- */
#define STALL_DEBOUNCE_DEF   8     /* liczba kolejnych próbek stall (jak stock) */
#define STALL_THRESH_DEF     50    /* próg (jednostka zależna od czujnika) */
#define MOTOR_PWM_PERIOD      90   /* ~0x5a ticków — z RE */
#define CAL_RETRY_MAX         3    /* ponowienia przy błędzie ruchu */
#define MIN_STROKE_MS      1000    /* min. sensowny skok [ms]; krótszy = fałszywy stall */
#define LCD_IDLE_TICKS      120    /* wygaszenie LCD po bezczynności (×250 ms = 30 s) */
#define STARTUP_CD            5    /* [s] odliczanie na LCD po zasilaniu przed auto-kalibracją */
#define HA_SILENCE_MS      1800000u /* 30 min bez Zigbee -> failsafe */
#define BAT_LOW_MV         2600    /* próg słabej baterii (LiFePO4), na napięciu baterii */
#define BAT_CRIT_MV        2400
#define BAT_DIODE_DROP_MV  190     /* spadek dioda bateria->VDD (HW: 3,11 bat vs 2,92 VDD) — DO WERYFIKACJI */

/* ---- Napięcie referencyjne wewnętrzne (VREFINT) ---- */
#define VREFINT_MV 1224u  /* typ.; kalibrowane fabrycznie, do odczytu z opcji */

#endif /* CONFIG_H */
