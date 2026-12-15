/* main.c — rdzeń FW głowicy TRV (STM8L052C6, SDCC).
 * Scheduler kooperacyjny oparty o tick 1 ms (TIM4). Moduły wołane z pętli głównej.
 */
#include "stm8l052.h"
#include "config.h"
#include "motor.h"
#include "thermostat.h"
#include "ntc.h"
#include "battery.h"
#include "lcd.h"
#include "uart_tuya.h"
#include "buttons.h"
#include "faults.h"
#include "power.h"
#include "touch.h"
#include "cfg.h"
#include "ui.h"
#include "autotune.h"
#include "ota_state.h"

volatile uint32_t g_ms = 0;        /* licznik milisekund */

/* pełna tablica wektorów (0x80 B): bootloader przekierowuje każde przerwanie n na INT APP_BASE+4n */
void unused_isr(void) __interrupt(29) {}

/* po OTA: nowy obraz działa OTA_CONFIRM_MS -> potwierdź bootloaderowi (inaczej po 3 startach czeka na obraz) */
static void ota_confirm(void)
{
    static uint8_t done;
    const volatile uint8_t *e = (const volatile uint8_t *)OTA_EE_BASE;
    if (done || g_ms < OTA_CONFIRM_MS) return;
    done = 1;
    if (e[OTA_EE_MAGIC] == OTA_MAGIC && e[OTA_EE_STATE] == OTA_ST_TRIAL) {
        ee_write(OTA_EE_BASE + OTA_EE_STATE, OTA_ST_OK);
        ee_write(OTA_EE_BASE + OTA_EE_BOOTS, 0);
    }
}

/* --------- init zegara: HSI 16 MHz, bez podziału --------- */
static void clock_init(void)
{
    CLK_CKDIVR = CLK_CKDIVR_HSIDIV_1;      /* f_CPU = 16 MHz */
    CLK_PCKENR1 = 0xFF;                     /* zegary peryferiów (TIM/USART) */
    CLK_PCKENR2 = 0xFF;                     /* ADC itd. */
}

/* --------- init GPIO wg mapy z RE --------- */
static void gpio_init(void)
{
    /* Mostek H (GPIOE): PE0-3 + PE6 wyjścia push-pull, stan niski (brake zwolniony) */
    P_DDR(MOT_PORT) |= (MOT_INMASK | MOT_EN);
    P_CR1(MOT_PORT) |= (MOT_INMASK | MOT_EN);
    P_ODR(MOT_PORT) &= ~(MOT_INMASK | MOT_EN);

    /* LCD (GPIOD): CLK/DATA/CS wyjścia push-pull */
    P_DDR(LCD_PORT) |= (LCD_CLK | LCD_DATA | LCD_CS);
    P_CR1(LCD_PORT) |= (LCD_CLK | LCD_DATA | LCD_CS);

    /* Stall (PC2): wejście pływające */
    P_DDR(STALL_PORT) &= ~STALL_PIN;
    P_CR1(STALL_PORT) &= ~STALL_PIN;
    /* Przyciski (PF0/PD4/PD5) konfiguruje touch_init() */
}

/* --------- TIM4: tick 0,1 ms, w czasie jazdy silnika 0,05 ms --------- */
static void tick_init(void)
{
    TIM4_PSCR = 4;                 /* 16 MHz / 16 = 1 MHz */
    TIM4_ARR  = 100 - 1;           /* 1 MHz / 100 = 10 kHz = 0,1 ms */
    TIM4_IER  = TIM4_IER_UIE;
    TIM4_CR1  = TIM4_CR1_CEN;
}

/* Jazda: 20 kHz — czułość krańca co 0,05 ms (v1.0.4; przy 0,1 ms brakowało np. 0,95 ms).
 * Spoczynek: 10 kHz — czuwanie (wfi) budzi się rzadziej. Przełączenie tuż po zdarzeniu update
 * (licznik ~0), więc nowe ARR nie przeskakuje; do 1 ms opóźnienia przypada na blank rozruchu. */
void tim4_isr(void) __interrupt(IRQ_TIM4_UPD)
{
    static uint8_t sub, div = 10;
    TIM4_SR &= ~TIM4_SR_UIF;
    motor_fast_tick();             /* PWM mostka + stall (takt wg motor_moving()) */
    if (div == 10 || (sub & 1)) battery_track_poll();   /* co 0,1 ms w obu taktach */
    if (++sub >= div) {            /* co 1 ms */
        sub = 0;
        g_ms++;
        motor_tick();              /* sterowanie silnikiem wymaga stałego taktu */
        {   uint8_t d = motor_moving() ? 20 : 10;
            if (d != div) { div = d; TIM4_ARR = (uint8_t)((d == 20 ? 50 : 100) - 1); }
        }
    }
}

