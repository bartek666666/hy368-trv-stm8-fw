/* boot.c — bootloader OTA (0x8000–0x8FFF): start aplikacji albo pobranie obrazu przez moduł Zigbee.
 * Bez przerwań (wektory 1..31 przekierowuje tools/mkfull.py na INT 0x9000+4n), zegar 2 MHz, IWDG ~1,7 s.
 * Czas z TIM4 odpytywanego (8 ms), UART odpytywany. Obraz zapisywany słowami (4 B, autokasowanie) prosto
 * z flasha — CPU stoi na czas zapisu, a moduł milczy, bo kolejny blok idzie dopiero na prośbę.
 */
#include "stm8l052.h"
#include "config.h"
#include "ota_state.h"
#include "ota_xfer.h"

#define BOOT_BRR1 0x0D               /* 2 MHz / 9600 = 208 = 0x0D0 */
#define BOOT_BRR2 0x00
#define RXBUF     80
#define IDLE_APP_MS 300000UL         /* wejście przyciskiem bez transferu: po 5 min powrót do aplikacji */

static uint16_t s_ms;                /* zegar 8 ms z TIM4 */
static uint32_t s_ms_long;           /* to samo bez przekręcania (tylko limit bezczynności) */
static uint8_t  s_frame[RXBUF];
static uint8_t  s_flen;
static uint16_t s_rx_t;
static uint16_t s_seq;
static uint8_t  s_written;           /* zapisano już coś w obszarze aplikacji */
static uint8_t  s_app_ok;            /* aplikacja była sprawna przed transferem */
static uint8_t  s_reboot;            /* 1 = restart po wysłaniu wyniku */

static const char product_json[] = PRODUCT_JSON_STR;

/* SDCC skraca tablicę wektorów do ostatniego użytego przerwania — ta zaślepka wymusza pełne 0x80 B,
 * które mkfull.py nadpisuje przekierowaniami */
void unused_isr(void) __interrupt(29) {}

static void kick(void) { IWDG_KR = IWDG_KEY_REFRESH; }

static void time_poll(void)
{
    if (TIM4_SR & TIM4_SR_UIF) { TIM4_SR = 0; s_ms += 8; s_ms_long += 8; }
}

static void spin(uint16_t n) { volatile uint16_t i; for (i = 0; i < n; i++) nop(); }   /* ~200 = 1 ms @ 2 MHz */

static uint8_t ee(uint8_t off) { return *(volatile uint8_t *)(OTA_EE_BASE + off); }

static void ee_put(uint8_t off, uint8_t v)
{
    volatile uint8_t *p = (volatile uint8_t *)(OTA_EE_BASE + off);
    uint16_t t;
    if (*p == v) return;
    FLASH_DUKR = FLASH_DUKR_KEY1; FLASH_DUKR = FLASH_DUKR_KEY2;
    for (t = 0; t < 20000 && !(FLASH_IAPSR & 0x08); t++) ;
    *p = v;
    for (t = 0; t < 20000 && !(FLASH_IAPSR & 0x04); t++) ;
    FLASH_IAPSR &= (uint8_t)~0x08;
}

static void set_state(uint8_t st) { ee_put(OTA_EE_STATE, st); ee_put(OTA_EE_MAGIC, OTA_MAGIC); }

static void tx_byte(uint8_t b) { while (!(USART_SR & USART_SR_TXE)) ; USART_DR = b; }

static void send_frame(uint8_t cmd, uint16_t seq, const uint8_t *d, uint8_t len)
{
    uint8_t h[8], i, sum = 0;
    h[0] = 0x55; h[1] = 0xAA; h[2] = 0x02; h[3] = (uint8_t)(seq >> 8); h[4] = (uint8_t)seq;
    h[5] = cmd; h[6] = 0; h[7] = len;
    P_ODR(WAKE_OUT_PORT) |= WAKE_OUT_PIN;           /* zbocze opadające budzi moduł (jak power_wake_module) */
    spin(250);
    P_ODR(WAKE_OUT_PORT) &= (uint8_t)~WAKE_OUT_PIN;
    spin(4000); kick();
    for (i = 0; i < 8; i++) { tx_byte(h[i]); sum += h[i]; }
    for (i = 0; i < len; i++) { tx_byte(d[i]); sum += d[i]; }
    tx_byte(sum);
}

/* ---- dla ota_xfer ---- */
void     ota_hw_send(uint8_t cmd, const uint8_t *d, uint8_t len) { send_frame(cmd, ++s_seq, d, len); }
uint16_t ota_hw_ms(void) { time_poll(); return s_ms; }

