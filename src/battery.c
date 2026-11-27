/* battery.c — VDD = VREFINT_mV * 4095 / ADC(VREFINT); VREFINT = ADC1_IN8 (kanał 8).
 * Bateria zasila kość przez diodę (~0,19 V spadku, HW 2026-11-27) => Vbat = VDD + spadek.
 * ⚠️ Stock NIE mierzy baterii przez ADC — to funkcja WŁASNA. Odczyt VREFINT na HW bywał
 *    niestabilny przy za krótkim sample-time; `adc_read_vrefint` używa teraz max SMTP+DMAOFF,
 *    ale CAŁY ten pomiar wymaga jeszcze WALIDACJI NA SPRZĘCIE (probe3).
 */
#include "stm8l052.h"
#include "config.h"
#include "ntc.h"      /* adc_read_vrefint() współdzielony z NTC */
#include "battery.h"

static uint16_t s_mv = 3200;

void battery_sample(void)
{
    uint16_t raw = adc_read_vrefint();           /* kanał 8 = VREFINT */
    uint16_t vdd;
    if (raw == 0) raw = 1;
    vdd = (uint16_t)(((uint32_t)VREFINT_MV * 4095u) / raw);  /* napięcie na pinie VDD */
    s_mv = vdd + BAT_DIODE_DROP_MV;              /* napięcie baterii (VDD + spadek diody) */
}

uint16_t battery_get_mv(void) { return s_mv; }

uint8_t battery_get_pct(void)
{
    /* LiFePO4: ~3.4 V pełne, ~2.5 V puste (płaska krzywa) — przybliżenie liniowe */
    if (s_mv >= 3350) return 100;
    if (s_mv <= 2500) return 0;
    return (uint8_t)(((uint32_t)(s_mv - 2500) * 100u) / (3350 - 2500));
}
