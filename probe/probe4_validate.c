/* probe4_validate.c — walidacja ustaleń RE na HW:
 *  - VREFINT (ch8) z MAX sample-time: 3 odczyty, muszą być STABILNE (~1716 @VDD2.92 = 1.224V)
 *  - NTC (ch3) z PE7=1 (dzielnik zasilony): 3 odczyty — sensowna wartość
 *  - NTC (ch3) z PE7=0 (niezasilony): kontrola — powinno się różnić (pływać)
 * EEPROM: [0]rc [1]5A [2]CC  [10..15]=VREFINT ch8 x3  [16..21]=ch3 PE7=1 x3  [22..23]=ch3 PE7=0
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR SFR(0x50C0)
#define CLK_PCKENR1 SFR(0x50C3)
#define CLK_PCKENR2 SFR(0x50C4)
#define E_ODR SFR(0x5014)
#define E_DDR SFR(0x5016)
#define E_CR1 SFR(0x5017)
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
#define PE7 0x80
static void dly(uint16_t n){ while(n--) __asm__("nop"); }
static void eew(uint8_t i,uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++);}
static uint16_t rd(uint8_t ch){
    uint16_t t;
    ADC_SQR1=0x80; ADC_SQR2=0; ADC_SQR3=0; ADC_SQR4=0; ADC_TRIGR1=0;
    if(ch<8) ADC_SQR4=(uint8_t)(1u<<ch);
    else if(ch<16) ADC_SQR3=(uint8_t)(1u<<(ch-8));
    else if(ch<24) ADC_SQR2=(uint8_t)(1u<<(ch-16));
    else ADC_SQR1=0x80|(uint8_t)(1u<<(ch-24));
    dly(2000);
    ADC_CR1=0x03; for(t=0;t<12000&&!(ADC_SR&0x01);t++);
    return (uint16_t)(((uint16_t)ADC_DRH<<8)|ADC_DRL)&0x0FFF;
}
void main(void){
    uint8_t rc; uint16_t a;
    __asm__("sim");
    CLK_CKDIVR=0; CLK_PCKENR1=0xFF; CLK_PCKENR2=0xFF;
    E_DDR|=PE7; E_CR1|=PE7; E_ODR&=(uint8_t)~PE7;   /* PE7 wyjście, niski */
    FLASH_DUKR=0xAE; FLASH_DUKR=0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++);}
    ADC_CR1=0x01; ADC_CR2=0x07; ADC_CR3=0xE0; dly(400);

    rc=EE(0); eew(0,(uint8_t)(rc+1));
    /* VREFINT ch8 x3 */
    a=rd(8);  eew(10,(uint8_t)a); eew(11,(uint8_t)(a>>8));
    a=rd(8);  eew(12,(uint8_t)a); eew(13,(uint8_t)(a>>8));
    a=rd(8);  eew(14,(uint8_t)a); eew(15,(uint8_t)(a>>8));
    /* NTC ch3 z PE7=1 */
    E_ODR|=PE7; dly(6000);
    a=rd(3);  eew(16,(uint8_t)a); eew(17,(uint8_t)(a>>8));
    a=rd(3);  eew(18,(uint8_t)a); eew(19,(uint8_t)(a>>8));
    a=rd(3);  eew(20,(uint8_t)a); eew(21,(uint8_t)(a>>8));
    /* NTC ch3 z PE7=0 (kontrola) */
    E_ODR&=(uint8_t)~PE7; dly(6000);
    a=rd(3);  eew(22,(uint8_t)a); eew(23,(uint8_t)(a>>8));
    eew(1,0x5A); eew(2,0xCC);
    for(;;) __asm__("wfi");
}
