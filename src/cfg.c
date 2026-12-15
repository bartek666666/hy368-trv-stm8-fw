/* cfg.c — odczyt/zapis konfiguracji w data-EEPROM (0x1000). */
#include "stm8l052.h"
#include "config.h"
#include "cfg.h"

#define CFG_MAGIC 0x555u   /* zmieniany przy zmianie układu cfg_t */
#define CFG_MAGIC_554 0x554u   /* układ bez stall_periods, czułość w próbkach 0,1 ms — migrowany w cfg_load() */
#define CFG_MAGIC_553 0x553u   /* układ bez at_min_pwm (i jak 0x554) — migrowany w cfg_load() */
#define CFG_MAGIC_OLD 0x552u   /* układ bez lcd_bright/bat_type/failsafe_h2 (i jak 0x553) — migrowany w cfg_load() */
cfg_t g_cfg;

static uint8_t sum8(const uint8_t *p, uint8_t n)
{
    uint8_t s = 0;
    while (n--) s += *p++;
    return s;
}
static uint8_t cfg_crc(const cfg_t *c) { return sum8((const uint8_t *)c, sizeof(cfg_t) - 1); }

void cfg_defaults(void)
{
    g_cfg.magic = CFG_MAGIC;
    g_cfg.valve_max_ms = 0;                /* 0 = nieskalibrowany -> autostart robi pełną kalibrację */
    g_cfg.stall_debounce = STALL_DEBOUNCE_DEF;
    g_cfg.last_setpoint = 40;              /* 20.0 °C ×2 */
    g_cfg.last_percent = 0;
    g_cfg.pband_x10 = 20;                  /* 2.0 °C */
    g_cfg.temp_corr_x10 = 0;
    g_cfg.win_min = 20;
    g_cfg.autolock = 0;
    g_cfg.sp_min = 5;
    g_cfg.sp_max = 35;
    g_cfg.boost_10s = 30;                  /* 300 s, jak oryginał */
    g_cfg.descale_d = 7;                   /* pełny skok zaworu raz w tygodniu */
    g_cfg.flip = 1;                 /* domyślnie obrócony: tak czyta się na zaworze */
    g_cfg.key_lock = 0;
    g_cfg.lcd_always = 0;
    g_cfg.motor_pwm = 90;                  /* jak OFW; mniej = ciszej, wolniej, słabszy docisk */
    g_cfg.valve_open_ms = 0;
    g_cfg.lcd_bright = 8;
    g_cfg.bat_type = BAT_AA;
    g_cfg.failsafe_h2 = 8;                 /* 4 h */
    g_cfg.at_min_pwm = 40;
    g_cfg.stall_periods = STALL_PERIODS_DEF;
    g_cfg.crc = cfg_crc(&g_cfg);
}

/* wartości spoza zakresu -> domyślne dla danego pola (np. po uszkodzeniu) */
static void cfg_sanitize(void)
{
    if (g_cfg.temp_corr_x10 < -90 || g_cfg.temp_corr_x10 > 90) g_cfg.temp_corr_x10 = 0;
    if (g_cfg.stall_debounce < STALL_DEBOUNCE_MIN) g_cfg.stall_debounce = STALL_DEBOUNCE_MIN;
    if (g_cfg.stall_debounce > STALL_DEBOUNCE_MAX) g_cfg.stall_debounce = STALL_DEBOUNCE_MAX;   /* dawne > okna: i tak prawie nie wykrywały */
    if (g_cfg.stall_periods < 1 || g_cfg.stall_periods > STALL_PERIODS_MAX) g_cfg.stall_periods = STALL_PERIODS_DEF;
    if (g_cfg.pband_x10 < 5 || g_cfg.pband_x10 > 60) g_cfg.pband_x10 = 20;
    if (g_cfg.win_min != 0 && (g_cfg.win_min < 5 || g_cfg.win_min > 60)) g_cfg.win_min = 20;
    if (g_cfg.autolock > 1) g_cfg.autolock = 0;
    if (g_cfg.sp_min < 5 || g_cfg.sp_min > 15) g_cfg.sp_min = 5;
    if (g_cfg.sp_max < 16 || g_cfg.sp_max > 35) g_cfg.sp_max = 35;
    if (g_cfg.boost_10s < 10 || g_cfg.boost_10s > 90) g_cfg.boost_10s = 30;
    if (g_cfg.descale_d > 14) g_cfg.descale_d = 7;
    if (g_cfg.flip > 1) g_cfg.flip = 1;
    if (g_cfg.lcd_always > 1) g_cfg.lcd_always = 0;
    if (g_cfg.key_lock > 1) g_cfg.key_lock = 0;
    if (g_cfg.valve_open_ms < MIN_STROKE_MS || g_cfg.valve_open_ms > 60000) g_cfg.valve_open_ms = 0;
    if (g_cfg.lcd_bright < 1 || g_cfg.lcd_bright > 8) g_cfg.lcd_bright = 8;
    if (g_cfg.bat_type > BAT_LIFEPO4) g_cfg.bat_type = BAT_AA;
    if (g_cfg.failsafe_h2 < 1 || g_cfg.failsafe_h2 > 24) g_cfg.failsafe_h2 = 8;
    if (g_cfg.at_min_pwm < 40 || g_cfg.at_min_pwm > MOTOR_PWM_MAX || g_cfg.at_min_pwm % 10) g_cfg.at_min_pwm = 40;
    if (g_cfg.motor_pwm < MOTOR_PWM_MIN || g_cfg.motor_pwm > MOTOR_PWM_MAX || g_cfg.motor_pwm % 10) g_cfg.motor_pwm = 90;
}

