/* ota_xfer.c — automat transferu Tuya MCU-OTA: notify -> prośby o kolejne bloki -> wynik.
 * Jeden blok w locie; odpowiedź z innym offsetem/kluczem (spóźniona kopia) ignorowana.
 */
#include "ota_xfer.h"

static uint8_t  s_busy;
static uint8_t  s_hdr[9];        /* key 8 + wersja: nagłówek każdej ramki OTA */
static uint32_t s_size, s_crc_exp, s_off, s_crc;
static uint16_t s_t, s_t0;       /* ms ostatniej prośby / startu */
static uint8_t  s_tries;
static uint16_t s_secs_hi;       /* pełne minuty transferu (ms w uint16 się przekręca) */

uint8_t  g_ota_last = OTA_NONE;
uint16_t g_ota_secs;
uint16_t g_ota_retries;

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint32_t ota_crc32(uint32_t crc, const uint8_t *p, uint16_t n)
{
    uint8_t k;
    while (n--) {
        crc ^= *p++;
        for (k = 0; k < 8; k++) crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320UL : crc >> 1;
    }
    return crc;
}

/* pełne minuty osobno: ms w uint16 przekręca się po 65 s */
static uint16_t tick(void)
{
    uint16_t now = ota_hw_ms();
    if ((uint16_t)(now - s_t0) >= 60000u) { s_t0 += 60000u; s_secs_hi++; }
    return now;
}

static void request(void)
{
    uint8_t b[14], i;
    uint32_t left = s_size - s_off;
    for (i = 0; i < 9; i++) b[i] = s_hdr[i];
    b[9]  = (uint8_t)s_off; b[10] = (uint8_t)(s_off >> 8);
    b[11] = (uint8_t)(s_off >> 16); b[12] = (uint8_t)(s_off >> 24);
    b[13] = left < OTA_BLOCK ? (uint8_t)left : OTA_BLOCK;
    ota_hw_send(CMD_OTA_BLOCK, b, sizeof(b));
    s_t = ota_hw_ms();
}

static void finish(uint8_t st)
{
    uint8_t b[10], i;
    st = ota_hw_finish(st, s_size);
    b[0] = st;
    for (i = 0; i < 9; i++) b[1 + i] = s_hdr[i];
    ota_hw_send(CMD_OTA_RESULT, b, sizeof(b));
    g_ota_last = st;
    g_ota_secs = (uint16_t)(s_secs_hi * 60u + (uint16_t)(tick() - s_t0) / 1000u);
    s_busy = 0;
}

uint8_t ota_xfer_start(const uint8_t *d, uint8_t len, uint32_t max_size)
{
    uint8_t i;
    if (len < 17) return 0;
    for (i = 0; i < 9; i++) s_hdr[i] = d[i];
    s_size = get32(d + 9);
    s_crc_exp = get32(d + 13);
    s_off = 0; s_crc = 0xFFFFFFFFUL;
    s_tries = 0; g_ota_retries = 0; s_secs_hi = 0;
    s_t0 = ota_hw_ms();
    s_busy = 1;
    if (!s_size || s_size > max_size) { finish(OTA_ERR_SIZE); return 0; }
    request();
    return 1;
}

void ota_xfer_block(const uint8_t *d, uint8_t len)
{
    uint8_t i, n;
    if (!s_busy || len < 14) return;
    tick();
    for (i = 0; i < 9; i++) if (d[1 + i] != s_hdr[i]) return;     /* inny transfer */
    if (get32(d + 10) != s_off) return;                             /* spóźniona kopia */
    if (d[0]) { finish(OTA_ERR_GW); return; }
    n = (uint8_t)(len - 14);
    if (!n || n > s_size - s_off) return;
    if (ota_hw_write(s_off, d + 14, n)) { finish(OTA_ERR_CRC); return; }
    s_crc = ota_crc32(s_crc, d + 14, n);
    s_off += n;
    s_tries = 0;
    if (s_off < s_size) { request(); return; }
    finish((s_crc ^ 0xFFFFFFFFUL) == s_crc_exp ? OTA_OK : OTA_ERR_CRC);
}

void ota_xfer_poll(void)
{
    uint16_t now;
    if (!s_busy) return;
    now = tick();
    if ((uint16_t)(now - s_t) < OTA_TIMEOUT_MS) return;
    if (++s_tries >= OTA_TRIES) { finish(OTA_ERR_TIME); return; }
    g_ota_retries++;
    request();
}

uint8_t ota_xfer_busy(void) { return s_busy; }
