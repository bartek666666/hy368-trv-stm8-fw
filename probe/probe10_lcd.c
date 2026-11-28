/* probe10_lcd.c — test drivera LCD HT1621-like (protokół ze stocku).
 * Piny GPIOD: CS=PD1(0x02), CLK=PD2(0x04), DATA=PD3(0x08). LSB-first, latch na CLK rising.
 * Init: send_byte(0x03), send_byte(0x40). Update: send_frame(0xC0, bufor, 14).
 * TEST: wszystkie segmenty = 0xC0 + 14×0xFF -> cały LCD powinien się zapalić.
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR SFR(0x50C0)
#define D_ODR SFR(0x500F)
#define D_DDR SFR(0x5011)
#define D_CR1 SFR(0x5012)
#define CS 0x02
#define CLK 0x04
#define DATA 0x08
static void dly(uint8_t n){ while(n--) __asm__("nop"); }
static void shift(uint8_t b){           /* 8 bitów LSB-first, latch CLK rising (e487) */
    uint8_t i;
    for(i=0;i<8;i++){
        D_ODR &= (uint8_t)~CLK;              /* CLK low */
        if(b&1) D_ODR|=DATA; else D_ODR&=(uint8_t)~DATA;
        dly(4);
        D_ODR |= CLK;                        /* CLK high = latch */
        dly(4);
        b >>= 1;
    }
}
static void send_byte(uint8_t b){ D_ODR&=(uint8_t)~CS; dly(4); shift(b); D_ODR|=CS; dly(10); }
static void send_frame(uint8_t cmd,const uint8_t*buf,uint8_t n){
    uint8_t i; D_ODR&=(uint8_t)~CS; dly(4); shift(cmd); for(i=0;i<n;i++) shift(buf[i]); D_ODR|=CS; dly(10);
}
void main(void){
    uint8_t buf[14]; uint8_t i;
    __asm__("sim"); CLK_CKDIVR=0;
    D_DDR |= (CS|CLK|DATA); D_CR1 |= (CS|CLK|DATA);
    D_ODR = (uint8_t)((D_ODR & ~(CS|CLK|DATA)) | CS);   /* idle: CS=1, CLK=0, DATA=0 */
    dly(100);
    send_byte(0x03);
    send_byte(0x40);
    for(i=0;i<14;i++) buf[i]=0xFF;         /* wszystkie segmenty ON */
    for(;;){ send_frame(0xC0, buf, 14); { uint16_t t; for(t=0;t<40000;t++) __asm__("nop"); } }
}
