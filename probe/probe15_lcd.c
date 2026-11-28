/* probe15_lcd.c — stany KOŃCOWE pinów jak OFW bf51 (PA4=HIGH, PB6=LOW, mostek idle PE1/PE3/PE6=HIGH) + LCD all-on.
 * Sekwencja TM16xx z OFW: 0x03, 0x40, 0xC0+14B, 0x88. PA0 (SWIM) i PA2/PA3 (UART) nietknięte. */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define ODR(p) SFR(p)
#define DDR(p) SFR((p)+2)
#define CR1(p) SFR((p)+3)
#define CR2(p) SFR((p)+4)
#define PA 0x5000
#define PB 0x5005
#define PC 0x500A
#define PD 0x500F
#define PE 0x5014
#define PF 0x5019
#define CS 0x02
#define CLK 0x04
#define DATA 0x08
static void out_lo(uint16_t p,uint8_t m){ ODR(p)&=(uint8_t)~m; DDR(p)|=m; CR1(p)|=m; }
static void out_hi(uint16_t p,uint8_t m){ ODR(p)|=m; DDR(p)|=m; CR1(p)|=m; }
static void in_pu(uint16_t p,uint8_t m){ DDR(p)&=(uint8_t)~m; CR1(p)|=m; }
static void dly(uint16_t n){ while(n--) __asm__("nop"); }
static void shift(uint8_t b){ uint8_t i;
    for(i=0;i<8;i++){ ODR(PD)&=(uint8_t)~CLK; if(b&1)ODR(PD)|=DATA; else ODR(PD)&=(uint8_t)~DATA; dly(20);
        ODR(PD)|=CLK; dly(20); b>>=1; } }
static void send_byte(uint8_t b){ ODR(PD)&=(uint8_t)~CS; dly(20); shift(b); ODR(PD)|=CS; dly(60); }
static void show(uint8_t v){ uint8_t i;
    send_byte(0x40);
    ODR(PD)&=(uint8_t)~CS; dly(20); shift(0xC0); for(i=0;i<14;i++) shift(v); ODR(PD)|=CS; dly(60);
    send_byte(0x88); }
void main(void){
    static const uint8_t pat[4]={0xFF,0x00,0x55,0xAA};
    uint8_t k=0; uint16_t r;
    __asm__("sim"); SFR(0x50C0)=0;                       /* 16 MHz jak OFW */
    /* init GPIO wg tabeli OFW */
    out_lo(PE,0x05|0x80); out_hi(PE,0x0A|0x40);          /* mostek idle jak OFW: PE0,PE2=0 PE1,PE3,PE6=1; PE7=0 */
    in_pu(PF,0x01); in_pu(PD,0x30);                      /* przyciski */
    DDR(PB)&=(uint8_t)~0x80;                             /* PB7 wejście */
    out_lo(PB,0x40);                                     /* PB6 LOW (OFW: de6f HIGH, potem f2f3) */
    out_hi(PA,0x10);                                     /* PA4 HIGH (OFW: de6f LOW, potem f298) */
    out_lo(PC,0x01|0x02|0x10); out_hi(PC,0x08);          /* PC0,1,4 LOW, PC3 HIGH (PC2 stall nietknięty) */
    out_lo(PD,0x01|0x40|0x80);                           /* PD0,6,7 LOW */
    out_lo(PB,0x3F);                                     /* PB0-5 LOW */
    out_lo(PB,0x40);                                     /* PB6 LOW ponownie (po PB0-5) */
    out_lo(PE,0x30);                                     /* PE4,5 LOW */
    out_lo(PA,0x02|0x20|0x40);                           /* PA1,5,6 LOW (PA0=SWIM pomijam) */
    out_hi(PD,CS|CLK|DATA); CR2(PD)|=CS|CLK|DATA;        /* LCD idle HIGH, fast */
    dly(30000);
    send_byte(0x03);
    for(;;){
        show(0xFF); (void)k; (void)pat;
        for(r=0;r<40;r++) dly(30000);                    /* ~1 s */
    }
}
