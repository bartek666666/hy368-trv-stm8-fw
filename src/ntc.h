/* ntc.h — pomiar temperatury NTC przez ADC + lookup + mediana. */
#ifndef NTC_H
#define NTC_H
#include <stdint.h>

void     adc_init(void);                /* + konfig PE7 (zasilanie dzielnika NTC) */
uint16_t adc_read_channel(uint8_t ch);  /* dowolny kanał 0-27 (DMAOFF+START+max SMTP) */
uint16_t adc_read_vrefint(void);        /* VREFINT = ADC1_IN8 = kanał 8 (datasheet) */
void     ntc_sample(void);              /* próbka + mediana 7 */
int16_t  ntc_get_temp(void);            /* temperatura ×10 [°C] */
uint8_t  ntc_fault(void);               /* 1 = czujnik rozwarty/zwarty (E2) */

#endif
