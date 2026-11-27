/* ntc.c — ADC NTC, lookup ADC->temp, mediana z 7 próbek.
 * Tablica skrócona/interpolowana (stock: 150×16b); wartości PLACEHOLDER do kalibracji.
 */
#include "stm8l052.h"
#include "config.h"
#include "ntc.h"

/* Tablica NTC: para (próg ADC malejąco, temp ×10). Interpolacja liniowa między punktami.
 * PLACEHOLDER — do wyznaczenia z rzeczywistego dzielnika NTC. ~24 punkty co ~2.5°C. */
static const int16_t ntc_lut[][2] = {
    {3700,-200},{3550,-150},{3380,-100},{3180,-50},{2960,0},{2720,50},
    {2470,100},{2210,150},{1960,200},{1710,250},{1480,300},{1260,350},
    {1060,400},{885,450},{730,500},{600,550},{490,600},{398,650},
    {322,700},{260,750},{209,800},{168,850},{135,900},{108,950}
};
#define NTC_N (sizeof(ntc_lut)/sizeof(ntc_lut[0]))

static int16_t s_temp = 200;   /* 20.0 °C */

void adc_init(void)
{
    ADC_CR1 |= ADC_CR1_ADON;   /* włącz ADC */
    ADC_CR1 |= ADC_CR1_ADON;   /* 2× (wyjście z power-down) */
}

static uint16_t adc_convert(void)
{
    uint8_t hi, lo;
    ADC_CR1 |= ADC_CR1_ADON;              /* start konwersji */
    while (!(ADC_SR & ADC_SR_EOC)) ;      /* czekaj EOC */
    lo = ADC_DRL; hi = ADC_DRH;
    return (((uint16_t)hi << 8) | lo) & 0x0FFF;
}

uint16_t adc_read_channel(uint8_t ch)     /* kanał zewnętrzny 0-7 */
{
    ADC_SQR1 = 0; ADC_SQR2 = 0; ADC_SQR3 = 0;
    ADC_SQR4 = (uint8_t)(1u << (ch & 7));
    return adc_convert();
}

uint16_t adc_read_vrefint(void)           /* wewnętrzna referencja */
{
    ADC_SQR2 = 0; ADC_SQR3 = 0; ADC_SQR4 = 0;
    ADC_SQR1 = ADC_SQR1_VREFINT;          /* // ? bit VREFINT do weryfikacji RM0031 */
    return adc_convert();
}

static int16_t lut_to_temp(uint16_t adc)
{
    uint8_t i;
    if (adc >= ntc_lut[0][0]) return ntc_lut[0][1];
    for (i = 1; i < NTC_N; i++) {
        if (adc >= ntc_lut[i][0]) {
            int16_t a0 = ntc_lut[i-1][0], a1 = ntc_lut[i][0];
            int16_t t0 = ntc_lut[i-1][1], t1 = ntc_lut[i][1];
            return t0 + (int16_t)(((int32_t)(t1 - t0) * (a0 - (int16_t)adc)) / (a0 - a1));
        }
    }
    return ntc_lut[NTC_N-1][1];
}

static uint16_t med7(uint16_t *a)
{
    uint8_t i, j; uint16_t t;
    for (i = 0; i < 6; i++)
        for (j = i+1; j < 7; j++)
            if (a[j] < a[i]) { t = a[i]; a[i] = a[j]; a[j] = t; }
    return a[3];
}

void ntc_sample(void)
{
    uint16_t s[7]; uint8_t i;
    for (i = 0; i < 7; i++) s[i] = adc_read_channel(ADC_CH_NTC);
    s_temp = lut_to_temp(med7(s));
}

int16_t ntc_get_temp(void) { return s_temp; }
