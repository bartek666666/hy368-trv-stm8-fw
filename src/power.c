/* power.c — linie wake modułu Zigbee + uśpienie CPU (active-halt jak OFW).
 * OFW (RE 2026-11-29): RTC z LSE, wakeup co 0,5 s (f18c: WUCKSEL=RTCCLK/16, WUTR=0x3FF);
 * w bezczynności e174 (EN mostka off, PA4/PD1-3 low, ADC off, PB6=HIGH) -> ULP -> HALT (e98b);
 * po wybudzeniu e70e: PB6=LOW. Budzą RTC i EXTI0/4/5/7 (przyciski PF0/PD4/PD5, PB7 modułu),
 * zbocze opadające (ed0c).
 */
#include "stm8l052.h"
#include "config.h"
#include "power.h"

#define AWAKE_MIN_MS  100   /* czuwanie po wybudzeniu z EXTI: debounce przycisku / odbiór ramki */

static volatile uint8_t s_wake_in  = 0;  /* moduł zażądał uwagi (EXTI7) */
static volatile uint8_t s_rtc_flag = 0;  /* wybudzenie z RTC */
static uint16_t s_period_ms = 500;       /* okres wakeup RTC (LSE 500 ms, LSI ~431 ms) */
static uint32_t s_awake_t = 0;           /* g_ms ostatniego wybudzenia z EXTI */
volatile uint16_t g_rtc_wakes = 0;       /* licznik wybudzeń RTC (podgląd przez SWIM) */
volatile uint16_t g_mod_wakes = 0;       /* zbocza WAKE_IN od modułu (DP 52) */

/* RTC: LSE jak OFW (CLK_CRTCR=0x10); brak kwarcu -> LSI. Wakeup co 1024 × 16 taktów RTCCLK. */
static void rtc_init(void)
{
    uint16_t t;
    uint8_t sel = 0x10;                                  /* RTCSEL = LSE */
    CLK_ECKCR |= CLK_ECKCR_LSEON;
    for (t = 0; t < 5000 && !(CLK_ECKCR & CLK_ECKCR_LSERDY); t++) {   /* ≤ ~2 s */
        uint16_t i; IWDG_KR = IWDG_KEY_REFRESH;
        for (i = 0; i < 1600; i++) nop();
    }
    if (!(CLK_ECKCR & CLK_ECKCR_LSERDY)) {               /* bez LSE: LSI ~38 kHz */
        CLK_ECKCR &= (uint8_t)~CLK_ECKCR_LSEON;
        CLK_ICKCR |= CLK_ICKCR_LSION;
        for (t = 0; t < 20000 && !(CLK_ICKCR & CLK_ICKCR_LSIRDY); t++) ;
        sel = 0x04;                                      /* RTCSEL = LSI */
        s_period_ms = 431;
    }
    for (t = 0; t < 20000 && (CLK_CRTCR & 0x01); t++) ;  /* RTCSWBSY */
    CLK_CRTCR = sel;

    RTC_WPR = 0xCA; RTC_WPR = 0x53;
    RTC_CR2 &= (uint8_t)~RTC_CR2_WUTE;
    for (t = 0; t < 20000 && !(RTC_ISR1 & RTC_ISR1_WUTWF); t++) ;
    RTC_CR1 = (uint8_t)(RTC_CR1 & ~0x07);                /* RTCCLK/16 */
    RTC_WUTRH = 0x03; RTC_WUTRL = 0xFF;                  /* 1024 -> 0,5 s przy LSE */
    RTC_CR2 |= RTC_CR2_WUTIE | RTC_CR2_WUTE;
    RTC_WPR = 0xFF;
}

void power_init(void)
{
    /* WAKE_OUT (MCU->moduł, PB6): LOW = MCU czuwa, HIGH = śpi (jak OFW e174/e70e) */
    P_ODR(WAKE_OUT_PORT) &= (uint8_t)~WAKE_OUT_PIN;
    P_DDR(WAKE_OUT_PORT) |= WAKE_OUT_PIN;
    P_CR1(WAKE_OUT_PORT) |= WAKE_OUT_PIN;

    /* WAKE_IN (moduł->MCU, PB7): wejście float jak OFW */
    P_DDR(WAKE_IN_PORT) &= (uint8_t)~WAKE_IN_PIN;
    P_CR1(WAKE_IN_PORT) &= (uint8_t)~WAKE_IN_PIN;

    rtc_init();

    /* EXTI: zbocze opadające na pinach 0, 4, 5, 7 (wołane przy wyłączonych przerwaniach) */
    EXTI_CR1 = (uint8_t)((EXTI_CR1 & ~0x03) | 0x02);              /* pin 0: PF0 domek */
    EXTI_CR2 = (uint8_t)((EXTI_CR2 & ~0xCF) | 0x8A);              /* piny 4, 5, 7 */
    P_CR2(BTN_MODE_PORT)  |= BTN_MODE_PIN;
    P_CR2(BTN_PLUS_PORT)  |= BTN_PLUS_PIN;
    P_CR2(BTN_MINUS_PORT) |= BTN_MINUS_PIN;
    P_CR2(WAKE_IN_PORT)   |= WAKE_IN_PIN;
    EXTI_SR1 = 0xB1;
}

