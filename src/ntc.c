/* ntc.c — ADC NTC + lookup ADC->temp + mediana 7.
 * Sekwencja ADC z RE stocku (FUN_00d2ae, 2026-11-27, weryfikacja sprzętowa):
 *  - kanał NTC = ADC ch3 (ADC_CH_NTC), dzielnik zasilany z PE7 TYLKO na czas pomiaru
 *  - DMAOFF (SQR1|0x80), START = CR1|0x02 (NIE 2×ADON — to był błąd stylu STM8S!)
 *  - MAX sample-time (CR2 SMTP1=7, CR3 SMTP2=7) — NTC wysokoimpedancyjny, inaczej przesłuch
 * LUT nadal placeholder — do kalibracji termometrem wzorcowym (z PE7 i max SMTP!).
 */
#include "stm8l052.h"
#include "config.h"
#include "ntc.h"

/* Tablica NTC: para (próg ADC malejąco, temp ×10). PLACEHOLDER do kalibracji. */
static const int16_t ntc_lut[][2] = {
    {3700,-200},{3550,-150},{3380,-100},{3180,-50},{2960,0},{2720,50},
    {2470,100},{2210,150},{1960,200},{1710,250},{1480,300},{1260,350},
    {1060,400},{885,450},{730,500},{600,550},{490,600},{398,650},
    {322,700},{260,750},{209,800},{168,850},{135,900},{108,950}
};
#define NTC_N (sizeof(ntc_lut)/sizeof(ntc_lut[0]))

static int16_t s_temp = 200;   /* 20.0 °C */

static void ntc_power(uint8_t on)
{
    if (on) P_ODR(NTC_PWR_PORT) |= NTC_PWR_PIN;
    else    P_ODR(NTC_PWR_PORT) &= ~NTC_PWR_PIN;
}

void adc_init(void)
{
    /* PE7 wyjście push-pull, stan niski (dzielnik NTC domyślnie bez zasilania) */
    P_DDR(NTC_PWR_PORT) |= NTC_PWR_PIN;
    P_CR1(NTC_PWR_PORT) |= NTC_PWR_PIN;
    P_ODR(NTC_PWR_PORT) &= ~NTC_PWR_PIN;

    ADC_CR2 = ADC_SMTP1_MAX;   /* SMTP1=7 — kanały zwykłe (NTC ch3) */
    ADC_CR3 = ADC_SMTP2_MAX;   /* SMTP2=7 — kanały wewnętrzne (VREFINT ch8) */
    ADC_CR1 = ADC_CR1_ADON;    /* power-on */
    { uint16_t t; for (t = 0; t < 400; t++) nop(); }   /* tSTAB */
}

/* Odczyt dowolnego kanału ADC (0-27). DMAOFF + START + poll EOC. */
static uint16_t adc_read(uint8_t ch)
{
    uint16_t t;
    ADC_SQR1 = 0x80;                       /* DMAOFF, kanały 24-27 wyczyszczone */
    ADC_SQR2 = 0; ADC_SQR3 = 0; ADC_SQR4 = 0; ADC_TRIGR1 = 0;
    if (ch < 8)        ADC_SQR4 = (uint8_t)(1u << ch);
    else if (ch < 16)  ADC_SQR3 = (uint8_t)(1u << (ch - 8));
    else if (ch < 24)  ADC_SQR2 = (uint8_t)(1u << (ch - 16));
    else               ADC_SQR1 = 0x80 | (uint8_t)(1u << (ch - 24));
    for (t = 0; t < 2000; t++) nop();      /* settle (rozładuj przesłuch poprz. kanału) */
    ADC_CR1 = ADC_CR1_ADON | ADC_CR1_START;/* 0x03: start konwersji */
    for (t = 0; t < 12000 && !(ADC_SR & ADC_SR_EOC); t++) ;
    return (uint16_t)(((uint16_t)ADC_DRH << 8) | ADC_DRL) & 0x0FFF;
}

uint16_t adc_read_channel(uint8_t ch) { return adc_read(ch); }

uint16_t adc_read_vrefint(void) { return adc_read(8); }  /* VREFINT = ADC1_IN8 (datasheet) */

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
    ntc_power(1);                                    /* PE7 wysoki: zasil dzielnik NTC */
    { uint16_t t; for (t = 0; t < 4000; t++) nop(); }/* ustabilizuj dzielnik */
    for (i = 0; i < 7; i++) s[i] = adc_read(ADC_CH_NTC);
    ntc_power(0);                                    /* wyłącz zasilanie dzielnika */
    s_temp = lut_to_temp(med7(s));
}

int16_t ntc_get_temp(void) { return s_temp; }
