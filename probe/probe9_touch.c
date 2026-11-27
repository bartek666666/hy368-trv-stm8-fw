/* probe9_touch.c — charakteryzacja touch (RC przez Routing Interface), replikuje stock.
 * Loop: unlock RI(0x5159=0xCA,0x53) -> routing -> pomiar czasu ładowania elektrod -> relock.
 * Pomiar bit6/bit5 wiernie wg stocku (ee39/eade), bit2/bit1 generycznie.
 * EEPROM: [0]rc [2]win [10..11]cnt_bit6 [12..13]cnt_bit5 [14..15]cnt_bit2 [16..17]cnt_bit1
 * UŻYCIE: dotykaj kolejno padów (+, -, domek) i obserwuj, który licznik rośnie (palec->dłużej).
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR  SFR(0x50C0)
#define CLK_PCKENR1 SFR(0x50C3)
#define CLK_PCKENR2 SFR(0x50C4)
#define CLK_PCKENR3 SFR(0x50D0)
#define RI(x) SFR(0x5100+(x))      /* RI reg przy offsecie x od 0x5100 */
#define R514C SFR(0x514C)
#define R5159 SFR(0x5159)
#define FLASH_DUKR SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define EE(i) SFR(0x1000+(i))
static void eew(uint8_t i,uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++);}

static void ri_unlock(void){ R5159=0xCA; R5159=0x53; }

static void setup(void){
    ri_unlock();
    SFR(0x5140)=0; SFR(0x5141)=0; SFR(0x5142)=0;
    SFR(0x5144)=0x01; SFR(0x5145)=0x21; SFR(0x5146)=0;
    SFR(0x5150)=0; SFR(0x5151)=0xFF; SFR(0x5152)=0x7F;
    SFR(0x516C)=0; SFR(0x516D)=0;
    SFR(0x5148)=0; SFR(0x5149)=0; SFR(0x514A)=0;
    SFR(0x5154)=0xFF; SFR(0x5155)=0xFF;
    SFR(0x515C)=0; SFR(0x515D)=0; SFR(0x515E)=0; SFR(0x515F)=0;
    SFR(0x5164)=0; SFR(0x5165)=0; SFR(0x5166)=0;
}
static uint16_t meas_bit6(void){ uint16_t x=0;          /* ee39 */
    if(!(R514C&0x40)){ R514C=0x80; while(!(R514C&0x40)){ if(x==0xFFFF)break; x++; } } return x; }
static uint16_t meas_bit5(void){ uint16_t x=0;          /* eade */
    R5159=0xCA; R5159=0x53; R514C&=0x5F; while(!(R514C&0x20)){ if(x==0xFFFF)break; x++; } return x; }
static uint16_t meas_gen(uint8_t mask){ uint16_t x=0;    /* bit2/bit1 generycznie */
    R514C=0; while(!(R514C&mask)){ if(x==0xFFFF)break; x++; } return x; }

void main(void){
    uint8_t rc,win=0;
    __asm__("sim");
    CLK_CKDIVR=0; CLK_PCKENR1=0xFF; CLK_PCKENR2=0xFF; CLK_PCKENR3=0xFF;
    FLASH_DUKR=0xAE; FLASH_DUKR=0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++);}
    rc=EE(0); eew(0,(uint8_t)(rc+1));
    for(;;){
        uint16_t c6,c5,c2,c1;
        setup();
        c6=meas_bit6(); c5=meas_bit5(); c2=meas_gen(0x04); c1=meas_gen(0x02);
        R5159=0xFF;                      /* relock RI */
        eew(10,(uint8_t)c6); eew(11,(uint8_t)(c6>>8));
        eew(12,(uint8_t)c5); eew(13,(uint8_t)(c5>>8));
        eew(14,(uint8_t)c2); eew(15,(uint8_t)(c2>>8));
        eew(16,(uint8_t)c1); eew(17,(uint8_t)(c1>>8));
        eew(2,++win);
        { uint16_t t; for(t=0;t<20000;t++) __asm__("nop"); }
    }
}
