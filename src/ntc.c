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
#include "ntc_table.h"   /* ntc_adc_tab[150] — wyciągnięta ze stocku (@0xCD1C) */

static int16_t  s_temp = 200;   /* 20.0 °C */
static uint16_t s_raw  = 524;   /* ostatnia mediana ADC (10-bit) */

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

    ADC_CR2 = ADC_CR2_NTC;               /* 0x87: bit7 + SMTP1=7 (config stocku) */
    ADC_CR3 = 0;
    ADC_CR1 = ADC_CR1_RES10;             /* 10-bit (jak stock); ADON tylko na czas pomiaru */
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
    ADC_CR1 = ADC_CR1_RES10 | ADC_CR1_ADON | ADC_CR1_START;  /* start, zachowaj RES 10-bit */
    for (t = 0; t < 12000 && !(ADC_SR & ADC_SR_EOC); t++) ;
    return (uint16_t)(((uint16_t)ADC_DRH << 8) | ADC_DRL) & 0x03FF;  /* 10-bit */
}

uint16_t adc_read_channel(uint8_t ch) { return adc_read(ch); }

uint16_t adc_read_vrefint(void) { return adc_read(8); }  /* VREFINT = ADC1_IN8 (datasheet) */

/* Lookup w tablicy stocku (ADC malejąco) — logika jak w oryginale (FUN_00d2ae):
 * indeks = ostatnia pozycja, której próg ADC jest > odczyt; potem indeks->°C liniowo. */
static int16_t lut_to_temp(uint16_t adc)
{
    uint8_t i = 0;
    while (i < NTC_TAB_N && adc < ntc_adc_tab[i]) i++;
    if (i) i--;
    return (int16_t)((int16_t)i * NTC_STEP_X10 + NTC_BASE_X10);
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
    ADC_CR1 = ADC_CR1_RES10 | ADC_CR1_ADON;          /* power-on ADC (tSTAB w czasie stabilizacji dzielnika) */
    ntc_power(1);                                    /* PE7 wysoki: zasil dzielnik NTC */
    { uint16_t t; for (t = 0; t < 4000; t++) nop(); }/* ustabilizuj dzielnik */
    for (i = 0; i < 7; i++) s[i] = adc_read(ADC_CH_NTC);
    ntc_power(0);                                    /* wyłącz zasilanie dzielnika */
    ADC_CR1 = ADC_CR1_RES10;                         /* ADC off (oszczędność) */
    s_raw  = med7(s);
    s_temp = lut_to_temp(s_raw);
}

int16_t ntc_get_temp(void) { return s_temp; }
/* poza zakresem tablicy z dużym zapasem (tab. 132..784) = rozwarcie/zwarcie czujnika */
uint8_t ntc_fault(void) { return (s_raw < 40 || s_raw > 1000) ? 1 : 0; }
