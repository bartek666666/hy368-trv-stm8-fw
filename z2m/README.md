# Zigbee2MQTT external converter — TRV STM8

Maps the custom firmware datapoints (`fw/src/uart_tuya.h`) to Home Assistant entities through Zigbee2MQTT.
The radio module stays stock (Tuya EFR32, `TS0601`), so we plug into the Tuya MCU 55AA protocol — only the MCU
firmware changes, not the module.

## Installation
Zigbee2MQTT 2.x loads external converters automatically from the `external_converters/` folder in its data directory
(no `configuration.yaml` entry needed). Pick one:

- **File:** copy `trv_stm8.js` to `<z2m data>/external_converters/trv_stm8.js` (Home Assistant add-on:
  `/config/zigbee2mqtt/external_converters/`) and restart Zigbee2MQTT.
- **MQTT, no restart:** publish to `zigbee2mqtt/bridge/request/converter/save` the payload
  `{"name": "trv_stm8.js", "code": "<file content as a JSON string>"}`; Z2M answers on
  `zigbee2mqtt/bridge/response/converter/save` with `"status": "ok"` and stores the file in `external_converters/`.
  Example (needs `jq` and `mosquitto_pub`):
  ```sh
  jq -Rs '{name: "trv_stm8.js", code: .}' trv_stm8.js | \
    mosquitto_pub -h <broker> -u <user> -P <pass> -t zigbee2mqtt/bridge/request/converter/save -s
  ```

Then pair the valve (menu **PA**). HA entities are created on pairing; after the converter's exposes change, remove the
device in Z2M (force) and pair again — a re-interview alone does not refresh HA discovery.

## Device matching
- **`manufacturerName` = `_TZE200_trvstm8d`** — the module builds it from the MCU product ID (`trvstm8d`,
  product info cmd 0x01; stock firmware reports e.g. `ckud7u2l`). It does not collide with stock valves.

