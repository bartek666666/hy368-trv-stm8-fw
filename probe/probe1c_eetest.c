/* probe1c_eetest.c — izolacja: czy WIELOKROTNY zapis do EEPROM działa.
 * Zapis 3 różnych bajtów do [3],[4],[5] ze stałym opóźnieniem ~12 ms (bez EOP, bez ADC).
 * [0] = trwały licznik resetów (++), [1]=0x5A magic, [2]=0xCC done.
 * Oczekiwane jeśli multi-write OK:  [0]=rośnie o1  [3]=B3 [4]=B4 [5]=B5 [2]=CC
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR  SFR(0x50C0)
#define CLK_PCKENR1 SFR(0x50C3)
#define CLK_PCKENR2 SFR(0x50C4)
#define FLASH_DUKR  SFR(0x5053)
#define FLASH_IAPSR SFR(0x5054)
#define EE(i) SFR(0x1000 + (i))

static void dly(void) { volatile uint32_t i; for (i = 0; i < 40000UL; i++) __asm__("nop"); }

void main(void)
{
    uint8_t rc;
    __asm__("sim");
    CLK_CKDIVR = 0x00; CLK_PCKENR1 = 0xFF; CLK_PCKENR2 = 0xFF;

    FLASH_DUKR = 0xAE; FLASH_DUKR = 0x56;
    dly();

    rc = EE(0);
    EE(0) = (uint8_t)(rc + 1); dly();
    EE(3) = 0xB3;              dly();
    EE(4) = 0xB4;              dly();
    EE(5) = 0xB5;              dly();
    EE(1) = 0x5A;              dly();
    EE(2) = 0xCC;              dly();

    for (;;) __asm__("wfi");
}
