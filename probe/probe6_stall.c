/* probe6_stall.c — test detekcji stall (komparator prądu -> PC2).
 * Napędza silnik (faza OPEN) oknami ~2,5 s; w każdym oknie liczy próbki PC2=1 vs PC2=0.
 * Między oknami COAST + zapis liczników do EEPROM (stabilne zasilanie na zapis).
 * UŻYCIE: multimetr na PC2; w trakcie okna ZABLOKUJ wał palcami -> prąd rośnie ->
 * komparator -> PC2 powinno zmienić stan. Porównaj okno wolne vs zablokowane.
 * EEPROM: [0]rc [1]5A [2]win# [10..11]=hi_cnt [12..13]=lo_cnt [14]=ostatni PC2
 * Zasilanie: BATERIA (silnik), ST-Link tylko SWIM+GND.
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
#define OPEN_P  0x03
#define EN_P    0x40
#define PC2 0x04
static void eew(uint8_t i,uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++);}
void main(void){
    uint8_t rc,win=0;
    __asm__("sim");
    CLK_CKDIVR=0;
    E_DDR|=(IN_MASK|EN_P); E_CR1|=(IN_MASK|EN_P); E_ODR&=(uint8_t)~(IN_MASK|EN_P);
    C_DDR&=(uint8_t)~PC2; C_CR1&=(uint8_t)~PC2;     /* PC2 wejście pływające */
    FLASH_DUKR=0xAE; FLASH_DUKR=0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++);}
    rc=EE(0); eew(0,(uint8_t)(rc+1));
    for(;;){
        uint32_t n; uint16_t hi=0,lo=0; uint8_t last=0;
        /* okno napędu ~2,5 s: OPEN + próbkowanie PC2 */
        E_ODR=(uint8_t)((E_ODR&~IN_MASK)|OPEN_P)|EN_P;
        for(n=0;n<3000000UL;n++){
            if(C_IDR&PC2){ if(hi<60000)hi++; last=1; } else { if(lo<60000)lo++; last=0; }
        }
        /* coast + zapis */
        E_ODR&=(uint8_t)~(IN_MASK|EN_P);
        win++;
        { uint16_t peak=(uint16_t)(((uint16_t)EE(11)<<8)|EE(10));
          if(hi>peak){ eew(10,(uint8_t)hi); eew(11,(uint8_t)(hi>>8)); } }  /* peak-hold PC2=1 */
        eew(12,(uint8_t)hi); eew(13,(uint8_t)(hi>>8));   /* bieżące okno hi */
        eew(14,last);
        eew(2,win);
        { uint16_t t; for(t=0;t<40000;t++) __asm__("nop"); } /* pauza ~między oknami */
    }
}
