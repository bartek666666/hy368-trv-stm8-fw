/* probe10c_lcd.c — LCD all-on, pełna sekwencja TM16xx ze stocku: 0x03,0x40,0xC0+14B,0x8F (display ON). */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR SFR(0x50C0)
#define D_ODR SFR(0x500F)
#define D_DDR SFR(0x5011)
#define D_CR1 SFR(0x5012)
#define D_CR2 SFR(0x5013)
#define CS 0x02
#define CLK 0x04
#define DATA 0x08
#define M (CS|CLK|DATA)
static void dly(uint16_t n){ while(n--) __asm__("nop"); }
static void shift(uint8_t b){ uint8_t i;
    for(i=0;i<8;i++){ D_ODR&=(uint8_t)~CLK; if(b&1)D_ODR|=DATA; else D_ODR&=(uint8_t)~DATA; dly(20);
        D_ODR|=CLK; dly(20); b>>=1; } }
static void send_byte(uint8_t b){ D_ODR&=(uint8_t)~CS; dly(20); shift(b); D_ODR|=CS; dly(60); }
static void send_frame(uint8_t cmd,const uint8_t*buf,uint8_t n){ uint8_t i;
    D_ODR&=(uint8_t)~CS; dly(20); shift(cmd); for(i=0;i<n;i++) shift(buf[i]); D_ODR|=CS; dly(60); }
void main(void){
    uint8_t buf[14]; uint8_t i;
    __asm__("sim"); CLK_CKDIVR=0;
    D_DDR|=M; D_CR1|=M; D_CR2|=M;                 /* output, push-pull, fast */
    D_ODR|=M;                                     /* idle wszystkie wysokie (jak de6f 0xE0) */
    dly(2000);
    send_byte(0x03); dly(8000);
    send_byte(0x40); dly(30000);                  /* stabilizacja bias/charge-pump */
    for(i=0;i<14;i++) buf[i]=0xFF;
    for(;;){ send_byte(0x40); send_frame(0xC0,buf,14); send_byte(0x8F); { uint16_t t; for(t=0;t<50000;t++) __asm__("nop"); } }
}
