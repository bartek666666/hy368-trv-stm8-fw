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

/* ---- LCD: zewn. sterownik rodziny TM16xx (3-wire na GPIOD) — RE OFW + HW 2026-11-28 ---- */
#define LCD_PORT   GPIOD
#define LCD_CLK    0x04   /* PD2 — dane ważne na zboczu narastającym */
#define LCD_DATA   0x08   /* PD3 — LSB-first */
#define LCD_CS     0x02   /* PD1 — STB, niski na czas komendy */
#define LCD_EN_PORT GPIOA
#define LCD_EN_PIN  0x10  /* PA4 = enable płytki LCD (HIGH=ON); bez niego LCD ciemny */
#define LCD_BRIGHT  7     /* 0..7 -> komenda 0x88|n (OFW domyślnie 1..8 z tablicy @0xF27E) */
#define LCD_FLIP    0     /* 1 = obrót 180° (głowica do góry nogami): font B + zamiana cyfr, jak OFW */

/* ---- Przyciski — 3 szt., CYFROWE, aktywne NISKIM z wewn. pull-upem ----
 * RE stocku (f29f = IDR&maska; init: input pull-up + IRQ, tryb 0x60; akcja po puszczeniu)
 * + mapowanie POTWIERDZONE NA HW 2026-11-28 (probe12). Front-end dotykowy jest poza MCU.
 * Bez pull-upu linie wiszą na 0 (stąd wcześniejsze „nic”).
 * Stock trzyma też PB6=HIGH i PC3=HIGH (cel nieznany — kopiujemy w touch_init). */
#define BTN_MODE_PORT  GPIOF
#define BTN_MODE_PIN   0x01   /* PF0 = zielony domek (kod akcji stocku 0x04) */
#define BTN_PLUS_PORT  GPIOD
#define BTN_PLUS_PIN   0x10   /* PD4 = "+" (0x08) */
#define BTN_MINUS_PORT GPIOD
#define BTN_MINUS_PIN  0x20   /* PD5 = "−" (0x10) */
/* bity logiczne maski z touch_scan() (1 = wciśnięty), używane przez buttons.c */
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
/* wg initu OFW (bf51): PB6 = wyjście (końcowo LOW), PB7 = wejście float + IRQ */
#define WAKE_OUT_PORT GPIOB   /* MCU->moduł */
#define WAKE_OUT_PIN  0x40    /* PB6 */
#define WAKE_IN_PORT  GPIOB   /* moduł->MCU */
#define WAKE_IN_PIN   0x80    /* PB7 */

/* ---- UART (moduł Zigbee Tuya) ---- */
#define UART_BAUD 9600u
/* BRR @16MHz: 16e6/9600 = 1666 = 0x0682 -> BRR1=0x68, BRR2=0x02 */
#define UART_BRR1 0x68
#define UART_BRR2 0x02

/* ---- Wersja FW (odpowiedź na 0x0B / OTA): kodowanie Tuya (maj<<6)|(min<<4)|patch, patch 0..15 ---- */
#define FW_VERSION_BYTE ((1u << 6) | (0u << 4) | 6u)   /* 1.0.6 */
#define OTA_MAX_SIZE    0x7000u   /* obszar aplikacji 0x9000–0xFFFF (etap 2); w transferze na sucho tylko limit */

/* ---- Tick systemowy ---- */
#define TICK_HZ 1000u     /* 1 ms */

/* ---- Parametry sterowania (domyślne, nadpisywalne z HA / EEPROM) ---- */
#define STALL_DEBOUNCE_DEF  18     /* kolejne półpróbki stall co 0,05 ms (0,9 ms, jak stock) */
#define STALL_DEBOUNCE_MIN   6     /* 0,3 ms */
#define STALL_DEBOUNCE_MAX  20     /* 1,0 ms = całe okno próbkowania (PWM_SAMPLE) */
#define STALL_PERIODS_DEF    1     /* kraniec po tylu kolejnych przerwach PWM (×10 ms) z zatrzymaniem */
#define STALL_PERIODS_MAX    5
#define MOTOR_PWM_PERIOD      90   /* ~0x5a ticków — z RE */
#define CAL_RETRY_MAX         3    /* ponowienia przy błędzie ruchu */
#define MOTOR_PWM_MIN        10    /* n: zakres prędkości (wypełnienie PWM %), krok 10 */
#define MOTOR_PWM_MAX        90
/* pozycja/czas ruchu liczone w jednostkach = motor_tdiv() ms (1 ms przy >=60 %, 2 ms 30..50 %, 4 ms 10..20 %),
 * żeby wolny skok zmieścił się w uint16 i limitach poniżej */
#define PINGPONG_RUN          3    /* fałszywe krańce pod rząd w normalnej pracy = ping-pong */
#define MIN_STROKE_MS      1000    /* min. sensowny skok [jedn.]; krótszy = fałszywy stall */
#define CAL_TIMEOUT_MS    55000u   /* limit fazy kalibracji [jedn.]: pełny skok bez zaworu ~19 s (HW 2026-11-28),
                                      płytka V4.0 (Korytarz_2) >30 s; < CAL_POS_REF (60000) w motor.c */
#define LCD_IDLE_TICKS      120    /* wygaszenie LCD po bezczynności (×250 ms = 30 s) */
#define STARTUP_CD            5    /* [s] odliczanie na LCD po zasilaniu przed auto-kalibracją */
#define HA_SILENCE_MS      1800000u /* 30 min bez Zigbee -> failsafe */
#define BAT_AA              0      /* g_cfg.bat_type: 2× AA alkaliczne */
#define BAT_LIFEPO4         1      /* g_cfg.bat_type: LiFePO4 */
#define BAT_LOW_MV         2600    /* próg słabej baterii (LiFePO4), na napięciu baterii */
#define BAT_CRIT_MV        2400
#define BAT_DIODE_DROP_MV  190     /* spadek dioda bateria->VDD (HW: 3,11 bat vs 2,92 VDD) — DO WERYFIKACJI */

/* ---- Napięcie referencyjne wewnętrzne (VREFINT) ---- */
#define VREFINT_MV 1224u  /* typ.; kalibrowane fabrycznie, do odczytu z opcji */

#endif /* CONFIG_H */
