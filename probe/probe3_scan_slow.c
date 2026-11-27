/* probe3_scan_slow.c — skan 28 kan. ADC z MAKSYMALNYM sample-time (jak stock: SMTP1=7, SMTP2=7).
 * Unieważnia zaszumione skany min-sample (przesłuch). Teraz ch8=VREFINT powinien być STABILNY
 * ~1716 (1,224V @2,92V), a NTC = kanał, który drgnie przy grzaniu (stock używa ch3!).
 * EEPROM: [0]rc [1]0x5A [2]done=CC [5..60]=28 kan ×2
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
static uint8_t buf[56];
static void dly(uint16_t n){ while(n--) __asm__("nop"); }
static void eew(uint8_t i,uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++);}
static uint16_t rd(uint8_t ch){
    uint16_t t;
    ADC_SQR1=0x80; ADC_SQR2=0; ADC_SQR3=0; ADC_SQR4=0; ADC_TRIGR1=0;
    if(ch<8) ADC_SQR4=(uint8_t)(1u<<ch);
    else if(ch<16) ADC_SQR3=(uint8_t)(1u<<(ch-8));
    else if(ch<24) ADC_SQR2=(uint8_t)(1u<<(ch-16));
    else ADC_SQR1=0x80|(uint8_t)(1u<<(ch-24));
    dly(2000);                       /* długi settle między kanałami (rozładuj przesłuch) */
    ADC_CR1=0x03; for(t=0;t<12000&&!(ADC_SR&0x01);t++);
    return (uint16_t)(((uint16_t)ADC_DRH<<8)|ADC_DRL)&0x0FFF;
}
void main(void){
    uint8_t rc,ch;
    __asm__("sim");
    CLK_CKDIVR=0; CLK_PCKENR1=0xFF; CLK_PCKENR2=0xFF;
    FLASH_DUKR=0xAE; FLASH_DUKR=0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++);}
    ADC_CR1=0x01; ADC_CR2=0x07; ADC_CR3=0xE0;   /* SMTP1=7, SMTP2=7 (MAX) */
    dly(400);
    for(ch=0;ch<28;ch++){ uint16_t v=rd(ch); buf[ch*2]=(uint8_t)v; buf[ch*2+1]=(uint8_t)(v>>8); }
    rc=EE(0); eew(0,(uint8_t)(rc+1));
    for(ch=0;ch<56;ch++) eew((uint8_t)(5+ch),buf[ch]);
    eew(1,0x5A); eew(2,0xCC);
    for(;;) __asm__("wfi");
}