/* --------- watchdog --------- */
static void iwdg_init(void)
{
    IWDG_KR  = IWDG_KEY_ENABLE;
    IWDG_KR  = IWDG_KEY_ACCESS;
    IWDG_PR  = 6;                   /* ~1 s timeout */
    IWDG_RLR = 0xFF;
    IWDG_KR  = IWDG_KEY_REFRESH;
}
static void iwdg_kick(void) { IWDG_KR = IWDG_KEY_REFRESH; }

/* aktywne czekanie z karmieniem watchdoga (tylko sekwencja startowa) */
static void wait_ms(uint16_t ms)
{
    uint32_t t0 = g_ms;
    while ((uint16_t)(g_ms - t0) < ms) { iwdg_kick(); wfi(); }
}

/* prosty harmonogram: zadanie co N ms. Z nadrabianiem, bo po uśpieniu g_ms skacze o 500 ms —
 * zadania liczące wywołania (auto-blokada, recovery) nie zwalniają; zaległość > 10 okresów
 * (np. przyciski co 20 ms) -> resynchronizacja zamiast serii wywołań. */
static uint8_t due(uint32_t *last, uint16_t period)
{
    uint32_t lag = g_ms - *last;
    if (lag < period) return 0;
    if (lag > 10UL * period) *last = g_ms; else *last += period;
    return 1;
}

void main(void)
{
    uint32_t t_ntc = 0, t_bat = 0, t_lcd = 0, t_btn = 0, t_fault = 0, t_th = 0;

    disable_irq();
    clock_init();
    gpio_init();
    cfg_load();                    /* kalibracja, progi stall z EEPROM */
    motor_cal_report_load();       /* raport ostatniej kalibracji (DP 29–34) */
    adc_init();
    ntc_sample();                  /* pierwsza temperatura od razu (dalej co 10 s) */
    uart_init();
    lcd_init();
    motor_init();
    thermostat_init();
    faults_init();
    touch_init();
    power_init();                  /* po touch_init: ten kasuje CR2 przycisków (= EXTI) */
    tick_init();
    iwdg_init();
    enable_irq();

    /* start jak oryginał: test wszystkich segmentów, potem „Ad” + odliczanie 5..1,
     * potem samoczynna kalibracja (bez kalibracji w EEPROM) albo dojazd do zamknięcia */
    ui_lamp_test();
    wait_ms(2000);
    { uint8_t cd; for (cd = STARTUP_CD; cd; cd--) { ui_show_ad(cd); wait_ms(1000); } }
    diag_boot();                   /* licznik startów + przyczyna resetu (EEPROM 0x1040); dopiero po ~7 s —
                                      zapis tuż po włożeniu baterii (drgające styki) kasował słowo diag */
    motor_autostart();
    uart_request_report();         /* stan po starcie (moduł w sieci nie zgłosi się sam) */

    for (;;) {
        iwdg_kick();
        uart_poll();                           /* obsługa ramek Tuya (ciągle) */
        if (due(&t_btn,   20))  buttons_poll();
        if (due(&t_ntc,10000))  ntc_sample();      /* jak pełne wybudzenie OFW co 10 s */
        if (!uart_ota_busy() && due(&t_th, 1000)) thermostat_task();   /* w OTA zawór stoi */
        if (due(&t_bat,10000))  battery_sample();
        if (due(&t_fault, 100)) faults_task();
        if (due(&t_lcd,  250))  ui_task();     /* ekrany, menu, wygaszanie, „Ad 1/2” */
        motor_service();                       /* nadzór ruchu/pozycji/stall */
        autotune_service();                    /* autodobór prędkości/czułości (gdy uruchomiony) */
        ota_confirm();
        {   /* w trakcie ruchu raport pozycji co 3 s (HA widzi faktyczną pozycję), koniec ruchu -> raport końcowy;
             * w kalibracji co 10 s — moduł przepuszcza ~1 wiadomość / 5 s, a wynik ma dojść (test7) */
            static uint8_t was_busy;
            static uint32_t t_mv;
            uint8_t busy = motor_is_busy();
            uint8_t ph = motor_cal_phase();
            if (busy && !was_busy) t_mv = g_ms;
            if (busy && due(&t_mv, (ph >= 1 && ph <= 3) ? 10000 : 3000)) uart_request_report();
            if (was_busy && !busy) uart_request_report();
            was_busy = busy;
        }
        if (!motor_is_busy()) {
            if (ui_can_sleep() && buttons_idle() && uart_idle() && !power_awake_hold())
                power_sleep();                 /* active-halt do RTC 0,5 s / przycisku / modułu */
            else
                wfi();                         /* czuwanie: tick 0,1 ms */
        }
    }
}
