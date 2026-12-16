# Changelog

All notable changes to the firmware, the Zigbee2MQTT converter and the docs.
Prebuilt files for every version: [Releases](https://github.com/bartek666666/hy368-trv-stm8-fw/releases).

## [Unreleased]

### Added
- Docs: [How to update a valve](docs/zigbee2mqtt.md#how-to-update-a-valve) — step by step OTA with the release files,
  what each `mcu_ota_state` means and what to do.

## [1.1.0] — 2026-12-16

**Firmware updates over Zigbee.** After one wired flash of `trvfw-v1.1.0.ihx` (bootloader + firmware) later versions
come from Zigbee2MQTT. Tested on one valve with test images: normal update (~3 min for 15.6 KB), batteries
out half way, an image that hangs right after start, restarts during the trial period — every case recovered over
Zigbee. **Update the Z2M converter together with the firmware.**

### Fixed
- **Failsafe never fired:** any frame from the Zigbee module (network status, acknowledgements of our own reports)
  reset the HA-silence timer, so a valve left in manual stayed there for good. Now only commands from HA (set) reset it.
  With `failsafe_time` working, a valve driven by Better Thermostat that gets no new opening for that long goes back to
  its own auto regulation until the next command.

### Changed
- `false_end_stops` (DP 38) starts from zero after every successful calibration (was: since the firmware started), so
  it shows whether new end-stop settings helped.

### Added
- Receive diagnostics (DP 50–53): `rx_bad`, `rx_junk`, `module_wakes`, `rx_commands`. Found when a lone `control_mode`
  command to a sleeping valve got no answer at all. The counters are also sent after any settings write.
- A frame from the module cut off for more than 50 ms is dropped, so the parser does not wait for the rest of it.
- **MCU firmware update over Zigbee — step 1, dry run.** The stock Zigbee module supports Tuya MCU-OTA (serial
  commands 0x0B–0x0E, found by disassembling its firmware). The firmware answers the version query and
  receives a whole image block by block with a CRC32 check, without writing it; result, time and retries in DP 54–56.
  The converter sends the image (`mcu_ota`), re-sends the notification while the valve sleeps and shows
  `mcu_ota_state` / `mcu_ota_progress` / `mcu_version`. Tools: `tools/mkota.py` (image from `.ihx`),
  `tools/ota_push.py` (send through Home Assistant).
- **Bootloader** (0x8000–0x8FFF, 2.9 KB; firmware moved to 0x9000): fetches the image announced to the firmware, writes
  it word by word, verifies CRC32 from flash and starts it; trial start with confirmation after 2 minutes (3 failed
  starts = wait for a new image), return to the old firmware when nothing was written, a transfer cut off half way
  waits in the bootloader until the image is sent again. `make` now builds bootloader + firmware (`build/trvfw.ihx`,
  one wired flash) and the OTA image (`build/trvfw.ota.json`); `make standalone` the firmware alone with the dry run.
  **Known limitation:** the home key at battery insertion (manual entry) does not work yet — the touch front end does
  not report the key that early; a firmware with a broken update path needs the wire.
- Converter: `mcu_ota_state` `stalled` (no block request for 60 s — batteries out or reset, send the image again) and
  `no_response` (no block request after 3 notifications), instead of staying at `transferring`.

## [1.0.4] — 2026-12-13

The finer end-stop sensing has run on 17 valves (V3.2, V4.0, V7.2 boards) since 2026-12-10, the calibration pause and the
new auto-tune on part of them. Unjam was tested in simulation only — not yet on a seized valve.
**Update the Z2M converter together with the firmware** — new properties use new DPs.

### Added
- **Unjam** (menu `od`, Z2M `unjam`, DP 49): drives the valve closed for 3 s at full power with end-stop detection
  off, then goes to the open end stop (reference position). Use it when a seized pin makes every move stop right after
  it starts. The switch turns back OFF when the valve finishes.
- `stall_periods` (DP 45): an end stop counts only after this many PWM windows in a row (×10 ms, 1–5).
  The value used by the last calibration is reported as `calibration_periods` (DP 46).

### Changed
- **Finer end-stop sensitivity:** the back-EMF sample runs every 0.05 ms while the motor moves (was 0.1 ms).
  `stall_sensitivity` (still in 0.1 ms units) now takes half steps: 3–10, step 0.5. It goes over new DPs 47/48; DP 7/33
  keep the old units, so the same converter still works with valves on older firmware. Values above 10 (the whole
  1 ms sample window) used to miss almost every end stop and are now capped.
- **Calibration:** 200 ms braking pause between phases and a 400 ms blanking time when the motor starts from an end stop
  (calibration phases, homing, moves from 0 % or 100 %). Before, the motor reversed straight from the end stop and was
  often reported stalled after 0.1–0.7 s, which looked like a "successful" short stroke.
- **Auto-tune** starts at 90 % speed and steps down by 10 % to `autotune_min_speed`. A speed is accepted only while its
  closing stroke is at least 95 % of the longest one measured. A slower motor that stops on the valve spring before the
  seat gives a shorter stroke, and before this change that valve did not close fully. The last accepted set is used.
  At each speed sensitivity starts at 7.5 (up to 9.5 on false end stops, down to 5 on missed ones), then `stall_periods`
  2–3 at 9.

### Upgrading
Flash over any v1.0.x. EEPROM settings, calibration and the Zigbee pairing are kept (the old sensitivity value is
converted). Run auto-tune (**AU**) once afterwards. If a valve still does not close tightly, raise
`autotune_min_speed` (**U**) — on the author's valves 80 % was needed.

## [1.0.3] — 2026-12-09

### Added
- **Motor auto-tune** (menu `AU`, `motor_autotune` DP 35, trace DP 39, minimum speed **U** / DP 37): finds the
  quietest working speed / sensitivity (two matching strokes) and reports the chosen set to Zigbee.
- Calibration report (DP 29–36): phase times, speed, sensitivity, minimum battery voltage under load (PVD tracking).
- **Ping-pong detection** (`false_end_stops`, DP 38): 3 false end stops in a row start a recalibration; if it happens
  again the valve stops with `E3`.
- Link counters (DP 40–44): `tx_lost`, `tx_overflow`, `ack_max`, `ack_late`, `ack_seq_mismatch`.

### Changed
- Send queue to the Tuya module: one frame in flight, acknowledgement matched by sequence number (the module acks every
  copy, sometimes seconds late), 3 s × 5 tries, a newer report of the same kind replaces a waiting one. The calibration
  result is sent on its own and repeated after 30 s / 120 s; position every 10 s while calibrating.

## [1.0.2] — 2026-12-01

### Fixed
- Calibration on slower valves: each phase may take up to 55 s instead of 30 s (V4.0-20201124 boards need ~36 s per
  stroke and ended calibration with `E1`).
- Better Thermostat 2.0.0 (Direct Valve): in MANUAL mode the valve reports back the setpoint BT writes, so BT no longer
  raises `setpoint_not_applied`. Regulation, failsafe AUTO and EEPROM keep the user's setpoint.

### Docs
- Own photos of the valve, the V4.0 board and the flashing setup; V4.0-20201124 listed as supported.

## [1.0.1] — 2026-12-01

### Fixed
- `calibrate` (DP 6) reports the real calibration state (the HA switch could stay ON).
- Valve position % is rounded, so a fully open valve reports 100 %, not 99 %.
- A setpoint from HA in AUTO mode is saved to EEPROM (survives battery change / reset).

### Android flasher 0.3
- English / Polish UI, corrected power hint (batteries out, power from the ST-Link 3.3 V).

## [1.0.0] — 2026-11-30

First public release, tested on a V3.2 (STM8L052C6) valve with Zigbee2MQTT and Better Thermostat.

[1.1.0]: https://github.com/bartek666666/hy368-trv-stm8-fw/releases/tag/v1.1.0
[1.0.4]: https://github.com/bartek666666/hy368-trv-stm8-fw/releases/tag/v1.0.4
[1.0.3]: https://github.com/bartek666666/hy368-trv-stm8-fw/releases/tag/v1.0.3
[1.0.2]: https://github.com/bartek666666/hy368-trv-stm8-fw/releases/tag/v1.0.2
[1.0.1]: https://github.com/bartek666666/hy368-trv-stm8-fw/releases/tag/v1.0.1
[1.0.0]: https://github.com/bartek666666/hy368-trv-stm8-fw/releases/tag/v1.0.0