uint8_t ota_hw_write(uint32_t off, const uint8_t *d, uint8_t len)
{
    uint8_t i, k, w[4];
    uint16_t t;
    volatile uint8_t *p;
    if (off + len > APP_END - APP_BASE) return 1;
    if (!s_written) {
        s_written = 1;
        set_state(OTA_ST_WRITING);
        FLASH_PUKR = FLASH_PUKR_KEY1; FLASH_PUKR = FLASH_PUKR_KEY2;
        for (t = 0; t < 20000 && !(FLASH_IAPSR & 0x02); t++) ;
    }
    p = (volatile uint8_t *)(uint16_t)(APP_BASE + off);     /* off i bloki po 48 B -> wyrównane do 4 */
    for (i = 0; i < len; i += 4) {
        for (k = 0; k < 4; k++) w[k] = (uint8_t)(i + k < len ? d[i + k] : 0xFF);
        FLASH_CR2 = 0x40;                                   /* WPRG: słowo z autokasowaniem */
        for (k = 0; k < 4; k++) p[i + k] = w[k];
        for (t = 0; t < 20000 && !(FLASH_IAPSR & 0x05); t++) ;   /* EOP albo WR_PG_DIS */
        kick();
        for (k = 0; k < 4; k++) if (p[i + k] != w[k]) return 1;
    }
    return 0;
}

uint8_t ota_hw_finish(uint8_t st, uint32_t size)
{
    FLASH_IAPSR &= (uint8_t)~0x02;                          /* zablokuj flash programu */
    if (st == OTA_OK) {                                     /* CRC jeszcze raz — z tego, co naprawdę jest we flashu */
        uint32_t crc = 0xFFFFFFFFUL, off;
        const uint8_t *p = (const uint8_t *)APP_BASE;
        for (off = 0; off < size; off += 256) {
            uint16_t n = size - off < 256 ? (uint16_t)(size - off) : 256;
            crc = ota_crc32(crc, p + (uint16_t)off, n);
            kick();
        }
        if ((crc ^ 0xFFFFFFFFUL) != ((uint32_t)ee(OTA_EE_NOTIFY + 13) | ((uint32_t)ee(OTA_EE_NOTIFY + 14) << 8) |
                                     ((uint32_t)ee(OTA_EE_NOTIFY + 15) << 16) | ((uint32_t)ee(OTA_EE_NOTIFY + 16) << 24)))
            st = OTA_ERR_CRC;
    }
    if (st == OTA_OK) { ee_put(OTA_EE_BOOTS, 0); set_state(OTA_ST_TRIAL); s_reboot = 1; }
    else if (!s_written && s_app_ok) { set_state(OTA_ST_OK); s_reboot = 1; }   /* aplikacja nietknięta — wracamy */
    else set_state(OTA_ST_WAIT);
    return st;
}

static void start(const uint8_t *notify)
{
    uint8_t i;
    for (i = 0; i < OTA_NOTIFY_LEN; i++) ee_put((uint8_t)(OTA_EE_NOTIFY + i), notify[i]);
    ota_xfer_start(notify, OTA_NOTIFY_LEN, APP_END - APP_BASE);
}

static void dispatch(void)
{
    static const uint8_t zero = 0;
    uint16_t seq = ((uint16_t)s_frame[3] << 8) | s_frame[4];
    uint8_t len = s_frame[7];
    const uint8_t *d = &s_frame[8];
    switch (s_frame[5]) {
        case 0x01: send_frame(0x01, seq, (const uint8_t *)product_json, sizeof(product_json) - 1); break;
        case 0x02: send_frame(0x02, seq, 0, 0); break;
        case CMD_MCU_VER: send_frame(CMD_MCU_VER, seq, &zero, 1); break;     /* 0.0.0 = bootloader */
        case CMD_OTA_NOTIFY:
            send_frame(CMD_OTA_NOTIFY, seq, &zero, 1);
            if (len >= OTA_NOTIFY_LEN) start(d);
            break;
        case CMD_OTA_BLOCK: ota_xfer_block(d, len); break;
        default: break;
    }
}

static void rx_poll(void)
{
    uint8_t c;
    if (USART_SR & 0x08) (void)USART_DR;                    /* OR: przepełnienie (np. w czasie zapisu) */
    if (s_flen && (uint16_t)(s_ms - s_rx_t) >= 50) s_flen = 0;
    if (!(USART_SR & USART_SR_RXNE)) return;
    c = USART_DR;
    s_rx_t = s_ms;
    if (s_flen == 0 && c != 0x55) return;
    if (s_flen == 1 && c != 0xAA) { s_flen = 0; return; }
    s_frame[s_flen++] = c;
    if (s_flen >= 8) {
        uint8_t total, i, sum = 0;
        if (s_frame[6] || s_frame[7] > RXBUF - 9) { s_flen = 0; return; }
        total = (uint8_t)(9 + s_frame[7]);
        if (s_flen < total) return;
        for (i = 0; i < total - 1; i++) sum += s_frame[i];
        if (sum == s_frame[total - 1]) dispatch();
        s_flen = 0;
    }
}

