/* stm8l052.h — rejestry STM8L052C6 (SDCC) — podzbiór potrzebny dla TRV FW.
 * Adresy GPIO/USART1/ADC/FLASH potwierdzone z RE stocku; CLK/TIM4/IWDG wg RM0031.
 * UWAGA: adresy oznaczone // ? do weryfikacji z RM0031 przed uruchomieniem na sprzęcie.
 */
#ifndef STM8L052_H
#define STM8L052_H
#include <stdint.h>

#define _SFR(addr) (*(volatile uint8_t *)(addr))

/* ---- GPIO (potwierdzone z RE) ----  offset: ODR0 IDR1 DDR2 CR1 3 CR2 4 */
#define GPIOA 0x5000
#define GPIOB 0x5005
#define GPIOC 0x500A
#define GPIOD 0x500F
#define GPIOE 0x5014
#define GPIOF 0x5019
#define P_ODR(base) _SFR((base)+0)
#define P_IDR(base) _SFR((base)+1)
#define P_DDR(base) _SFR((base)+2)
#define P_CR1(base) _SFR((base)+3)
#define P_CR2(base) _SFR((base)+4)

/* ---- CLK (RM0031 base 0x50C0) ---- */
#define CLK_CKDIVR   _SFR(0x50C0)
#define CLK_ICKCR    _SFR(0x50C2)
#define CLK_PCKENR1  _SFR(0x50C3)
#define CLK_PCKENR2  _SFR(0x50C4)
#define CLK_PCKENR3  _SFR(0x50D0) // ?
#define CLK_CKDIVR_HSIDIV_1 0x00

/* ---- FLASH / EEPROM (PUKR/DUKR potwierdzone z RE @0x5052/53) ---- */
#define FLASH_CR1   _SFR(0x5050)
#define FLASH_CR2   _SFR(0x5051)
#define FLASH_PUKR  _SFR(0x5052)
#define RST_SR      _SFR(0x50B1)   /* przyczyna resetu: b0 POR, b1 IWDG, b2 ILLOP, b3 SWIM, b4 WWDG, b5 BOR; zapis 1 = kasuj */
#define FLASH_DUKR  _SFR(0x5053)
#define FLASH_IAPSR _SFR(0x5054)
#define FLASH_PUKR_KEY1 0x56
#define FLASH_PUKR_KEY2 0xAE
#define FLASH_DUKR_KEY1 0xAE
#define FLASH_DUKR_KEY2 0x56
#define EEPROM_BASE 0x1000u   /* 256 B data EEPROM (z RE) */

/* ---- USART1 (potwierdzone z RE base 0x5230) ---- */
#define USART_SR   _SFR(0x5230)
#define USART_DR   _SFR(0x5231)
#define USART_BRR1 _SFR(0x5232)
#define USART_BRR2 _SFR(0x5233)
#define USART_CR1  _SFR(0x5234)
#define USART_CR2  _SFR(0x5235)
#define USART_CR3  _SFR(0x5236)
#define USART_SR_TXE  0x80
#define USART_SR_TC   0x40
#define USART_SR_RXNE 0x20
#define USART_CR2_TEN 0x08
#define USART_CR2_REN 0x04
#define USART_CR2_RIEN 0x20

