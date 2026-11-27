/* battery.c — VDD = VREFINT_mV * 4096 / ADC(VREFINT).
 * Głowica zasilana wprost z baterii (bez regulatora) => VDD = napięcie baterii.
 */
#include "stm8l052.h"
#include "config.h"
#include "ntc.h"      /* adc_read_channel() współdzielony z NTC */
#include "battery.h"

static uint16_t s_mv = 3200;

void battery_sample(void)
{
    uint16_t raw = adc_read_vrefint();
    if (raw == 0) raw = 1;
    /* VDD = Vrefint_nominal * 4096 / raw */
    s_mv = (uint16_t)(((uint32_t)VREFINT_MV * 4096u) / raw);
}

uint16_t battery_get_mv(void) { return s_mv; }

uint8_t battery_get_pct(void)
{
    /* LiFePO4: ~3.4 V pełne, ~2.5 V puste (płaska krzywa) — przybliżenie liniowe */
    if (s_mv >= 3350) return 100;
    if (s_mv <= 2500) return 0;
    return (uint8_t)(((uint32_t)(s_mv - 2500) * 100u) / (3350 - 2500));
}
