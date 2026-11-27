/* probe1d_lowpower.c — test hipotezy "pompa EEPROM vs prąd CPU".
 * 2 MHz (CKDIVR=/8) + zegary peryferiów WYŁĄCZONE => minimalny pobór podczas programowania.
 * Jeśli teraz multi-write EEPROM commituje się (co nie działało przy 16 MHz), przyczyną
 * był pobór/zasilanie => rekomendacja: zasilać płytkę z zewnątrz, ST-Link tylko SWIM+GND.
 * [0] licznik resetów(++), [3]=B3 [4]=B4 [5]=B5, [1]=5A, [2]=CC done.
 */
#include <stdint.h>
#define SFR(a) (*(volatile uint8_t *)(a))
#define CLK_CKDIVR  SFR(0x50C0)
#define CLK_PCKENR1 SFR(0x50C3)
#define CLK_PCKENR2 SFR(0x50C4)
#define FLASH_DUKR  SFR(0x5053)
#define EE(i) SFR(0x1000 + (i))

static void dly(void) { volatile uint16_t i; for (i = 0; i < 20000U; i++) __asm__("nop"); } /* ~>5ms @2MHz */

void main(void)
{
    uint8_t rc;
    __asm__("sim");
    CLK_CKDIVR = 0x03;          /* HSI/8 = 2 MHz, niski prąd */
    CLK_PCKENR1 = 0x00;         /* zegary peryferiów off */
    CLK_PCKENR2 = 0x00;

    FLASH_DUKR = 0xAE; FLASH_DUKR = 0x56;
    dly();
    rc = EE(0); EE(0) = (uint8_t)(rc + 1); dly();
    EE(3) = 0xB3; dly();
    EE(4) = 0xB4; dly();
    EE(5) = 0xB5; dly();
    EE(1) = 0x5A; dly();
    EE(2) = 0xCC; dly();
    for (;;) __asm__("wfi");
}