/* obudź moduł: ściągnij WAKE_OUT w stan niski na chwilę, daj modułowi wstać przed TX */
void power_wake_module(void)
{
    /* moduł budzi się zboczem opadającym (HW 2026-11-29: przy stale niskim PB6 po starcie raporty
     * ginęły, po wybudzeniu z przycisku — HIGH->LOW — dochodziły): zawsze impuls HIGH -> LOW */
    volatile uint16_t i;
    uint8_t k;
    P_ODR(WAKE_OUT_PORT) |= WAKE_OUT_PIN;
    for (i = 0; i < 4000; i++) nop();           /* ~1 ms HIGH */
    P_ODR(WAKE_OUT_PORT) &= ~WAKE_OUT_PIN;      /* zbocze = wybudzenie */
    for (k = 0; k < 20; k++) {                  /* ~20 ms na start modułu */
        IWDG_KR = IWDG_KEY_REFRESH;
        for (i = 0; i < 4000; i++) nop();
    }
}

uint8_t power_module_awake_req(void)
{
    uint8_t r = s_wake_in; s_wake_in = 0; return r;
}

/* czy można zasnąć z punktu widzenia zasilania: moduł nie trzyma WAKE_IN, minęło czuwanie */
uint8_t power_awake_hold(void)
{
    if (!(P_IDR(WAKE_IN_PORT) & WAKE_IN_PIN)) return 1;
    return (uint16_t)(g_ms - s_awake_t) < AWAKE_MIN_MS;
}

/* active-halt do najbliższego RTC (0,5 s) albo EXTI; zegar g_ms nadrabiany o okres RTC */
void power_sleep(void)
{
    uint8_t adc = ADC_CR1;
    ADC_CR1 = (uint8_t)(adc & ~ADC_CR1_ADON);
    P_ODR(WAKE_OUT_PORT) |= WAKE_OUT_PIN;       /* „MCU śpi” jak OFW */
    PWR_CSR2 |= PWR_CSR2_ULP;
    IWDG_KR = IWDG_KEY_REFRESH;
    s_rtc_flag = 0;
    halt();                                      /* HALT sam odblokowuje przerwania */
    IWDG_KR = IWDG_KEY_REFRESH;
    ADC_CR1 = adc;
    disable_irq();                               /* g_ms zmienia też ISR TIM4 */
    if (s_rtc_flag) { g_ms += s_period_ms; g_rtc_wakes++; }
    else s_awake_t = g_ms;                       /* EXTI: przycisk albo moduł */
    enable_irq();
    /* PB6 zostaje HIGH przy samym tiku RTC (jak OFW: e70e tylko przy pełnym wybudzeniu) —
     * nie budzimy radia co 0,5 s; LOW ustawia power_wake_module() przed nadawaniem
     * albo wybudzenie z EXTI (przycisk / moduł) */
    if (!s_rtc_flag) P_ODR(WAKE_OUT_PORT) &= (uint8_t)~WAKE_OUT_PIN;
}

void rtc_isr(void) __interrupt(IRQ_RTC)
{
    RTC_ISR2 &= (uint8_t)~RTC_ISR2_WUTF;
    s_rtc_flag = 1;
}

/* EXTI przycisków: tylko wybudzenie — odczyt i debounce robi buttons_poll() */
void exti0_isr(void) __interrupt(IRQ_EXTI0) { EXTI_SR1 = 0x01; }
void exti4_isr(void) __interrupt(IRQ_EXTI4) { EXTI_SR1 = 0x10; }
void exti5_isr(void) __interrupt(IRQ_EXTI5) { EXTI_SR1 = 0x20; }

/* EXTI7 od linii WAKE_IN (moduł->MCU) */
void wake_in_isr(void) __interrupt(IRQ_EXTI7)
{
    EXTI_SR1 = 0x80;
    s_wake_in = 1;
    g_mod_wakes++;
}
