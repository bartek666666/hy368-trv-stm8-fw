/* cfg.h — trwała konfiguracja w data-EEPROM (kalibracja, progi stall, setpoint). */
#ifndef CFG_H
#define CFG_H
#include <stdint.h>

typedef struct {
    uint16_t magic;         /* znacznik ważności */
    uint16_t valve_max_ms;  /* czas pełnego skoku (kalibracja) */
    uint16_t stall_thresh;  /* próg detekcji stall */
    uint8_t  stall_debounce;/* liczba próbek */
    uint8_t  last_setpoint; /* ostatnia docelowa temp ×2 (failsafe) */
    uint8_t  last_percent;  /* ostatnia pozycja % */
    uint8_t  pband_x10;     /* pasmo proporcjonalne regulatora ×10 °C */
    uint8_t  crc;           /* suma kontrolna */
} cfg_t;

extern cfg_t g_cfg;

void cfg_load(void);        /* wczytaj z EEPROM lub ustaw domyślne */
void cfg_save(void);        /* zapisz do EEPROM (odblokowanie DUKR) */

#endif
