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
#include "cfg.h"
#include "battery.h"

/* Progi PVD (STM8L15x/05x, zbocze narastające, z RM0031 — orientacyjnie) [mV] */
static const uint16_t pvd_mv[7] = { 1850, 2050, 2260, 2450, 2650, 2850, 3050 };

static uint16_t s_mv = 3200;

/* śledzenie minimum pod obciążeniem (kalibracja): próg PVD schodzi w dół przy każdym przekroczeniu */
#define TRACK_SETTLE 30                     /* ×0,1 ms: rozruch komparatora po zmianie progu (~8000 nop w pvd_below) */
static volatile uint8_t s_trk_on = 0, s_trk_lvl, s_trk_hit, s_trk_wait;

static void pvd_level(uint8_t lvl)
{
    PWR_CSR1 = (uint8_t)((PWR_CSR1 & ~PWR_CSR1_PLS_MASK) | (uint8_t)(lvl << 1) | PWR_CSR1_PVDE);
}

/* VDD poniżej progu lvl (i powyżej lvl-1) -> napięcie baterii, jak w battery_sample() */
static uint16_t lvl_to_bat_mv(uint8_t lvl)
{
    uint16_t vdd = (lvl == 0) ? (uint16_t)(pvd_mv[0] - 100)
                              : (uint16_t)((pvd_mv[lvl-1] + pvd_mv[lvl]) / 2);
    return vdd + BAT_DIODE_DROP_MV;
}

/* true gdy VDD < próg PLS=lvl (zał.: PVDOF=1 poniżej progu — DO WALIDACJI) */
static uint8_t pvd_below(uint8_t lvl)
{
    uint16_t t;
    pvd_level(lvl);
    for (t = 0; t < 8000; t++) nop();      /* rozruch komparatora */
    return (PWR_CSR1 & PWR_CSR1_PVDOF) ? 1 : 0;
}

void battery_sample(void)
{
    uint8_t lvl;
    uint16_t mv = 3100 + BAT_DIODE_DROP_MV; /* domyślnie: powyżej najwyższego progu */
    if (s_trk_on) return;                   /* śledzenie minimum trzyma próg PVD */
    for (lvl = 0; lvl < 7; lvl++) {
        if (pvd_below(lvl)) { mv = lvl_to_bat_mv(lvl); break; }   /* pierwszy próg, poniżej którego jest VDD */
    }
    PWR_CSR1 &= (uint8_t)~PWR_CSR1_PVDE;    /* wyłącz PVD (oszczędność) */
    s_mv = mv;                              /* napięcie baterii = VDD + spadek diody */
}

/* Minimum napięcia w ruchu: zaczyna od najwyższego progu; ISR co 0,1 ms sprawdza PVDOF i przy
 * przekroczeniu (po rozruchu komparatora) obniża próg o jeden — łapie też krótkie spadki rozruchu.
 * Rozdzielczość = progi PVD (~0,2 V). */
void battery_track_start(void)
{
    s_trk_on = 0;
    s_trk_lvl = 6; s_trk_hit = 0; s_trk_wait = TRACK_SETTLE;
    pvd_level(6);
    s_trk_on = 1;
}

void battery_track_poll(void)
{
    if (!s_trk_on) return;
    if (s_trk_wait) { s_trk_wait--; return; }
    if (!(PWR_CSR1 & PWR_CSR1_PVDOF)) return;
    s_trk_hit = 1;                          /* VDD zeszło poniżej progu s_trk_lvl */
    if (s_trk_lvl) { s_trk_lvl--; pvd_level(s_trk_lvl); s_trk_wait = TRACK_SETTLE; }
    else s_trk_on = 2;                      /* poniżej najniższego progu: koniec skali (dalej stoi) */
}

uint16_t battery_track_stop(void)
{
    uint8_t end = (s_trk_on == 2), lvl = s_trk_lvl, hit = s_trk_hit;
    s_trk_on = 0;
    PWR_CSR1 &= (uint8_t)~PWR_CSR1_PVDE;
    if (!hit) return 3100 + BAT_DIODE_DROP_MV;          /* ani razu poniżej 3,05 V VDD: nasycenie */
    /* najniższy przekroczony próg = ten, z którego ostatnio zeszliśmy (lvl+1); na końcu skali 0 */
    return lvl_to_bat_mv(end ? 0 : (uint8_t)(lvl + 1));
}

uint16_t battery_get_mv(void) { return s_mv; }

/* krzywe liniowe [pełne, puste] i próg słabej baterii wg typu (menu b / DP27):
 * 2× AA alkaliczne ~3,2 V nowe -> ~2,2 V koniec; LiFePO4 ~3,4 V -> ~2,5 V (płaska krzywa).
 * Odczyt PVD nasyca się na ~3,24 V (próg 3,05 V + dioda), więc AA 100 % już od 3,15 V. */
static const uint16_t bat_full[2] = { 3150, 3350 };
static const uint16_t bat_empty[2] = { 2200, 2500 };
static const uint16_t bat_low[2]  = { 2400, BAT_LOW_MV };

uint8_t battery_get_pct(void)
{
    uint8_t t = g_cfg.bat_type ? 1 : 0;
    if (s_mv >= bat_full[t]) return 100;
    if (s_mv <= bat_empty[t]) return 0;
    return (uint8_t)(((uint32_t)(s_mv - bat_empty[t]) * 100u) / (bat_full[t] - bat_empty[t]));
}

uint8_t battery_is_low(void) { return s_mv < bat_low[g_cfg.bat_type ? 1 : 0]; }
