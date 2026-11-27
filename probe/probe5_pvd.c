/* probe5_pvd.c — walidacja PVD jako pomiar baterii (jak stock).
 * PWR_CSR1 @0x50B2: bit0=PVDE, bity[3:1]=PLS(próg). Sweep PLS 0..7, czytam cały PWR_CSR1.
 * Przy VDD~2,91 V flaga PVDOF przełączy się ~między progiem 2,85 (PLS=5) a 3,05 (PLS=6)
 * -> porównanie bajtów ujawni pozycję bitu PVDOF i polaryzację.
 * EEPROM: [0]rc [1]5A [2]CC  [10..17]=PWR_CSR1 dla PLS 0..7
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR SFR(0x50C0)
#define PWR_CSR1 SFR(0x50B2)
#define PWR_CSR2 SFR(0x50B3)
#define FLASH_DUKR SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define EE(i) SFR(0x1000+(i))
static void dly(uint16_t n){ while(n--) __asm__("nop"); }
static void eew(uint8_t i,uint8_t v){ uint16_t t; EE(i)=v; for(t=0;t<20000&&!(FLASH_IAPSR&0x04);t++);}
void main(void){
    uint8_t rc,lvl;
    __asm__("sim");
    CLK_CKDIVR=0;
    FLASH_DUKR=0xAE; FLASH_DUKR=0x56; { uint16_t t; for(t=0;t<20000&&!(FLASH_IAPSR&0x08);t++);}
    rc=EE(0); eew(0,(uint8_t)(rc+1));
    for(lvl=0; lvl<8; lvl++){
        PWR_CSR1 = (uint8_t)((PWR_CSR1 & 0xF1) | (uint8_t)(lvl<<1) | 0x01); /* PLS=lvl, PVDE=1 */
        dly(8000);                               /* ~czas na komparator */
        eew((uint8_t)(10+lvl), PWR_CSR1);
        eew((uint8_t)(20+lvl), PWR_CSR2);  /* + CSR2 (PVDOF?) */
    }
    PWR_CSR1 &= (uint8_t)~0x01;                   /* PVDE off */
    eew(1,0x5A); eew(2,0xCC);
    for(;;) __asm__("wfi");
}