## Datapoint map (matches `fw/src/uart_tuya.h`)
| DP | entity | type | direction | menu |
|----|--------|------|-----------|------|
| 1  | valve_opening_degree (%) | value | set/report | 7 (view) |
| 2  | local_temperature (×10, offset applied) | value | report | |
| 3  | current_heating_setpoint (×10) | value | set/report | |
| 4  | battery (%) | value | report | |
| 5  | fault (0 none / 1 stall / 2 no_movement / 3 sensor / 4 ping_pong) | enum | report | |
| 6  | calibrate (trigger) | bool | set | Ad |
| 7  | stall_sensitivity (samples of 0.1 ms, 3–10) — reported by FW ≤ v1.0.3; v1.0.4 accepts writes (×2), reports DP 47 | value | set/report | |
| 8  | battery_mv | value | report | |
| 9  | local_temperature_calibration (×10, persistent) | value | set/report | 1 |
| 10 | system_mode (heat/off) + control_mode (auto/manual/off) | enum | set/report | |
| 11 | proportional_band (×10) | value | set/report | P |
| 12 | window_detection | bool | report | |
| 13 | window_open_time (min, 0 = off) + window_detection_enabled (ON = 20 min) | value | set/report | 2 |
| 16 | child_lock | bool | set/report | long − |
| 17 | boost_heating | bool | set/report | long + |
| 18 | auto_lock | bool | set/report | 3 |
| 19 / 20 | min/max_temperature (°C) | value | set/report | 4 / 5 |
| 21 | boost_time (s) | value | set/report | 6 |
| 22 | descale_interval (days, 0 = off) | value | set/report | 8 |
| 23 | display_flip | bool | set/report | 9 |
| 24 | display_always_on | bool | set/report | L |
| 25 | motor_speed (10–90 %) | value | set/report | n |
| 26 | lcd_brightness (1–8) | value | set/report | J |
| 27 | battery_type (aa / lifepo4) | enum | set/report | b |
| 28 | failsafe_time (0.5–12 h, ×2) | value | set/report | F |
| 29 | calibration_open1_time (ms) | value | report | |
| 30 | calibration_close_time (ms, = stroke) | value | report | |
| 31 | calibration_open2_time (ms) | value | report | |
| 32 | calibration_speed (%) | value | report | |
| 33 | calibration_sensitivity (FW ≤ v1.0.3) | value | report | |
| 34 | calibration_min_battery_mv | value | report | |
| 36 | calibration_result (0 ok / 1 false end stop / 2 no end stop) | enum | report | |
| 37 | autotune_min_speed (40–90 %) | value | set/report | U |
| 35 | motor_autotune (set 1 = start; 0 idle / 1 running / 2 ok / 3 failed) | enum | set/report | AU |
| 38 | false_end_stops (false end stops in normal moves since the last successful calibration) | value | report | |
| 39 | autotune_trace (packed: persistence·try # / next speed / next sensitivity / try·dir·pass·result) | value | report | |
| 40 | tx_lost (frames dropped without module acknowledgement since boot) | value | report | |
| 41 | tx_overflow (frames dropped from the full send queue before sending, since boot) | value | report | |
| 42 | ack_max (longest module acknowledgement time [ms] since boot) | value | report | |
| 43 | ack_late (acknowledgements after the frame was given up, since boot) | value | report | |
| 44 | ack_seq_mismatch (acknowledgements with another sequence number, since boot) | value | report | |
| 45 | stall_periods (end stop after N PWM periods of 10 ms in a row, 1–5) | value | set/report | |
| 46 | calibration_periods | value | report | |
| 47 | stall_sensitivity (v1.0.4: half-samples of 0.05 ms, 6–20; HA shows 3–10 in 0.5 steps) | value | set/report | |
| 48 | calibration_sensitivity (v1.0.4: half-samples, HA /2) | value | report | |
| 50 | rx_bad (frames from the module rejected: checksum, length, cut off, since boot) | value | report | |
| 51 | rx_junk (bytes from the module outside a frame, since boot) | value | report | |
| 52 | module_wakes (wake-line edges from the module, since boot) | value | report | |
| 53 | rx_commands (set commands received from the module, since boot) | value | report | |
| 54 | ota_result (last MCU firmware transfer: 0 ok, 1 crc_error, 2 timeout, 3 too_big, 4 rejected, 255 none) | value | report | |
| 55 | ota_time (duration of the last transfer [s]) | value | report | |
| 56 | ota_retries (block requests repeated in the last transfer) | value | report | |

MCU firmware update (OTA) does not use DPs: it runs on the Tuya MCU-OTA commands of cluster 0xEF00
(`mcuVersionRequest`/`Response`, `mcuOtaNotify`, `mcuOtaBlockDataRequest`/`Response`, `mcuOtaResult`), which the
Zigbee module turns into serial commands 0x0B–0x0E. See *MCU firmware update* in `docs/zigbee2mqtt.md`.

Reports: **state** (DP 1–5, 8, 10, 12, 16, 17) on events, every 3 s while the motor moves (10 s while calibrating) and
at the end of a move; **settings** (DP 7, 9, 11, 13, 18–28, 37) after boot, after joining the network, on module query
(0x08 — Z2M sends it on device announce and on configure, i.e. right after pairing) and after a change (from HA or the
menu); **calibration result** (DP 29–36, 38–40) on the same occasions plus at the end of every calibration, repeated
after 30 s and 120 s. Frames go one at a time and wait for the module's acknowledgement (3 s, 4 retries, matched by sequence number; `tx_lost`).

## Notes
- **Modes:** the HA climate entity has `heat`/`off` (HA has no `manual`). DP10 = 0 AUTO, 1 MANUAL, 2 OFF; writing `heat`
  sends 3 = leave OFF to AUTO, no change in AUTO/MANUAL (so `heat` from Better Thermostat does not break valve control).
  The full mode is visible/settable in `control_mode`. OFF: valve 0 %, "OFF" on the LCD, +/− on the valve returns to AUTO.
- **Open window detection (temperature drop)** works in AUTO only — in MANUAL the valve is driven by Better Thermostat
  with its own window sensor; it can be disabled (`window_detection_enabled` = OFF).
- **Better Thermostat — "Direct Valve Based"** (recommended): BT computes the opening (AI Time Based / TPI / MPC v2 with an
  external room sensor) and writes it to `number.<trv>_valve_opening_degree`; BT detects the valve channel by this name.
  - BT config: calibration type **Direct Valve Based**, mode MPC v2 / TPI / AI Time Based (not Aggressive).
    Raise the tolerance to ~0.3 °C to limit motor moves.
  - Firmware side this is **MANUAL** (BT is the brain). If HA/BT stays silent longer than `failsafe_time`, the firmware
    switches to **AUTO** (built-in thermostat) and returns to MANUAL when BT writes a position again.
  - `current_heating_setpoint` and `local_temperature_calibration` are exposed for Target/Offset Based modes and as the
    failsafe setpoint.
- **No time sync** — on purpose (the firmware has no clock; schedules live in HA).
- Value types (value/enum/bool) must match `report_all()` / `report_settings()` and `handle_dp_set()` in `uart_tuya.c`;
  update both sides together when changing datapoints.
