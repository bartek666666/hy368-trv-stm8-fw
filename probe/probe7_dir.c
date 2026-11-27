/* probe7_dir.c — naprzemiennie CLOSE 2s / OPEN 2s, peak-hold PC2 osobno dla kierunku.
 * Cel: (a) zobaczyć czy silnik się rusza i w którą stronę (jeśli maxed, CLOSE cofnie),
 *      (b) złapać stall (PC2) przy napieraniu na kraniec w którymś kierunku.
 * EEPROM: [2]faza(1=CLOSE,2=OPEN) [10..11]peak PC2 w CLOSE [16..17]peak PC2 w OPEN [14]ostatni PC2
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR SFR(0x50C0)
#define E_ODR SFR(0x5014)
#define E_DDR SFR(0x5016)
#define E_CR1 SFR(0x5017)
#define C_IDR SFR(0x500B)
#define C_DDR SFR(0x500C)
#define C_CR1 SFR(0x500D)
#define FLASH_DUKR SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define EE(i) SFR(0x1000+(i))
#define IN_MASK 0x0F
#define OPEN_P 0x03
#define CLOSE_P 0x0C
#define EN_P 0x40
#define PC2 0x04
static void eew(uint8_t i,uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++);}
static uint16_t run(uint8_t pat){      /* napędza ~2s, zwraca licznik PC2=1 */
    uint32_t n; uint16_t hi=0;
    E_ODR=(uint8_t)((E_ODR&~IN_MASK)|pat)|EN_P;
    for(n=0;n<2500000UL;n++) if(C_IDR&PC2){ if(hi<60000)hi++; }
    E_ODR&=(uint8_t)~(IN_MASK|EN_P);   /* coast */
    return hi;
}
static void peak(uint8_t base,uint16_t v){
    uint16_t p=(uint16_t)(((uint16_t)EE(base+1)<<8)|EE(base));
    if(v>p){ eew(base,(uint8_t)v); eew(base+1,(uint8_t)(v>>8)); }
}
static void pause(void){ uint16_t t; for(t=0;t<30000;t++) __asm__("nop"); }
void main(void){
    __asm__("sim");
    CLK_CKDIVR=0;
    E_DDR|=(IN_MASK|EN_P); E_CR1|=(IN_MASK|EN_P); E_ODR&=(uint8_t)~(IN_MASK|EN_P);
    C_DDR&=(uint8_t)~PC2; C_CR1&=(uint8_t)~PC2;
    FLASH_DUKR=0xAE; FLASH_DUKR=0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++);}
    for(;;){
        uint16_t h;
        eew(2,1); h=run(CLOSE_P); peak(10,h); eew(14,(uint8_t)(C_IDR&PC2?1:0)); pause();
        eew(2,2); h=run(OPEN_P);  peak(16,h); eew(14,(uint8_t)(C_IDR&PC2?1:0)); pause();
    }
}
