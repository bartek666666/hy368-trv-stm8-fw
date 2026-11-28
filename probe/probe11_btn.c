/* probe11_btn.c — walidacja przycisków: PF0, PD4, PD5 (cyfrowe, z RE stocku).
 * Czyta IDR, zatrzask "widziano stan wysoki" per pin. EEPROM:
 *  [10]=PF0 teraz [11]=PD4 teraz [12]=PD5 teraz
 *  [13]=PF0 latch [14]=PD4 latch [15]=PD5 latch  (1 = był wysoki = wciśnięty)
 *  [16]=bieżący surowy IDR F, [17]=IDR D
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR SFR(0x50C0)
#define F_IDR SFR(0x501A)
#define F_DDR SFR(0x501B)
#define F_CR1 SFR(0x501C)
#define D_IDR SFR(0x5010)
#define D_DDR SFR(0x5011)
#define D_CR1 SFR(0x5012)
#define FLASH_DUKR SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define EE(i) SFR(0x1000+(i))
static void eew(uint8_t i,uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++);}
void main(void){
    uint8_t lf=0,ld4=0,ld5=0;
    __asm__("sim"); CLK_CKDIVR=0;
    F_DDR&=(uint8_t)~0x01;                 /* PF0 wejście */
    D_DDR&=(uint8_t)~0x30;                 /* PD4,PD5 wejścia (nie ruszaj PD1/2/3 LCD) */
    FLASH_DUKR=0xAE; FLASH_DUKR=0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++);}
    for(;;){
        uint8_t pf0=(F_IDR&0x01)?1:0, pd4=(D_IDR&0x10)?1:0, pd5=(D_IDR&0x20)?1:0;
        if(pf0) lf=1; if(pd4) ld4=1; if(pd5) ld5=1;
        eew(10,pf0); eew(11,pd4); eew(12,pd5);
        eew(13,lf); eew(14,ld4); eew(15,ld5);
        eew(16,F_IDR); eew(17,D_IDR);
        { uint16_t t; for(t=0;t<15000;t++) __asm__("nop"); }
    }
}