/* ---- ADC1 (base 0x5340; SQR1@0x534A i TRIGR4@0x5351 POTWIERDZONE z RE) ---- */
#define ADC_CR1  _SFR(0x5340)
#define ADC_CR2  _SFR(0x5341)
#define ADC_CR3  _SFR(0x5342)
#define ADC_SR   _SFR(0x5343)
#define ADC_DRH  _SFR(0x5344)
#define ADC_DRL  _SFR(0x5345)
#define ADC_HTRH _SFR(0x5346)
#define ADC_HTRL _SFR(0x5347)
#define ADC_LTRH _SFR(0x5348)
#define ADC_LTRL _SFR(0x5349)
#define ADC_SQR1 _SFR(0x534A)   /* kanały 24-27 + bity VREFINT/temp-sensor */
#define ADC_SQR2 _SFR(0x534B)   /* kanały 16-23 */
#define ADC_SQR3 _SFR(0x534C)   /* kanały 8-15  */
#define ADC_SQR4 _SFR(0x534D)   /* kanały 0-7   */
#define ADC_TRIGR1 _SFR(0x534E)
#define ADC_TRIGR4 _SFR(0x5351)
#define ADC_CR1_ADON  0x01
#define ADC_CR1_START 0x02     /* STM8L: START konwersji (NIE 2×ADON!) — potwierdzone RE/HW 2026-11-27 */
#define ADC_CR1_RES10 0x20     /* bit RES: rozdzielczość 10-bit (jak stock; 524≈2083/4 @HW) */
#define ADC_SR_EOC    0x01
#define ADC_SQR1_DMAOFF 0x80   /* DMAOFF — wymagany do odczytu DR przez polling (HW 2026-11-27) */
/* UWAGA: VREFINT to ADC1_IN8 = kanał 8 (datasheet), czytany jak zwykły kanał (SQR3 bit0)
 * z max sample-time. Bit 0x20 w SQR1 NIE jest VREFINT (mylny trop ze stocku). */

/* ---- TIM4 (8-bit basic timer, tick systemowy) — układ STM8L (NIE STM8S!) ----
 * Potwierdzone z OFW (PSCR/ARR @0x52E8/E9, kasowanie flagi @0x52E5). Wcześniejsze
 * adresy STM8S (IER@E1, SR@E2, PSCR@E5, ARR@E6) => brak przerwania ticku (2026-11-28). */
#define TIM4_CR1  _SFR(0x52E0)
#define TIM4_CR2  _SFR(0x52E1)
#define TIM4_SMCR _SFR(0x52E2)
#define TIM4_DER  _SFR(0x52E3)
#define TIM4_IER  _SFR(0x52E4)
#define TIM4_SR   _SFR(0x52E5)   /* SR1 */
#define TIM4_EGR  _SFR(0x52E6)
#define TIM4_CNTR _SFR(0x52E7)
#define TIM4_PSCR _SFR(0x52E8)
#define TIM4_ARR  _SFR(0x52E9)

/* ---- SYSCFG remap: USART1 na PA2(TX)/PA3(RX) jak OFW (RMPCR1[5:4]=01) ---- */
#define SYSCFG_RMPCR1 _SFR(0x509E)
#define TIM4_CR1_CEN 0x01
#define TIM4_IER_UIE 0x01
#define TIM4_SR_UIF  0x01

/* ---- PWR / PVD (pomiar baterii jak stock: komparator progowy, NIE ADC) ---- */
#define PWR_CSR1 _SFR(0x50B2)   /* bit0=PVDE, bity[3:1]=PLS próg; (potwierdzone RE+HW) */
#define PWR_CSR2 _SFR(0x50B3)   /* bit0=VREFINTF (ref gotowa, =1) */
#define PWR_CSR1_PVDE   0x01
#define PWR_CSR1_PLS_MASK 0x0E
#define PWR_CSR1_PVDOF  0x40    /* flaga: =1 gdy VDD < próg PLS (POTWIERDZONE HW 2026-11-28 @VDD~2.9V) */
#define PWR_CSR1_PVDIF  0x20    /* flaga przerwania PVD (nieużywana) */

/* ---- IWDG (independent watchdog) base 0x50E0 ---- */
#define IWDG_KR  _SFR(0x50E0)
#define IWDG_PR  _SFR(0x50E1)
#define IWDG_RLR _SFR(0x50E2)
#define IWDG_KEY_ENABLE 0xCC
#define IWDG_KEY_REFRESH 0xAA
#define IWDG_KEY_ACCESS 0x55

/* ---- numery przerwań (IRQ = idx_wektora - 2, z RE tablicy @0x8000) ---- */
#define IRQ_TIM4_UPD 25
#define IRQ_USART1_RX 28
#define IRQ_WAKE_IN   8   /* ? EXTI linii WAKE_IN — zależny od portu/pinu, dobrać z RM0031 */

/* ---- intrinsics ---- */
#define enable_irq()  __asm__("rim")
#define disable_irq() __asm__("sim")
#define wfi()         __asm__("wfi")
#define nop()         __asm__("nop")

#endif /* STM8L052_H */
