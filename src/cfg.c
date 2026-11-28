/* cfg.c — odczyt/zapis konfiguracji w data-EEPROM (0x1000). */
#include "stm8l052.h"
#include "config.h"
#include "cfg.h"

#define CFG_MAGIC 0x54Bu   /* 'TRV' skrót */
cfg_t g_cfg;

static uint8_t cfg_crc(const cfg_t *c)
{
    const uint8_t *p = (const uint8_t *)c;
    uint8_t s = 0, i;
    for (i = 0; i < sizeof(cfg_t) - 1; i++) s += p[i];
    return s;
}

static void cfg_defaults(void)
{
    g_cfg.magic = CFG_MAGIC;
    g_cfg.valve_max_ms = 0;                /* 0 = nieskalibrowany -> autostart robi pełną kalibrację */
    g_cfg.stall_thresh = STALL_THRESH_DEF;
    g_cfg.stall_debounce = STALL_DEBOUNCE_DEF;
    g_cfg.last_setpoint = 40;              /* 20.0 °C ×2 */
    g_cfg.last_percent = 0;
    g_cfg.pband_x10 = 20;                  /* 2.0 °C */
    g_cfg.crc = cfg_crc(&g_cfg);
}

void cfg_load(void)
{
    const cfg_t *e = (const cfg_t *)EEPROM_BASE;
    g_cfg = *e;
    if (g_cfg.magic != CFG_MAGIC || g_cfg.crc != cfg_crc(&g_cfg))
        cfg_defaults();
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
    for (i = 0; i < sizeof(cfg_t); i++) e[i] = s[i];
    FLASH_IAPSR &= ~0x08;   /* zablokuj ponownie (DUL) */
}
