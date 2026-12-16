# Zigbee2MQTT / Home Assistant — what the valve exposes

The external converter [`z2m/trv_stm8.js`](../z2m/trv_stm8.js) turns the firmware's Tuya datapoints into Zigbee2MQTT
properties; Home Assistant gets them via MQTT discovery. This page describes each one: what it does, its range and
default, and the matching on-device menu item. Datapoint numbers and the raw wire format are in
[`z2m/README.md`](../z2m/README.md).

The device appears as **`TRV_STM8_DIY`** (vendor `DIY`, fingerprint `TS0601` / `_TZE200_trvstm8d`).

## Contents
- [Control modes](#control-modes)
- [Regulation and valve](#regulation-and-valve)
- [Open window](#open-window)
- [Locks and setpoint limits](#locks-and-setpoint-limits)
- [BOOST and anti-calcification](#boost-and-anti-calcification)
- [Display](#display)
- [Motor and calibration](#motor-and-calibration)
- [Battery](#battery)
- [Faults](#faults)
- [When values are reported](#when-values-are-reported)
- [Better Thermostat setup](#better-thermostat-setup)
- [Quick reference](#quick-reference)

---

## Control modes

| Property | HA entity | Values | Notes |
|---|---|---|---|
| `system_mode` | climate (HVAC mode) | `heat`, `off` | `off` closes the valve. `heat` only leaves OFF (→ auto); in auto or manual it changes nothing, so a `heat` sent by Better Thermostat does not break valve-position control. |
| `control_mode` | select | `auto`, `manual`, `off` | The real firmware mode. |

- **`auto`** — the built-in thermostat drives the valve from its own NTC to `current_heating_setpoint`
  (proportional, see `proportional_band`). The open-window detection runs only here.
- **`manual`** — the valve stays at the position written to `valve_opening_degree`; the setpoint is ignored. This is the
  mode used by Better Thermostat. Writing `valve_opening_degree` switches to manual automatically.
- **`off`** — the valve is closed and the LCD shows `OFF`. Pressing + or − on the valve returns to auto.

**Failsafe:** if the valve is in manual and gets no command from HA for `failsafe_time`, it switches itself to auto, so
the room is still heated when HA or Better Thermostat is down. The next position written from HA switches back to
manual.

| Property | Range | Default | Menu |
|---|---|---|---|
| `failsafe_time` | 0.5–12 h, step 0.5 h | 4 h | F |

Better Thermostat writes the position only when it changes, so keep this longer than the longest expected gap
between BT commands (a few hours is fine).

## Regulation and valve

| Property | Access | Range | Default | Menu | Description |
|---|---|---|---|---|---|
| `local_temperature` | read | °C, 0.1 | — | — | Valve NTC temperature with the offset applied. Reported on change. |
| `current_heating_setpoint` | read/write | 5–35 °C, step 0.5 (limited by min/max) | 20 °C | + / − | Target for auto mode. Ignored in manual (so BT's internal setpoint cannot move the valve). |
| `valve_opening_degree` | read/write | 0–100 % | — | 7 (view) | Valve position. Writing it sets the position and switches to manual. Reading shows the **actual** position reported by the valve (also while moving), not the last command. |
| `local_temperature_calibration` | read/write | −9…+9 °C, step 0.1 | 0 | 1 | Offset added to the NTC reading; stored in EEPROM, survives battery change. |
| `proportional_band` | read/write | 0.5–6 °C, step 0.1 | 2.0 °C | P | Auto mode: this many °C below setpoint = valve 100 %, at setpoint = 0 %, linear in between. Dead band ±0.2 °C, moves smaller than 5 % are skipped to save battery. |

## Open window

Built-in detection by a sudden temperature drop. Works **only in auto mode** — in manual the valve is driven by Better
Thermostat, which has its own window sensor input.

| Property | Access | Range | Default | Menu | Description |
|---|---|---|---|---|---|
| `window_detection` | read | ON/OFF | — | — | ON = open window detected, valve closed. |
| `window_detection_enabled` | read/write | ON/OFF | ON | 2 | Switch for the detection; ON sets the close time to 20 min, OFF sets it to 0. |
| `window_open_time` | read/write | 0–60 min, step 5 | 20 min | 2 | How long the valve stays closed; 0 = detection off. |

Trigger: a drop of ≥ 1.0 °C within 3 minutes. The valve closes. It resumes regulation when the temperature rises
0.3 °C above the lowest value (window closed) or when `window_open_time` runs out.

## Locks and setpoint limits

| Property | Access | Range | Default | Menu | Description |
|---|---|---|---|---|---|
| `child_lock` | read/write | LOCK/UNLOCK | UNLOCK | long press − | Locks the touch keys. |
| `auto_lock` | read/write | ON/OFF | OFF | 3 | Locks the keys automatically after 10 min without touching them. |
| `min_temperature` | read/write | 5–15 °C | 5 °C | 4 | Lowest setpoint allowed. |
| `max_temperature` | read/write | 16–35 °C | 35 °C | 5 | Highest setpoint allowed. |

## BOOST and anti-calcification

| Property | Access | Range | Default | Menu | Description |
|---|---|---|---|---|---|
| `boost_heating` | read/write | ON/OFF | OFF | long press + | Opens the valve to 100 % for `boost_time`, then returns to the previous position/mode. Overrides window detection and mode. |
| `boost_time` | read/write | 100–900 s, step 100 | 300 s | 6 | BOOST duration. |
| `descale_interval` | read/write | 0–14 days | 7 days | 8 | Full valve stroke every N days (keeps the pin from seizing and re-calibrates the stroke); 0 = off. |

## Display

| Property | Access | Range | Default | Menu | Description |
|---|---|---|---|---|---|
| `display_flip` | read/write | ON/OFF | ON | 9 | Rotates the display 180° (ON reads correctly on a horizontally mounted valve). |
| `display_always_on` | read/write | ON/OFF | OFF | L | Keeps the display on and the MCU awake — for diagnostics and for flashing (a sleeping MCU does not answer SWIM). Drains the battery. |
| `lcd_brightness` | read/write | 1–8 | 8 | J | Display brightness; at high levels the display fades out gradually before switching off. |

The **SET** icon is lit while the setpoint is being changed on the valve.

## Motor and calibration

| Property | Access | Range | Default | Menu | Description |
|---|---|---|---|---|---|
| `calibrate` | write | ON | — | Ad | Starts stroke calibration: open to the end stop, close fully (measures closing time = stroke), open again (measures opening time). Clears a motor fault. |
| `unjam` | write | ON | — | od | Frees a jammed pin: drives towards closed at full power for 3 s with end-stop detection off, then goes to the open end stop (reference position, as after power-up). The stroke stays as calibrated. Clears a motor fault and cancels a running auto-tune. Use it when every move stops right after it starts (`stall` at once, in both directions). |
| `motor_speed` | read/write | 10–90 %, step 10 | 90 % | n | Motor PWM duty. Lower = quieter, slower, weaker closing force. Too low (≈ 30 % on some valves) may stop before the end and look like an end stop. A change starts a calibration 5 s later (so dragging the HA slider does not start several). |
| `stall_sensitivity` | read/write | 3–10, step 0.5 | 9 | — | End stop = the motor shows no back-EMF for this many 0.1 ms in a row within the 1 ms sampling window at the start of each PWM pause (sampled every 0.05 ms). Higher = fewer false end stops and a stronger final press; 10 (the whole window) rarely detects the end stop at all. |
| `stall_periods` | read/write | 1–5 | 1 | — | End stop only after the motor stopped in this many PWM periods (10 ms each) in a row. Raise it (2–3) on a valve that sticks on the way: a sticky spot is brief, the real end stop lasts. |
| `motor_autotune` | read/write | write `start`; reads `idle` / `running` / `ok` / `failed` | — | AU | Finds the **quietest** motor settings that still close fully, only when asked: starts at 90 % and steps down by 10 to `autotune_min_speed`. At each speed sensitivity starts at 7.5 and moves in 0.5 steps by the failure type — false end stop → 8 … 9.5, then 9 with `stall_periods` 2 and 3; end stop not detected → 7 … 5 (a change of direction or the end of the scale = the speed fails). A speed passes when two calibrations in a row succeed, their strokes agree within 10 %, and the closing time is at least 95 % of the longest one so far — a slower motor cannot cover the same stroke faster, so a shorter one means it stopped on the valve spring before the seat. The first speed that fails ends the search: the last passing set is kept and calibrated again. If 90 % fails, the previous settings are restored and calibrated again (`failed`). Usually 5–15 min. Changing `motor_speed` / `stall_sensitivity` / `stall_periods`, entering the menu or another calibration cancels it (previous settings back). |

`autotune_min_speed` (menu **U**, 40–90 %, default 40): the lowest speed auto-tune tries. If the radiator still gets
warm with the valve at 0 %, raise it and run auto-tune again.

**Calibration report** (sent after every calibration — also each auto-tune try — and with the settings):

| Property | Unit | Description |
|---|---|---|
| `calibration_open1_time` | ms | Phase 1: opening from wherever the pin was (0 = phase not reached). |
| `calibration_close_time` | ms | Phase 2: full closing = valve stroke. Also reported when a false end stop cut it short. |
| `calibration_open2_time` | ms | Phase 3: full opening (usually shorter than closing). |
| `calibration_speed` | % | `motor_speed` used by this calibration. |
| `calibration_sensitivity` | — | `stall_sensitivity` used by this calibration. |
| `calibration_periods` | — | `stall_periods` used by this calibration. |
| `calibration_result` | — | `ok`, `false_end_stop` (stopped too early → raise sensitivity), `no_end_stop` (end stop not detected in time → lower sensitivity). |
| `calibration_min_battery_mv` | mV | Lowest battery voltage under motor load (incl. start-up current) during the calibration. Same PVD thresholds as `battery_mv` (~0.2 V steps; ≈ 3290 = above the top threshold). Compare with `battery_mv`: a big drop = weak or high-resistance batteries, even when the idle voltage looks fine. |

Watch `calibration_close_time` over weeks: a growing stroke or a much shorter one than at first points to scale or a
stuck pin.

Position is time-based from the calibration (separate opening and closing times). 100 % stops just before the open end
stop, so the motor does not keep hitting it.

## Battery

| Property | Access | Range | Default | Menu | Description |
|---|---|---|---|---|---|
| `battery` | read | 0–100 % | — | — | Charge estimate from voltage, curve selected by `battery_type`. |
| `battery_mv` | read | mV | — | — | Supply voltage; coarse steps (measured with the MCU's PVD thresholds, not an ADC). |
| `battery_type` | read/write | `aa`, `lifepo4` | `aa` | b | Selects the %-curve and the low-battery threshold. |

| Type | 100 % | 0 % | Low battery |
|---|---|---|---|
| `aa` (2× AA alkaline) | 3.15 V | 2.20 V | 2.40 V |
| `lifepo4` (one LiFePO4 cell) | 3.35 V | 2.50 V | 2.60 V |

## Faults

| `fault` | LCD | Meaning | What happens |
|---|---|---|---|
| `none` | — | OK | |
| `stall` | E1 | Unexpected end stop while moving (pin blocked, valve stuck) | Motor stops; retried automatically every 10 s. |
| `no_movement` | E1 | Motor driven but no movement detected | As above. |
| `sensor` | E2 | NTC open/short | Auto regulation can't work; use manual / Better Thermostat with an external sensor. |
| `ping_pong` | E3 | 3 false end stops in a row during normal moves (end stop detected far from the end it was moving to, so the position jumps 0 ↔ 100 %) | First time: one automatic recalibration. If it happens again before a successful calibration: motor stops, **no** automatic retry — run `calibrate` (Ad) or `motor_autotune` (AU), ideally after raising `stall_sensitivity` / `stall_periods` / `motor_speed`. |

`autotune_trace` (read, diagnostics): last auto-tune try number and its result (`ok`, `false_end`, `no_end`,
`mismatch` = two strokes disagree) → speed/sensitivity of the next try, try count at that speed, sensitivity direction
and pass (1st/2nd calibration of the set). One value per report, so it can't get mixed up between tries.

Stroke plausibility: an automatic calibration (after a speed change, cancelled auto-tune, ping-pong recovery, descaling,
auto-tune tries) that measures less than half of the previous stroke counts as a false end stop and keeps the old stroke.
Manual calibration (menu Ad, `calibrate`, factory reset, first start) accepts any stroke ≥ 1 s — use it after moving
the head to a valve with a shorter stroke.

`false_end_stops` (read): false end stops during normal moves since the last successful calibration (an end stop more than 25 % of
the stroke away from the end the motor was moving to; the position still re-syncs, so a single one is tolerated). A
growing count means marginal end stop detection on that valve — raise sensitivity or run auto-tune before it turns into
`ping_pong`.

`tx_lost` (read, diagnostics): frames to the Zigbee module dropped without acknowledgement since the firmware started.
The firmware keeps one frame in flight and waits up to 3 s for the module's acknowledgement (matched by sequence number), retrying up to 4 times; a newer
report of the same kind replaces one still waiting. The calibration / auto-tune result (DP 29–39, 46, 48) is sent as its own
short report and repeated 30 s and 120 s after the end of a calibration. While calibrating, the position is reported
every 10 s (3 s in normal moves).

`tx_overflow` (read, diagnostics): frames dropped from the full send queue (8 frames) before they were sent, since the
firmware started — the firmware produced reports faster than the module accepted them.

`ack_max` (read, ms), `ack_late`, `ack_seq_mismatch` (read): longest acknowledgement time, acknowledgements that came
after the frame was given up, and acknowledgements carrying another sequence number (ignored) — all since the firmware
started.

`rx_bad`, `rx_junk`, `module_wakes`, `rx_commands` (read, diagnostics, since the firmware started): frames from the module
rejected (bad checksum, too long, or cut off for more than 50 ms), bytes outside a frame (a lost frame start), wake-line
edges from the module, and set commands received. If HA sends a command and `rx_commands` does not grow, the command
never reached the MCU.

### MCU firmware update (OTA, experimental)

#### How to update a valve

**Once, by wire:** the valve needs the bootloader. Flash `trvfw-vX.Y.Z.ihx` from a release (v1.1.0 or later — **not**
the `-standalone` file) with the ST-Link or the Android flasher. Settings, calibration and the Zigbee pairing are kept.
Install the converter `trv_stm8.js` from the same release and restart Zigbee2MQTT once, so the new entities appear.

**Every later version, over Zigbee:**

1. Download `trvfw-vX.Y.Z.ota.json` from the release (from source: `make` → `build/trvfw.ota.json`) and update the
   converter if the release notes say so.
2. Send it to one valve, as the payload `{"mcu_ota": <whole contents of the .ota.json>}` on the topic
   `zigbee2mqtt/<device>/set`:
   - with access to the MQTT broker:
     ```sh
     mosquitto_pub -h <broker> -u <user> -P <password> -t 'zigbee2mqtt/<device>/set' \
       -m "{\"mcu_ota\": $(cat trvfw-vX.Y.Z.ota.json)}"
     ```
   - through Home Assistant (no broker access needed; long-lived token from your HA profile → Security):
     ```sh
     HA_URL=http://homeassistant.local:8123 HA_TOKEN=<token> tools/ota_push.py trvfw-vX.Y.Z.ota.json "<device>"
     ```
3. Watch `mcu_ota_state` and `mcu_ota_progress` in HA:
   - `notified` — waiting for the valve. It sleeps, so the first block request can take up to ~1.5 min (the converter
     repeats the notification every 30 s, 3 times).
   - `transferring` — about 3 minutes for ~16 KB. The valve does not move meanwhile and the display goes off when it
     restarts into the bootloader.
   - `ok` — the new firmware starts by itself. Read `zigbee2mqtt/<device>/get` `{"mcu_version": ""}` to check: the first
     answer can be the module's cached `2.0.0`, ask again.
4. Update the valves **one at a time** — each transfer keeps the Zigbee network busy.

**If something goes wrong** the valve stays safe — the old firmware keeps running, or the bootloader waits for an image:

| You see | Meaning | Do |
|---|---|---|
| `no_response` | the valve never asked for the first block | check it is online (`last_seen`), send again |
| `stalled` | it stopped asking half way (batteries out, reset, radio) | send the same image again |
| `crc_error` | the written image does not match | send again; if it repeats, download the file again |
| `timeout` | 10 block requests in a row got no answer | send again, closer to a router if it repeats |
| `too_big` | the image does not fit (wrong file, e.g. a full `.ihx` turned into JSON) | use the `.ota.json` from the release |
| `mcu_version` `0.0.0`, display off | the bootloader is waiting (interrupted transfer, or a new firmware that failed to start 3 times) | send an image — the same one or the previous version |
| `ok` but `mcu_version` unchanged | the valve has no bootloader (`-standalone` or older than v1.1.0) | flash `trvfw-vX.Y.Z.ihx` by wire once |

Entering the bootloader by hand (home key at battery insertion) does not work yet: a firmware that runs but cannot take
an update any more can only be fixed by wire. Try every new version on one valve before the others.

#### How it works

The stock Zigbee module (TYZS5) supports Tuya MCU-OTA: it passes the image from the coordinator to the MCU block by
block and polls its parent every 250 ms while doing so. The converter implements the coordinator side: it keeps the
image in memory, sends the notification (`mcuOtaNotify`), answers each block request and publishes the result. From
source, `tools/mkota.py build/trvfw.ihx` makes the `.ota.json` (version from `src/config.h`, size, CRC32, image).

The converter re-sends the notification up to 3 times (every 30 s) until the valve asks for the first block — the
first frame to a sleeping valve can be lost. The valve stops moving during a transfer and asks again after 5 s
without an answer; 10 unanswered requests in a row end the transfer with `timeout`.

**With the bootloader** (`build/trvfw.ihx`, flashed once by wire): the firmware answers the notification, stores it in
EEPROM, stops the motor and restarts into the bootloader. The bootloader (no LCD, motor off, ~0.5 mA) fetches the image,
writes it to 0x9000–, checks CRC32 again from flash, reports the result (`mcu_ota_state`) and starts the new firmware.
The new firmware confirms itself after 2 minutes of running; three starts without the confirmation leave the valve in
the bootloader waiting for another image. If the transfer fails before the first block is written, the bootloader
returns to the old firmware. Use `build/trvfw.ota.json` (application only, from 0x9000).

**Without the bootloader** (`make standalone`, dry run): the image is received and checked (CRC32) but not written — a
safe test of the radio path, timing and battery load. Use `build/trvfw-standalone.ota.json` or any other image.
`ota_result`, `ota_time`, `ota_retries` (read, DP 54–56) show the firmware's view of the last dry run (result, seconds,
repeated block requests), sent with the link counters.

`mcu_version` (read with `zigbee2mqtt/<device>/get {"mcu_version": ""}`) returns the version of the running firmware;
`0.0.0` = the bootloader is waiting for an image.

The link counters (DP 40–44, 50–53) are sent once, with the last repeat of a calibration result (120 s), when the
module asks for the state, and after any settings write (e.g. `lcd_brightness`).

Faults never hang the firmware — the error is reported and the main loop keeps running. Without a valid calibration
the motor fault stays until `calibrate` (menu Ad). A fault is reported immediately when it appears and when it clears,
so HA history shows each one (a calibration can briefly show a fault while it hits the end stops on purpose — expected).

## When values are reported

- **State** (`valve_opening_degree`, `local_temperature`, `current_heating_setpoint`, `battery`, `fault`, `battery_mv`,
  modes, `window_detection`, `child_lock`, `boost_heating`): on every change, **every 3 s while the motor moves**, and at
  the end of each move.
- **Settings** (everything else, incl. the calibration report): after boot, after joining the network, when the Zigbee
  module asks (Z2M asks on device announce and right after pairing/configure), after every calibration and after any
  change (from HA or from the valve menu) — the menu and HA always show the same value.
- No time sync — on purpose. The firmware has no clock; schedules belong in HA.

## Better Thermostat setup

1. Add the valve to Better Thermostat with an external room temperature sensor (and a window sensor if you have one).
2. Calibration type **Direct Valve Based** — BT finds `valve_opening_degree` by name and writes the computed opening.
3. Calibration mode: **MPC v2** (plant preset auto), TPI or AI Time Based — not Aggressive.
4. Tolerance ~**0.3 °C** to limit motor moves (battery, noise).
5. Turn **child lock ON in BT** (= BT ignores setpoint changes reported by the valve), so a setpoint echo never
   overwrites the BT target.
6. Optional: `window_detection_enabled` OFF on the valve — in manual it is inactive anyway.

The valve is then in manual all the time; if HA is down longer than `failsafe_time`, it falls back to its own auto
regulation at `current_heating_setpoint`.

## Quick reference

| Property | Type | Access | Range / values | Default | Menu |
|---|---|---|---|---|---|
| `local_temperature` | numeric °C | R | — | — | |
| `current_heating_setpoint` | numeric °C | RW | 5–35, step 0.5 | 20 | + / − |
| `system_mode` | enum | RW | heat, off | heat | |
| `control_mode` | enum | RW | auto, manual, off | auto | |
| `valve_opening_degree` | numeric % | RW | 0–100 | — | 7 |
| `local_temperature_calibration` | numeric °C | RW | −9…9, step 0.1 | 0 | 1 |
| `proportional_band` | numeric °C | RW | 0.5–6, step 0.1 | 2.0 | P |
| `failsafe_time` | numeric h | RW | 0.5–12, step 0.5 | 4 | F |
| `window_detection` | binary | R | ON/OFF | — | |
| `window_detection_enabled` | binary | RW | ON/OFF | ON | 2 |
| `window_open_time` | numeric min | RW | 0–60, step 5 | 20 | 2 |
| `child_lock` | lock | RW | LOCK/UNLOCK | UNLOCK | long − |
| `auto_lock` | binary | RW | ON/OFF | OFF | 3 |
| `min_temperature` | numeric °C | RW | 5–15 | 5 | 4 |
| `max_temperature` | numeric °C | RW | 16–35 | 35 | 5 |
| `boost_heating` | binary | RW | ON/OFF | OFF | long + |
| `boost_time` | numeric s | RW | 100–900, step 100 | 300 | 6 |
| `descale_interval` | numeric d | RW | 0–14 | 7 | 8 |
| `display_flip` | binary | RW | ON/OFF | ON | 9 |
| `display_always_on` | binary | RW | ON/OFF | OFF | L |
| `lcd_brightness` | numeric | RW | 1–8 | 8 | J |
| `calibrate` | binary | W | ON | — | Ad |
| `motor_speed` | numeric % | RW | 10–90, step 10 | 90 | n |
| `stall_sensitivity` | numeric | RW | 3–10 (0.5) | 9 | |
| `stall_periods` | numeric | RW | 1–5 | 1 | |
| `autotune_min_speed` | numeric % | RW | 40–90, step 10 | 40 | U |
| `motor_autotune` | enum | RW | start / idle, running, ok, failed | idle | AU |
| `calibration_open1_time`, `calibration_close_time`, `calibration_open2_time` | numeric ms | R | — | — | |
| `calibration_speed`, `calibration_sensitivity`, `calibration_periods` | numeric | R | — | — | |
| `calibration_min_battery_mv` | numeric mV | R | — | — | |
| `calibration_result` | enum | R | ok, false_end_stop, no_end_stop | — | |
| `false_end_stops` | numeric | R | 0–255 | — | |
| `tx_lost` | numeric | R | 0–65535 | — | |
| `tx_overflow` | numeric | R | 0–65535 | — | |
| `ack_max` | numeric | R | 0–65535 | ms | |
| `ack_late` | numeric | R | 0–65535 | — | |
| `ack_seq_mismatch` | numeric | R | 0–65535 | — | |
| `rx_bad` | numeric | R | 0–65535 | — | |
| `rx_junk` | numeric | R | 0–65535 | — | |
| `module_wakes` | numeric | R | 0–65535 | — | |
| `rx_commands` | numeric | R | 0–65535 | — | |
| `ota_result` | enum | R | ok, crc_error, timeout, too_big, rejected, none | — | |
| `ota_time` | numeric | R | 0–65535 | s | |
| `ota_retries` | numeric | R | 0–65535 | — | |
| `mcu_version` | text | R (get) | e.g. `1.1.0` | — | |
| `mcu_ota_state` | enum | R | notified, transferring, ok, crc_error, timeout, too_big, rejected, stalled, no_response | — | |
| `mcu_ota_progress` | numeric | R | 0–100 | % | |
| `autotune_trace` | text | R | e.g. `#5 false_end → 70/10 try 2 up pass 1` | — | |
| `battery` | numeric % | R | 0–100 | — | |
| `battery_mv` | numeric mV | R | — | — | |
| `battery_type` | enum | RW | aa, lifepo4 | aa | b |
| `fault` | enum | R | none, stall, no_movement, sensor | none | |
