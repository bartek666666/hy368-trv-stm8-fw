/* probe13_front.c — jak probe12 + PA4=LOW (enable płytki czołowej?), PB6=HIGH, PC3=HIGH, przyciski PF0/PD4/PD5
 * input+pull-up (aktywne NISKIM), LCD pełna sekwencja TM16xx: 0x03,0x40,0xC0+14xFF,0x8F.
 * EEPROM: [10]=IDR_F [11]=IDR_D [12..14]=latch "widziano 0" PF0/PD4/PD5 [15]=licznik
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR SFR(0x50C0)
#define B_ODR SFR(0x5005)
#define B_DDR SFR(0x5007)
#define B_CR1 SFR(0x5008)
#define C_ODR SFR(0x500A)
#define C_DDR SFR(0x500C)
#define C_CR1 SFR(0x500D)
#define D_ODR SFR(0x500F)
#define D_IDR SFR(0x5010)
#define D_DDR SFR(0x5011)
#define D_CR1 SFR(0x5012)
#define D_CR2 SFR(0x5013)
#define F_IDR SFR(0x501A)
#define F_DDR SFR(0x501B)
#define F_CR1 SFR(0x501C)
#define FLASH_DUKR SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define EE(i) SFR(0x1000+(i))
#define CS 0x02
#define CLK 0x04
#define DATA 0x08
#define M (CS|CLK|DATA)
static void dly(uint16_t n){ while(n--) __asm__("nop"); }
static void eew(uint8_t i,uint8_t v){ uint16_t t; if(EE(i)==v) return; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++);}
static void shift(uint8_t b){ uint8_t i;
    for(i=0;i<8;i++){ D_ODR&=(uint8_t)~CLK; if(b&1)D_ODR|=DATA; else D_ODR&=(uint8_t)~DATA; dly(20);
        D_ODR|=CLK; dly(20); b>>=1; } }
static void send_byte(uint8_t b){ D_ODR&=(uint8_t)~CS; dly(20); shift(b); D_ODR|=CS; dly(60); }
static void send_frame(uint8_t cmd,const uint8_t*buf,uint8_t n){ uint8_t i;
    D_ODR&=(uint8_t)~CS; dly(20); shift(cmd); for(i=0;i<n;i++) shift(buf[i]); D_ODR|=CS; dly(60); }
void main(void){
    uint8_t buf[14],i,lf=0,l4=0,l5=0,cnt=0;
    __asm__("sim"); CLK_CKDIVR=0;
    SFR(0x5002)|=0x10; SFR(0x5003)|=0x10; SFR(0x5000)&=(uint8_t)~0x10;  /* PA4 LOW (jak stock) */
    B_DDR|=0x40; B_CR1|=0x40; B_ODR|=0x40;          /* PB6 HIGH */
    C_DDR|=0x08; C_CR1|=0x08; C_ODR|=0x08;          /* PC3 HIGH */
    F_DDR&=(uint8_t)~0x01; F_CR1|=0x01;             /* PF0 in pull-up */
    D_DDR&=(uint8_t)~0x30; D_CR1|=0x30;             /* PD4,PD5 in pull-up */
    D_DDR|=M; D_CR1|=M; D_CR2|=M; D_ODR|=M;         /* LCD piny */
    FLASH_DUKR=0xAE; FLASH_DUKR=0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++);}
    dly(30000);
    send_byte(0x03); dly(8000);
    for(i=0;i<14;i++) buf[i]=0xFF;
    for(;;){
        send_byte(0x40); send_frame(0xC0,buf,14); send_byte(0x8F);
        { uint8_t f=F_IDR, d=D_IDR;
          if(!(f&0x01)) lf=1; if(!(d&0x10)) l4=1; if(!(d&0x20)) l5=1;
          eew(10,f); eew(11,d); eew(12,lf); eew(13,l4); eew(14,l5); eew(15,++cnt); }
        dly(30000);
    }
}
