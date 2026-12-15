/* ota_xfer.h — transfer obrazu FW przez Tuya MCU-OTA (moduł TYZS5: serial 0x0B–0x0E <-> EF00 0x10–0x15).
 * Wspólny dla aplikacji (transfer na sucho) i bootloadera (zapis flash); sprzęt dają funkcje ota_hw_*.
 * Pola wielobajtowe w danych OTA little-endian (moduł przepisuje payload ZCL 1:1, ZCL = LE);
 * key 8 B nieprzezroczysty — odsyłany bez zmian.
 */
#ifndef OTA_XFER_H
#define OTA_XFER_H
#include <stdint.h>

#define CMD_MCU_VER     0x0B  /* moduł->MCU: zapytanie o wersję; MCU: 1 B wersji */
#define CMD_OTA_NOTIFY  0x0C  /* moduł->MCU: key8 ver1 size4 crc4; MCU: 1 B 00 */
#define CMD_OTA_BLOCK   0x0D  /* MCU->moduł: key8 ver1 off4 size1; moduł->MCU: st1 key8 ver1 off4 dane */
#define CMD_OTA_RESULT  0x0E  /* MCU->moduł: st1 key8 ver1 */

#define OTA_BLOCK       48    /* bajtów obrazu w bloku (ramka ZCL do śpiącego urządzenia ~80 B) */
#define OTA_TIMEOUT_MS  5000u /* brak bloku -> prośba ponownie */
#define OTA_TRIES       10    /* nieudanych próśb pod rząd -> przerwanie */

/* status wyniku (0x0E, DP 54) */
#define OTA_OK       0
#define OTA_ERR_CRC  1
#define OTA_ERR_TIME 2
#define OTA_ERR_SIZE 3
#define OTA_ERR_GW   4        /* bramka odpowiedziała statusem != 0 */
#define OTA_NONE     255      /* jeszcze nie było transferu */

/* od platformy */
void     ota_hw_send(uint8_t cmd, const uint8_t *d, uint8_t len);
uint16_t ota_hw_ms(void);
uint8_t  ota_hw_write(uint32_t off, const uint8_t *d, uint8_t len);   /* 0 = OK */
uint8_t  ota_hw_finish(uint8_t st, uint32_t size);                    /* ostatnie słowo przed 0x0E (bootloader: CRC z flasha) */

uint8_t  ota_xfer_start(const uint8_t *d, uint8_t len, uint32_t max_size);   /* notify; 0 = odrzucone */
void     ota_xfer_block(const uint8_t *d, uint8_t len);
void     ota_xfer_poll(void);
uint8_t  ota_xfer_busy(void);
uint32_t ota_crc32(uint32_t crc, const uint8_t *p, uint16_t n);   /* start 0xFFFFFFFF, wynik ^ 0xFFFFFFFF */

extern uint8_t  g_ota_last;      /* status ostatniego transferu (OTA_NONE na starcie) */
extern uint16_t g_ota_secs;      /* czas ostatniego transferu [s] */
extern uint16_t g_ota_retries;   /* ponowione prośby o blok w ostatnim transferze */

#endif