static void jump_app(void)
{
    __asm__("ldw x, #0x07FF\n ldw sp, x\n jpf 0x009000");
}

static void reboot(void)
{
    uint16_t t0 = s_ms;
    while (!(USART_SR & USART_SR_TC)) ;
    while ((uint16_t)(s_ms - t0) < 500) { kick(); time_poll(); }   /* moduł przekazuje wynik */
    for (;;) ;                                              /* IWDG */
}

void main(void)
{
    uint8_t st, forced;

    /* najpierw mostek silnika w stan bezpieczny i LCD wyłączony (piny po resecie pływają) */
    P_ODR(MOT_PORT) &= (uint8_t)~(MOT_INMASK | MOT_EN);
    P_DDR(MOT_PORT) |= (MOT_INMASK | MOT_EN);
    P_CR1(MOT_PORT) |= (MOT_INMASK | MOT_EN);
    P_ODR(LCD_EN_PORT) &= (uint8_t)~LCD_EN_PIN;
    P_DDR(LCD_EN_PORT) |= LCD_EN_PIN;
    P_CR1(BTN_MODE_PORT) |= BTN_MODE_PIN;                   /* domek: pull-up */

    st = ee(OTA_EE_MAGIC) == OTA_MAGIC ? ee(OTA_EE_STATE) : OTA_ST_OK;
    s_app_ok = *(const uint8_t *)APP_BASE == 0x82 && (st == OTA_ST_OK || st == OTA_ST_PENDING || st == OTA_ST_TRIAL);
    spin(2000);
    forced = !(P_IDR(BTN_MODE_PORT) & BTN_MODE_PIN);       /* domek wciśnięty przy włożeniu baterii */

    if (!forced && st == OTA_ST_TRIAL && s_app_ok) {
        uint8_t n = (uint8_t)(ee(OTA_EE_BOOTS) + 1);
        ee_put(OTA_EE_BOOTS, n);
        if (n <= OTA_TRIAL_BOOTS) jump_app();
        set_state(OTA_ST_WAIT);
        st = OTA_ST_WAIT; s_app_ok = 0;
    }
    if (!forced && st == OTA_ST_OK && s_app_ok) jump_app();

    /* ---- tryb OTA ---- */
    CLK_CKDIVR = 0x03;                                      /* HSI/8 = 2 MHz */
    CLK_PCKENR1 = 0xFF;
    IWDG_KR = IWDG_KEY_ENABLE; IWDG_KR = IWDG_KEY_ACCESS; IWDG_PR = 6; IWDG_RLR = 0xFF; kick();
    TIM4_PSCR = 7; TIM4_ARR = 124; TIM4_CR1 = TIM4_CR1_CEN;   /* 2 MHz / 128 / 125 = 8 ms */
    P_ODR(WAKE_OUT_PORT) &= (uint8_t)~WAKE_OUT_PIN;
    P_DDR(WAKE_OUT_PORT) |= WAKE_OUT_PIN; P_CR1(WAKE_OUT_PORT) |= WAKE_OUT_PIN;
    SYSCFG_RMPCR1 = (uint8_t)((SYSCFG_RMPCR1 & ~0x30) | 0x10);   /* USART1 na PA2/PA3 jak aplikacja */
    P_ODR(GPIOA) |= 0x04; P_DDR(GPIOA) |= 0x04; P_CR1(GPIOA) |= 0x04;
    P_DDR(GPIOA) &= (uint8_t)~0x08; P_CR1(GPIOA) |= 0x08;
    USART_BRR2 = BOOT_BRR2; USART_BRR1 = BOOT_BRR1;
    USART_CR2 = USART_CR2_TEN | USART_CR2_REN;

    if (st == OTA_ST_PENDING) {                             /* aplikacja przyjęła notify i zrestartowała MCU */
        uint8_t n[OTA_NOTIFY_LEN], i;
        for (i = 0; i < OTA_NOTIFY_LEN; i++) n[i] = ee((uint8_t)(OTA_EE_NOTIFY + i));
        ota_xfer_start(n, OTA_NOTIFY_LEN, APP_END - APP_BASE);
    }

    for (;;) {
        kick();
        time_poll();
        rx_poll();
        ota_xfer_poll();
        if (s_reboot && !ota_xfer_busy()) reboot();
        if (s_app_ok && !s_written && !ota_xfer_busy() && s_ms_long >= IDLE_APP_MS) {
            set_state(OTA_ST_OK);
            reboot();
        }
    }
}
