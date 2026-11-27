/* ntc.h — pomiar temperatury NTC przez ADC + lookup + mediana. */
#ifndef NTC_H
#define NTC_H
#include <stdint.h>

void     adc_init(void);
uint16_t adc_read_channel(uint8_t ch);  /* kanał zewnętrzny 0-7 (SQR4) */
uint16_t adc_read_vrefint(void);        /* wewnętrzna referencja (SQR1) */
void     ntc_sample(void);              /* próbka + mediana 7 */
int16_t  ntc_get_temp(void);            /* temperatura ×10 [°C] */

#endif
