/* battery.c — pomiar baterii przez PVD (programowalny detektor napięcia), JAK STOCK.
 * Stock NIE używa ADC do baterii (RE: FUN_00d2ae/efb5 to tylko temperatura, ch3).
 * Zamiast tego ustawia próg komparatora PVD (PWR_CSR1 PLS[3:1]) i czyta flagę PVDOF —
 * przemiatając progi wie, w którym przedziale jest VDD (~0,2 V rozdzielczości, dość dla
 * płaskiej krzywej LiFePO4). Bateria zasila kość przez diodę (~0,19 V): Vbat = VDD + spadek.
 *
 * POTWIERDZONE HW 2026-11-28 @VDD~2,9V: PVDOF=CSR1 bit6, =1 gdy VDD<próg; flaga
 *    przeskoczyła między progiem 2,85 a 3,05 V (VDD~2,95) — zgodnie z miernikiem.
 * Zostaje do dostrojenia: progi pvd_mv[] (wartości z RM0031, ±) i krzywa %/LiFePO4.
 */
#include "stm8l052.h"
#include "config.h"
#include "battery.h"

/* Progi PVD (STM8L15x/05x, zbocze narastające, z RM0031 — orientacyjnie) [mV] */
static const uint16_t pvd_mv[7] = { 1850, 2050, 2260, 2450, 2650, 2850, 3050 };

static uint16_t s_mv = 3200;

/* true gdy VDD < próg PLS=lvl (zał.: PVDOF=1 poniżej progu — DO WALIDACJI) */
static uint8_t pvd_below(uint8_t lvl)
{
    uint16_t t;
    PWR_CSR1 = (uint8_t)((PWR_CSR1 & ~PWR_CSR1_PLS_MASK) | (uint8_t)(lvl << 1) | PWR_CSR1_PVDE);
    for (t = 0; t < 8000; t++) nop();      /* rozruch komparatora */
    return (PWR_CSR1 & PWR_CSR1_PVDOF) ? 1 : 0;
}

void battery_sample(void)
{
    uint8_t lvl;
    uint16_t vdd = 3100;                    /* domyślnie: powyżej najwyższego progu */
    for (lvl = 0; lvl < 7; lvl++) {
        if (pvd_below(lvl)) {               /* pierwszy próg, poniżej którego jest VDD */
            vdd = (lvl == 0) ? (uint16_t)(pvd_mv[0] - 100)
                             : (uint16_t)((pvd_mv[lvl-1] + pvd_mv[lvl]) / 2);
            break;
        }
    }
    PWR_CSR1 &= (uint8_t)~PWR_CSR1_PVDE;    /* wyłącz PVD (oszczędność) */
    s_mv = vdd + BAT_DIODE_DROP_MV;         /* napięcie baterii = VDD + spadek diody */
}

uint16_t battery_get_mv(void) { return s_mv; }

uint8_t battery_get_pct(void)
{
    /* LiFePO4: ~3.4 V pełne, ~2.5 V puste (płaska krzywa) — przybliżenie liniowe */
    if (s_mv >= 3350) return 100;
    if (s_mv <= 2500) return 0;
    return (uint8_t)(((uint32_t)(s_mv - 2500) * 100u) / (3350 - 2500));
}
