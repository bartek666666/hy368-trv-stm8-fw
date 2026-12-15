/* ota_state.h — umowa aplikacja <-> bootloader: układ flash i stan OTA w EEPROM.
 * Flash: 0x8000–0x8FFF bootloader (wektory przekierowane na INT 0x9000+4n), 0x9000–0xFFFF aplikacja.
 * EEPROM 0x10E0.. (za cfg_t 0x1000 i diag 0x1040): magic, stan, starty próbne, notify (17 B).
 * Brak magic (świeży SWIM) = OTA_ST_OK.
 */
#ifndef OTA_STATE_H
#define OTA_STATE_H

#define APP_BASE        0x9000u
#define APP_END         0x10000UL   /* wyłącznie */

#define OTA_EE_BASE     0x10E0u
#define OTA_EE_MAGIC    0           /* = OTA_MAGIC, gdy stan ważny */
#define OTA_EE_STATE    1
#define OTA_EE_BOOTS    2           /* starty w OTA_ST_TRIAL bez potwierdzenia */
#define OTA_EE_NOTIFY   3           /* 17 B: key 8, wersja 1, rozmiar 4, crc 4 (jak dane 0x0C) */
#define OTA_NOTIFY_LEN  17
#define OTA_MAGIC       0xB7

#define OTA_ST_OK       0           /* aplikacja sprawna */
#define OTA_ST_PENDING  1           /* aplikacja przyjęła notify, bootloader ma pobrać obraz */
#define OTA_ST_WRITING  2           /* obszar aplikacji częściowo nadpisany */
#define OTA_ST_TRIAL    3           /* nowy obraz wgrany, czeka na potwierdzenie z aplikacji */
#define OTA_ST_WAIT     4           /* brak sprawnej aplikacji — bootloader czeka na obraz */

#define OTA_TRIAL_BOOTS 3           /* tyle startów bez potwierdzenia -> OTA_ST_WAIT */
#define OTA_CONFIRM_MS  120000UL    /* aplikacja potwierdza obraz po tylu ms pracy */

/* product info — wspólne, bo moduł zgłasza _TZE200_<p> i z tego Z2M bierze definicję (nie zmieniać) */
#define PRODUCT_JSON_STR "{\"p\":\"trvstm8d\",\"v\":\"2.0.0\"}"

#endif
