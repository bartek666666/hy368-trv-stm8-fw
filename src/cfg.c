/* cfg.c — odczyt/zapis konfiguracji w data-EEPROM (0x1000). */
#include "stm8l052.h"
#include "config.h"
#include "cfg.h"

#define CFG_MAGIC 0x54Du   /* zmieniany przy zmianie układu cfg_t */
cfg_t g_cfg;

static uint8_t cfg_crc(const cfg_t *c)
{
    const uint8_t *p = (const uint8_t *)c;
    uint8_t s = 0, i;
    for (i = 0; i < sizeof(cfg_t) - 1; i++) s += p[i];
    return s;
}

void cfg_defaults(void)
{
    g_cfg.magic = CFG_MAGIC;
    g_cfg.valve_max_ms = 0;                /* 0 = nieskalibrowany -> autostart robi pełną kalibrację */
    g_cfg.stall_thresh = STALL_THRESH_DEF;
    g_cfg.stall_debounce = STALL_DEBOUNCE_DEF;
    g_cfg.last_setpoint = 40;              /* 20.0 °C ×2 */
    g_cfg.last_percent = 0;
    g_cfg.pband_x10 = 20;                  /* 2.0 °C */
    g_cfg.temp_corr = 0;
    g_cfg.win_min = 20;
    g_cfg.autolock = 0;
    g_cfg.sp_min = 5;
    g_cfg.sp_max = 35;
    g_cfg.boost_10s = 30;                  /* 300 s, jak oryginał */
    g_cfg.descale_d = 7;                   /* pełny skok zaworu raz w tygodniu */
    g_cfg.flip = 0;
    g_cfg.key_lock = 0;
    g_cfg.crc = cfg_crc(&g_cfg);
}

/* wartości spoza zakresu -> domyślne dla danego pola (np. po uszkodzeniu) */
static void cfg_sanitize(void)
{
    if (g_cfg.temp_corr < -9 || g_cfg.temp_corr > 9) g_cfg.temp_corr = 0;
    if (g_cfg.win_min != 0 && (g_cfg.win_min < 5 || g_cfg.win_min > 60)) g_cfg.win_min = 20;
    if (g_cfg.autolock > 1) g_cfg.autolock = 0;
    if (g_cfg.sp_min < 5 || g_cfg.sp_min > 15) g_cfg.sp_min = 5;
    if (g_cfg.sp_max < 16 || g_cfg.sp_max > 35) g_cfg.sp_max = 35;
    if (g_cfg.boost_10s < 10 || g_cfg.boost_10s > 90) g_cfg.boost_10s = 30;
    if (g_cfg.descale_d > 14) g_cfg.descale_d = 7;
    if (g_cfg.flip > 1) g_cfg.flip = 0;
    if (g_cfg.key_lock > 1) g_cfg.key_lock = 0;
}

void cfg_load(void)
{
    const cfg_t *e = (const cfg_t *)EEPROM_BASE;
    g_cfg = *e;
    if (g_cfg.magic != CFG_MAGIC || g_cfg.crc != cfg_crc(&g_cfg))
        cfg_defaults();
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