void cfg_load(void)
{
    const cfg_t *e = (const cfg_t *)EEPROM_BASE;
    const uint8_t *b = (const uint8_t *)EEPROM_BASE;
    const uint8_t old_n = sizeof(cfg_t) - 5;          /* układ 0x552: bez lcd_bright/bat_type/failsafe_h2/at_min_pwm/stall_periods */
    const uint8_t n553 = sizeof(cfg_t) - 2;           /* układ 0x553: bez at_min_pwm/stall_periods */
    const uint8_t n554 = sizeof(cfg_t) - 1;           /* układ 0x554: bez stall_periods */
    uint8_t mig = 1;                                  /* migracja: ustawienia i kalibracja zostają */
    g_cfg = *e;
    if (g_cfg.magic == CFG_MAGIC_554 && b[n554 - 1] == sum8(b, n554 - 1)) {
    } else if (g_cfg.magic == CFG_MAGIC_553 && b[n553 - 1] == sum8(b, n553 - 1)) {
        g_cfg.at_min_pwm = 40;
    } else if (g_cfg.magic == CFG_MAGIC_OLD && b[old_n - 1] == sum8(b, old_n - 1)) {
        g_cfg.lcd_bright = 8;
        g_cfg.bat_type = BAT_AA;
        g_cfg.failsafe_h2 = 8;
        g_cfg.at_min_pwm = 40;
    } else {
        mig = 0;
        if (g_cfg.magic != CFG_MAGIC || g_cfg.crc != cfg_crc(&g_cfg)) cfg_defaults();
    }
    if (mig) {
        g_cfg.magic = CFG_MAGIC;
        g_cfg.stall_debounce = (uint8_t)(g_cfg.stall_debounce * 2);   /* próbki 0,1 ms -> półpróbki 0,05 ms */
        g_cfg.stall_periods = STALL_PERIODS_DEF;
        g_cfg.crc = cfg_crc(&g_cfg);
    }
    cfg_sanitize();
}

static void eeprom_unlock(void)
{
    FLASH_DUKR = FLASH_DUKR_KEY1;
    FLASH_DUKR = FLASH_DUKR_KEY2;
}

void cfg_save(void)
{
    volatile uint8_t *e = (volatile uint8_t *)EEPROM_BASE;
    const uint8_t *s = (const uint8_t *)&g_cfg;
    uint8_t i;
    g_cfg.crc = cfg_crc(&g_cfg);
    eeprom_unlock();
    for (i = 0; i < sizeof(cfg_t); i++) {
        uint16_t t;
        if (e[i] == s[i]) continue;                         /* bez zbędnego zużycia EEPROM */
        e[i] = s[i];
        for (t = 0; t < 20000 && !(FLASH_IAPSR & 0x04); t++) ;   /* czekaj na EOP */
    }
    FLASH_IAPSR &= ~0x08;   /* zablokuj ponownie (DUL) */
}

/* ---- diagnostyka w EEPROM za cfg_t (odczyt przez SWIM: 0x1040..0x1043) ----
 * [0] liczba startów  [1] RST_SR ostatniego startu  [2] liczba kalibracji  [3] źródło ostatniej (CAL_SRC_*)
 * [4] znacznik raportu  [5..] cal_report_t (raport ostatniej kalibracji)
 * Zapis tylko przy starcie i kalibracji — znikome zużycie EEPROM. */
#define DIAG_BASE (EEPROM_BASE + 0x40u)
void ee_write(uint16_t addr, uint8_t v)
{
    volatile uint8_t *e = (volatile uint8_t *)addr;
    uint16_t t;
    if (*e == v) return;
    eeprom_unlock();
    *e = v;
    for (t = 0; t < 20000 && !(FLASH_IAPSR & 0x04); t++) ;
    FLASH_IAPSR &= ~0x08;
}
static void diag_put(uint8_t off, uint8_t v) { ee_write(DIAG_BASE + off, v); }
void diag_boot(void)
{
    uint8_t rst = RST_SR;
    RST_SR = 0x3F;
    diag_put(0, (uint8_t)(((volatile uint8_t *)DIAG_BASE)[0] + 1));
    diag_put(1, rst);
}
void diag_cal(uint8_t src)
{
    diag_put(2, (uint8_t)(((volatile uint8_t *)DIAG_BASE)[2] + 1));
    diag_put(3, src);
}

#define DIAG_REP_OFF 4
#define DIAG_REP_MAGIC 0xA6   /* zmieniany przy zmianie układu cal_report_t */
void diag_cal_report_save(const cal_report_t *r)
{
    const uint8_t *p = (const uint8_t *)r;
    uint8_t i;
    for (i = 0; i < sizeof(cal_report_t); i++) diag_put((uint8_t)(DIAG_REP_OFF + 1 + i), p[i]);
    diag_put(DIAG_REP_OFF, DIAG_REP_MAGIC);
}
void diag_cal_report_load(cal_report_t *r)
{
    const volatile uint8_t *e = (const volatile uint8_t *)DIAG_BASE;
    uint8_t *p = (uint8_t *)r, i;
    for (i = 0; i < sizeof(cal_report_t); i++)
        p[i] = (e[DIAG_REP_OFF] == DIAG_REP_MAGIC) ? e[DIAG_REP_OFF + 1 + i] : 0;
    if (!r->tdiv) r->tdiv = 1;
}
