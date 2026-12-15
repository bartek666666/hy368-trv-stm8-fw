/* cfg.h — trwała konfiguracja w data-EEPROM (kalibracja, progi stall, setpoint). */
#ifndef CFG_H
#define CFG_H
#include <stdint.h>

typedef struct {
    uint16_t magic;         /* znacznik ważności */
    uint16_t valve_max_ms;  /* czas pełnego skoku (kalibracja) */
    uint8_t  stall_debounce;/* kraniec = tyle kolejnych półpróbek PC2=1 (×0,05 ms) w oknie przerwy PWM (6..20, DP7) */
    uint8_t  last_setpoint; /* ostatnia docelowa temp ×2 (failsafe) */
    uint8_t  last_percent;  /* ostatnia pozycja % */
    uint8_t  pband_x10;     /* pasmo proporcjonalne regulatora ×10 °C */
    /* menu ustawień (jak oryginał HY368) */
    int8_t   temp_corr_x10; /* 1: korekta temperatury −9,0..+9,0 °C (×10; menu co 0,5, HA co 0,1) */
    uint8_t  win_min;       /* 2: okno — czas zamknięcia 5..60 min, 0 = detekcja wyłączona */
    uint8_t  autolock;      /* 3: auto-blokada po 10 min bez obsługi (0/1) */
    uint8_t  sp_min;        /* 4: min. nastawa 5..15 °C */
    uint8_t  sp_max;        /* 5: max. nastawa 16..35 °C */
    uint8_t  boost_10s;     /* 6: czas BOOST ×10 s (10..90) */
    uint8_t  descale_d;     /* 8: odkamienianie co N dni (1..14), 0 = wyłączone */
    uint8_t  flip;          /* 9: obrót ekranu 180° (0/1) */
    uint8_t  key_lock;      /* blokada klawiatury (stan trwały) */
    uint8_t  lcd_always;    /* L: ekran stale włączony (0/1) — diagnostyka, zużywa baterię */
    uint8_t  motor_pwm;     /* n: prędkość silnika = wypełnienie PWM MOTOR_PWM_MIN..MAX %, krok 10 */
    uint16_t valve_open_ms; /* czas pełnego OTWARCIA (te same jednostki co valve_max_ms); 0 = nie zmierzony */
    uint8_t  lcd_bright;    /* J: jasność ekranu 1..8 (TM16xx 0x88|n-1) */
    uint8_t  bat_type;      /* b: 0 = 2× AA alkaliczne, 1 = LiFePO4 (krzywa % i progi) */
    uint8_t  failsafe_h2;   /* F: cisza HA -> MANUAL->AUTO, półgodziny 1..24 (0,5..12 h) */
    uint8_t  at_min_pwm;    /* U: minimalna prędkość autodoboru 40..90 % co 10 (niżej = cicho, ale słabszy docisk) */
    uint8_t  stall_periods; /* kraniec dopiero po tylu kolejnych oknach PWM (×10 ms) z zatrzymaniem, 1..5 (DP45) */
    uint8_t  crc;           /* suma kontrolna */
} cfg_t;

extern cfg_t g_cfg;

/* raport ostatniej kalibracji — EEPROM diag 0x1044.., DP 29–34 */
typedef struct {
    uint16_t open1, close, open2; /* czasy faz [jedn. = tdiv ms]: otwieranie / zamykanie (= skok) / otwieranie; 0 = nieosiągnięta */
    uint8_t  tdiv;                /* ms na jednostkę (zależy od prędkości) */
    uint8_t  speed, sens;         /* prędkość [%] i czułość krańca (półpróbki) w tej kalibracji */
    uint8_t  periods;             /* trwałość krańca w tej kalibracji */
    uint16_t min_mv;              /* minimum napięcia baterii pod obciążeniem [mV] */
    uint8_t  fault;               /* wynik: motor_fault_t (0 = OK) */
} cal_report_t;

void cfg_load(void);        /* wczytaj z EEPROM lub ustaw domyślne */
void cfg_save(void);        /* zapisz do EEPROM (odblokowanie DUKR) */
void cfg_defaults(void);    /* ustawienia fabryczne (bez zapisu) */

void ee_write(uint16_t addr, uint8_t v);   /* jeden bajt EEPROM (bez zapisu, gdy bez zmian) */
void diag_boot(void);          /* licznik startów + przyczyna resetu w EEPROM */
void diag_cal(uint8_t src);     /* licznik + źródło kalibracji w EEPROM */
void diag_cal_report_save(const cal_report_t *r);   /* raport kalibracji -> EEPROM (tylko zmienione bajty) */
void diag_cal_report_load(cal_report_t *r);         /* EEPROM -> raport (pusty, gdy brak) */

#endif
