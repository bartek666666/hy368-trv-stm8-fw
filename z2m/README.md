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

## Mapa DP (zgodna z firmware)
| DP | encja | typ | kierunek |
|----|-------|-----|----------|
| 1  | valve_opening_degree (%) | value | set/report |
| 2  | local_temperature (×10) | value | report |
| 3  | current_heating_setpoint (×10) | value | set/report |
| 4  | battery (%) | value | report |
| 5  | fault (none/stall/no_movement) | enum | report |
| 6  | calibrate (trigger) | bool | set |
| 7  | stall_threshold | value | set |
| 8  | battery_mv | value | report |
| 9  | local_temperature_calibration (offset ×10) | value | set |
| 10 | system_mode (auto/manual) | enum | set |
| 11 | proportional_band (×10) | value | set |

## Noty / do dostrojenia
- **Tryb `manual` vs HA climate:** `withSystemMode(['auto','manual'])` zadziała w Z2M,
  ale HA zna standardowo `off/heat/auto`. Jeśli encja climate ma pokazywać ładnie:
  rozważ mapę `auto→'auto'`, `manual→'heat'` + sterowanie `position`, albo wyjmij
  `system_mode` z `e.climate()` i zostaw jako osobny `e.enum('mode', ...)`.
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
