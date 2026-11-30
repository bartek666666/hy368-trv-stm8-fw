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
| `motor_speed` | read/write | 10–90 %, step 10 | 90 % | n | Motor PWM duty. Lower = quieter, slower, weaker closing force. Too low (≈ 30 % on some valves) may stop before the end and look like an end stop. A change starts a calibration 5 s later (so dragging the HA slider does not start several). |
| `stall_sensitivity` | read/write | 3–30 samples | 9 | — | End stop = this many consecutive "motor stopped" samples (back-EMF). Higher = stronger final press, lower = earlier stop. |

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

Faults never hang the firmware — the error is reported and the main loop keeps running. Without a valid calibration
the motor fault stays until `calibrate` (menu Ad). A fault is reported immediately when it appears and when it clears,
so HA history shows each one (a calibration can briefly show a fault while it hits the end stops on purpose — expected).

## When values are reported

- **State** (`valve_opening_degree`, `local_temperature`, `current_heating_setpoint`, `battery`, `fault`, `battery_mv`,
  modes, `window_detection`, `child_lock`, `boost_heating`): on every change, **every 3 s while the motor moves**, and at
  the end of each move.
- **Settings** (everything else): after boot, when the Zigbee module asks, and after any change (from HA or from the
  valve menu) — the menu and HA always show the same value.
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
| `stall_sensitivity` | numeric | RW | 3–30 | 9 | |
| `battery` | numeric % | R | 0–100 | — | |
| `battery_mv` | numeric mV | R | — | — | |
| `battery_type` | enum | RW | aa, lifepo4 | aa | b |
| `fault` | enum | R | none, stall, no_movement, sensor | none | |
