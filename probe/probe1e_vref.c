/* probe1e_vref.c — test VREFINT wg stocku: SQR1 |= 0x20 (bit VREFINT), DMAOFF=0x80.
 * Czyta: VREFINT (SQR1=0xA0), NTC ch6 (SQR4=0x40) z dłuższym sample-time, ch6 min-sample.
 * EEPROM: [0]reset_cnt [1]0x5A [2]done=0xCC
 *  [10..11] VREFINT  [12..13] ch6 long-SMTP  [14..15] ch6 min-SMTP
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR  SFR(0x50C0)
#define CLK_PCKENR1 SFR(0x50C3)
#define CLK_PCKENR2 SFR(0x50C4)
#define ADC_CR1 SFR(0x5340)
#define ADC_CR2 SFR(0x5341)
#define ADC_CR3 SFR(0x5342)
#define ADC_SR  SFR(0x5343)
#define ADC_DRH SFR(0x5344)
#define ADC_DRL SFR(0x5345)
#define ADC_SQR1 SFR(0x534A)
#define ADC_SQR2 SFR(0x534B)
#define ADC_SQR3 SFR(0x534C)
#define ADC_SQR4 SFR(0x534D)
#define ADC_TRIGR1 SFR(0x534E)
#define FLASH_DUKR  SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define EE(i) SFR(0x1000 + (i))

static void dly(uint16_t n){ while(n--) __asm__("nop"); }
static void eew(uint8_t i,uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000 && !(FLASH_IAPSR&0x04);t++); }

static uint16_t conv(void){
    uint16_t t; ADC_CR1 = 0x03; for(t=0;t<9000 && !(ADC_SR&0x01);t++);
    return (uint16_t)(((uint16_t)ADC_DRH<<8)|ADC_DRL)&0x0FFF;
}

void main(void){
    uint8_t rc; uint16_t vref, ntc_long, ntc_min;
    __asm__("sim");
    CLK_CKDIVR=0; CLK_PCKENR1=0xFF; CLK_PCKENR2=0xFF;
    FLASH_DUKR=0xAE; FLASH_DUKR=0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++);}

    ADC_CR1=0x01; dly(300);

    /* VREFINT: SQR1 = DMAOFF(0x80) | VREFINT(0x20) */
    ADC_CR2=0; ADC_CR3=0;
    ADC_SQR2=0; ADC_SQR3=0; ADC_SQR4=0; ADC_TRIGR1=0; ADC_SQR1=0xA0;
    dly(400); vref=conv();

    /* NTC ch6, dłuższy sample-time (CR2/CR3 max-ish) */
    ADC_CR2=0x07; ADC_CR3=0xE0;
    ADC_SQR1=0x80; ADC_SQR2=0; ADC_SQR3=0; ADC_SQR4=0x40; ADC_TRIGR1=0;
    dly(400); ntc_long=conv();

    /* NTC ch6, min sample-time (dla porównania) */
    ADC_CR2=0; ADC_CR3=0;
    ADC_SQR1=0x80; ADC_SQR4=0x40;
    dly(60); ntc_min=conv();

    rc=EE(0); eew(0,(uint8_t)(rc+1));
    eew(10,(uint8_t)vref); eew(11,(uint8_t)(vref>>8));
    eew(12,(uint8_t)ntc_long); eew(13,(uint8_t)(ntc_long>>8));
    eew(14,(uint8_t)ntc_min); eew(15,(uint8_t)(ntc_min>>8));
    eew(1,0x5A); eew(2,0xCC);
    for(;;) __asm__("wfi");
}
