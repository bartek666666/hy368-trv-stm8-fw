# External converter Z2M — TRV STM8

Mapuje DP własnego firmware (`fw/src/uart_tuya.h`) na encje w Home Assistant przez
Zigbee2MQTT. Moduł radiowy zostaje oryginalny (Tuya EFR32, `TS0601`), więc wpinamy
się pod protokół Tuya MCU 55AA — zmieniamy tylko firmware MCU, nie moduł.

## Instalacja
1. Skopiuj `trv_stm8.js` do katalogu danych Z2M (obok `configuration.yaml`).
2. W `configuration.yaml`:
   ```yaml
   external_converters:
     - trv_stm8.js
   ```
   (W Z2M 2.x bywa `external_definitions:` — zależnie od wersji.)
3. Restart Zigbee2MQTT.

## Dopasowanie urządzenia
- **`manufacturerName` = `_TZE200_trvstm8d`** — moduł składa go z PID-u MCU (`trvstm8d`, product info CMD 0x01; oryginał `ckud7u2l`). Nie koliduje z fabrycznymi głowicami. (Stara notka: zakładka *About*
  urządzenia w Z2M po interview (np. `_TZE200_cwnjrr72`). To ten sam identyfikator,
  który miał oryginał, bo moduł Zigbee jest niezmieniony.
- Jeśli po reflashu urządzenie już jest sparowane, wystarczy reinterview; jak nie —
  sparuj normalnie (nasz FW odpowiada na komendy product/heartbeat).

## Mapa DP (zgodna z firmware, `fw/src/uart_tuya.h`)
| DP | encja | typ | kierunek | menu |
|----|-------|-----|----------|------|
| 1  | valve_opening_degree (%) | value | set/report | 7 (podgląd) |
| 2  | local_temperature (×10, z korektą) | value | report | |
| 3  | current_heating_setpoint (×10) | value | set/report | |
| 4  | battery (%) | value | report | |
| 5  | fault (none/stall/no_movement/sensor) | enum | report | |
| 6  | calibrate (trigger) | bool | set | Ad |
| 7  | stall_sensitivity (3–30 próbek) | value | set/report | |
| 8  | battery_mv | value | report | |
| 9  | local_temperature_calibration (×10, trwała) | value | set/report | 1 |
| 10 | system_mode (heat/off) + control_mode (auto/manual/off) | enum | set/report | |
| 11 | proportional_band (×10) | value | set/report | P |
| 12 | window_detection | bool | report | |
| 13 | window_open_time (min, 0 = wył.) + window_detection_enabled (ON = 20 min) | value | set/report | 2 |
| 16 | child_lock | bool | set/report | długie − |
| 17 | boost_heating | bool | set/report | długie + |
| 18 | auto_lock | bool | set/report | 3 |
| 19 / 20 | min/max_temperature (°C) | value | set/report | 4 / 5 |
| 21 | boost_time (s) | value | set/report | 6 |
| 22 | descale_interval (dni, 0 = wył.) | value | set/report | 8 |
| 23 | display_flip | bool | set/report | 9 |
| 24 | display_always_on | bool | set/report | L |
| 25 | motor_speed (10–90 %) | value | set/report | n |
| 26 | lcd_brightness (1–8) | value | set/report | J |
| 27 | battery_type (aa / lifepo4) | enum | set/report | b |
| 28 | failsafe_time (0,5–12 h, ×2) | value | set/report | F |

Raporty: **stan** (DP 1–5, 8, 10, 12, 16, 17) po zdarzeniach i po końcu ruchu; **ustawienia**
(DP 7, 9, 11, 13, 18–28) po starcie, po zapytaniu modułu (0x08) i po zmianie (z HA lub menu).
Wgrywanie konwertera bez restartu Z2M: MQTT `zigbee2mqtt/bridge/request/converter/save`
`{"name":"trv_stm8.js","code":"..."}`.

## Noty / do dostrojenia
- **Tryby:** climate w HA ma `heat`/`off` (HA nie zna `manual`). DP10 = 0 AUTO, 1 MANUAL, 2 OFF;
  zapis `heat` wysyła 3 = wyjście z OFF do AUTO, a w AUTO/MANUAL bez zmian (heat od BT nie wybija
  sterowania zaworem). Pełny tryb widać/ustawia się w `control_mode`. OFF: zawór 0 %, „OFF” na LCD,
  +/- na głowicy wraca do AUTO. Opisy encji w Z2M po angielsku.
- **Okno (detekcja po spadku temperatury)** działa tylko w AUTO — w MANUAL zaworem steruje
  BT z własnym czujnikiem okna; przy BT można ją wyłączyć (`window_detection_enabled` = OFF).
- **Better Thermostat — tryb „Direct Valve Based" (główny, najdokładniejszy):** BT sam
  liczy % otwarcia (algorytm Time Based / TPI / MPC v2 + zewn. czujnik) i pisze go do
  `number.<trv>_valve_opening_degree`. Dlatego DP 1 nosi tę nazwę — BT rozpoznaje po niej
  TRV ze sterowaniem zaworem i automatycznie dodaje opcję Direct Valve Based.
  - Konfiguracja w BT: Calibration type = **Direct Valve Based**, mode = Time Based/TPI/MPC v2
    (NIE Aggressive — nie liczy %). „Valve Max Opening" ogranicza górę zakresu.
  - W FW odpowiada to trybowi **MANUAL_POS** (BT = mózg). Gdy HA/BT zamilknie > ~30 min,
    FW sam przełącza na **AUTO** (wewnętrzny termostat, failsafe) — i wraca do MANUAL,
    gdy BT znów zacznie pisać pozycję.
  - `current_heating_setpoint` + `local_temperature_calibration` są wystawione dla trybów
    Target/Offset Based oraz jako setpoint failsafe.
- **Brak synchronizacji czasu** — celowo (FW bezczasowy, harmonogram w HA).
- Typy wartości (value/enum/bool) muszą zgadzać się z `report_all()` i `handle_dp_set()`
  w `uart_tuya.c`; przy zmianach DP aktualizuj oba miejsca równolegle.
