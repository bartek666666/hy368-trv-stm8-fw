/* probe1f_vref2.c — VREFINT z PRAWIDŁOWYM sample-time (SMTP2 w CR3, kanał wewnętrzny).
 * Czyta VREFINT (SQR1=0xA0) trzykrotnie: CR3=0 (min), CR3=0xE0 (long), CR3=0xE0 po dłuższym settle.
 * EEPROM [10..11]=min [12..13]=long [14..15]=long2
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR SFR(0x50C0)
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
#define FLASH_DUKR SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define EE(i) SFR(0x1000+(i))
static void dly(uint16_t n){ while(n--) __asm__("nop"); }
static void eew(uint8_t i,uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++);}
static uint16_t conv(void){ uint16_t t; ADC_CR1=0x03; for(t=0;t<12000&&!(ADC_SR&0x01);t++); return (uint16_t)(((uint16_t)ADC_DRH<<8)|ADC_DRL)&0x0FFF; }
static uint16_t vref(void){ ADC_SQR2=0;ADC_SQR3=0;ADC_SQR4=0;ADC_TRIGR1=0;ADC_SQR1=0xA0; dly(500); return conv(); }
void main(void){
    uint8_t rc; uint16_t a,b,c;
    __asm__("sim");
    CLK_CKDIVR=0; CLK_PCKENR1=0xFF; CLK_PCKENR2=0xFF;
    FLASH_DUKR=0xAE; FLASH_DUKR=0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++);}
    ADC_CR1=0x01; dly(300);
    ADC_CR2=0;    ADC_CR3=0;    a=vref();        /* min sample */
    ADC_CR2=0x07; ADC_CR3=0xE0; b=vref();        /* long SMTP2 */
    ADC_CR2=0x07; ADC_CR3=0xE0; dly(2000); c=vref(); /* long + extra settle */
    rc=EE(0); eew(0,(uint8_t)(rc+1));
    eew(10,(uint8_t)a); eew(11,(uint8_t)(a>>8));
    eew(12,(uint8_t)b); eew(13,(uint8_t)(b>>8));
    eew(14,(uint8_t)c); eew(15,(uint8_t)(c>>8));
    eew(1,0x5A); eew(2,0xCC);
    for(;;) __asm__("wfi");
}
