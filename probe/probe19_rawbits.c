/* probe19_rawbits.c — bity obrazu NIEużywane przez OFW: n=0..6 bit0 siatki n, n=7 wszystkie nieparzyste bajty.
 * + następny, − poprzedni; numer na dużych cyfrach.
 * Ikona n: bajt logiczny 0x249 + n/7, bit n%7. */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define ODR(p) SFR(p)
#define DDR(p) SFR((p)+2)
#define CR1(p) SFR((p)+3)
#define CR2(p) SFR((p)+4)
#define PA 0x5000
#define PD 0x500F
#define CS 0x02
#define CLK 0x04
#define DATA 0x08
static const uint8_t font[10]={0x7E,0x30,0x6D,0x79,0x33,0x5B,0x5F,0x70,0x7F,0x7B};
/* mapa: logiczny bajt i (0x246+i), bit k -> (siatka<<3)|bit ; siatka g = bajt obrazu 2g; 0xFF = brak */
static const uint8_t map[7][7]={
 /*0x246 cyfra1*/ {5<<3|5, 1<<3|5, 4<<3|5, 6<<3|5, 3<<3|5, 2<<3|5, 0<<3|5},
 /*0x247 cyfra2*/ {5<<3|6, 1<<3|6, 3<<3|6, 6<<3|6, 4<<3|6, 2<<3|6, 0<<3|6},
 /*0x248 cyfra3*/ {5<<3|4, 1<<3|4, 3<<3|4, 5<<3|1, 4<<3|4, 2<<3|4, 0<<3|4},
 /*0x249*/        {0<<3|1, 1<<3|1, 2<<3|1, 3<<3|1, 4<<3|1, 6<<3|4, 6<<3|1},
 /*0x24A*/        {0<<3|2, 1<<3|2, 2<<3|2, 3<<3|2, 4<<3|2, 5<<3|2, 6<<3|2},
 /*0x24B*/        {0<<3|3, 1<<3|3, 2<<3|3, 3<<3|3, 4<<3|3, 5<<3|3, 6<<3|3},
 /*0x24C*/        {0<<3|7, 1<<3|7, 2<<3|7, 3<<3|7, 4<<3|7, 5<<3|7, 6<<3|7},
};
static uint8_t L[7], img[14];
static void compose(void){ uint8_t i,k,e;
    for(i=0;i<14;i++) img[i]=0;
    for(i=0;i<7;i++) for(k=0;k<7;k++) if(L[i]&(1<<k)){ e=map[i][k]; img[(e>>3)*2]|=(uint8_t)(1<<(e&7)); } }
static void dly(uint16_t n){ while(n--) __asm__("nop"); }
static void shift(uint8_t b){ uint8_t i;
    for(i=0;i<8;i++){ ODR(PD)&=(uint8_t)~CLK; if(b&1)ODR(PD)|=DATA; else ODR(PD)&=(uint8_t)~DATA; dly(20);
        ODR(PD)|=CLK; dly(20); b>>=1; } }
static void cmd(uint8_t b){ ODR(PD)&=(uint8_t)~CS; dly(20); shift(b); ODR(PD)|=CS; dly(60); }
static void flush(void){ uint8_t i; compose(); cmd(0x40);
    ODR(PD)&=(uint8_t)~CS; dly(20); shift(0xC0); for(i=0;i<14;i++) shift(img[i]); ODR(PD)|=CS; dly(60);
    cmd(0x8F); }
static void show(int8_t n){ uint8_t i;
    for(i=0;i<7;i++) L[i]=0;
    if(n<0){ L[0]=font[1]; L[1]=font[2]; L[2]=font[3]; compose(); }
    else { L[0]=font[n/10]; L[1]=font[n%10]; compose();
           if(n<7) img[n*2]|=0x01; else for(i=1;i<14;i+=2) img[i]=0xFF; }
    cmd(0x40); ODR(PD)&=(uint8_t)~CS; dly(20); shift(0xC0); for(i=0;i<14;i++) shift(img[i]); ODR(PD)|=CS; dly(60);
    cmd(0x8F); }
void main(void){ int8_t n=-1; uint8_t prev=0x30, stab=0x30, cnt=0, cur;
    __asm__("sim"); SFR(0x50C0)=0;
    ODR(PA)|=0x10; DDR(PA)|=0x10; CR1(PA)|=0x10;                 /* PA4 = enable LCD */
    ODR(PD)|=CS|CLK|DATA; DDR(PD)|=CS|CLK|DATA; CR1(PD)|=CS|CLK|DATA; CR2(PD)|=CS|CLK|DATA;
    DDR(PD)&=(uint8_t)~0x30; CR1(PD)|=0x30; CR2(PD)&=(uint8_t)~0x30; /* PD4=+, PD5=- pull-up */
    dly(30000); cmd(0x03); show(n);
    for(;;){
        cur=(uint8_t)(SFR(0x5010)&0x30);                          /* IDR D: 1=puszczony */
        if(cur==prev){ if(cnt<4) cnt++; } else { cnt=0; prev=cur; }
        if(cnt==4 && cur!=stab){
            uint8_t pressed=(uint8_t)(stab & (uint8_t)~cur);      /* 1->0 = wciśnięcie */
            if((pressed&0x10) && n<7){ n++; show(n); }
            if((pressed&0x20) && n>-1){ n--; show(n); }
            stab=cur;
        }
        dly(30000);
    }
}
