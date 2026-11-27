/* probe8_stockadc.c — ch3 (NTC) z DOKŁADNĄ konfiguracją ADC stocku, PE7=1.
 * Stock (klaster e920): CR1=(..|0x20)|ADON, CR2=(..|0x80)|SMTP1=7 => CR1=0x21, CR2=0x87.
 * Cel: czy surowa wartość wpada w zakres tablicy 132-784 (=> ta sama skala, port wprost).
 * EEPROM [10..15] = 3 odczyty ch3.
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
#define FLASH_DUKR SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define EE(i) SFR(0x1000+(i))
#define PE7 0x80
static void dly(uint16_t n){ while(n--) __asm__("nop"); }
static void eew(uint8_t i,uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++);}
static uint16_t rd3(void){ uint16_t t;
    ADC_SQR1=0x80; ADC_SQR2=0; ADC_SQR3=0; ADC_SQR4=0x08;  /* DMAOFF + ch3 */
    dly(3000);
    ADC_CR1=0x21|0x02;                                     /* RES+ADON+START (stock CR1=0x21) */
    for(t=0;t<12000&&!(ADC_SR&0x01);t++);
    return (uint16_t)(((uint16_t)ADC_DRH<<8)|ADC_DRL)&0x0FFF; }
void main(void){ uint8_t rc; uint16_t a;
    __asm__("sim"); CLK_CKDIVR=0; CLK_PCKENR1=0xFF; CLK_PCKENR2=0xFF;
    E_DDR|=PE7; E_CR1|=PE7; E_ODR|=PE7;                     /* PE7=1 zasil NTC */
    FLASH_DUKR=0xAE; FLASH_DUKR=0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++);}
    ADC_CR1=0x21; ADC_CR2=0x87; ADC_CR3=0x00; dly(2000);   /* config stocku */
    rc=EE(0); eew(0,(uint8_t)(rc+1));
    a=rd3(); eew(10,(uint8_t)a); eew(11,(uint8_t)(a>>8));
    a=rd3(); eew(12,(uint8_t)a); eew(13,(uint8_t)(a>>8));
    a=rd3(); eew(14,(uint8_t)a); eew(15,(uint8_t)(a>>8));
    eew(1,0x5A); eew(2,0xCC); for(;;) __asm__("wfi"); }
