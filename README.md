# HY368 / ZTRV-368 TRV — custom STM8 firmware

[![Release](https://img.shields.io/github/v/release/bartek666666/hy368-trv-stm8-fw)](https://github.com/bartek666666/hy368-trv-stm8-fw/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)
![MCU](https://img.shields.io/badge/MCU-STM8L052C6-03234B)
![Zigbee2MQTT](https://img.shields.io/badge/Zigbee2MQTT-2.x-FFC135)

<p align="center">
  <img src="docs/valve.jpg" alt="Moes HY368 / ZTRV-368 radiator valve" width="300">
</p>

Custom firmware for the Moes HY368 / ZTRV-368 thermostatic radiator valve (Tuya `TS0601`) with an **STM8L052C6** MCU.
The Zigbee module (Tuya EFR32) stays stock — the MCU firmware talks to it over the Tuya MCU serial protocol (55AA),
and a Zigbee2MQTT external converter in `z2m/` exposes the entities to Home Assistant.

## Features
- Built-in regulation (AUTO: NTC + offset, proportional band) or valve-position control from HA / Better Thermostat
  (MANUAL, *Direct Valve Based*); OFF mode; failsafe MANUAL→AUTO after a configurable HA silence (0.5–12 h).
- 3-phase calibration (separate closing and opening times), end-stop detection from motor back-EMF (PC2),
  motor speed 10–90 %.
- Motor auto-tune (speed / end-stop sensitivity, from 90 % down to a set minimum), ping-pong detection (false end stops
  in a row → recalibration, then `E3`), unjam for a seized valve pin.
- On-device menu (offset, open window, auto lock, min/max setpoint, BOOST, anti-calcification, display flip, brightness,
  battery type AA/LiFePO4, …) — every setting is also available from HA.
- Active-halt low-power mode (RTC/LSE, wake-up from touch keys and from the Zigbee module), position reports while moving.

## Documentation
- **[Using the valve](docs/device-usage.md)** — keys, display, settings menu, calibration, built-in regulation (no Zigbee needed).
- **[Zigbee2MQTT / Home Assistant](docs/zigbee2mqtt.md)** — every exposed property: range, default, behaviour; Better Thermostat setup.
- **[Hardware](docs/hardware.md)** — pinout, flashing wiring, board photos; **[V8.1 board](docs/v81-board.md)** (unsupported).

## Hardware — does my valve fit?
Only boards with the **48-pin STM8L052C6** (e.g. V3.2-20200709, V4.0-20201124; 4 pads **V S G R** = VDD, SWIM, GND, RST). **V8.1-20220516 `HY368MB-RT-VB-ZBT`**
boards use a 64-pin MCU from another vendor (not STM8) — **not supported**. Hint without opening the valve:
Z2M → *About* → "MCU module" version (author's units: 1.0.3 / 1.0.8 / 1.1.8 / 2.0.0 = STM8; 0.0.1 / 1.1.12 = V8.1).
The `_TZE200_…` manufacturer name does **not** identify the board. When in doubt, count the MCU pins: 48 = OK, 64 = no.

Pinout, wiring and board photos: **[docs/hardware.md](docs/hardware.md)** · unidentified V8.1 MCU: **[docs/v81-board.md](docs/v81-board.md)** (help welcome).

| Supported: V3.2 (STM8L052C6) | Supported: V4.0 (STM8L052C6) | Not supported (V8.1, 64-pin) |
|---|---|---|
| ![V3.2 board](docs/board-v32-stm8.jpg) | ![V4.0 board](docs/board-v40-stm8.jpg) | ![V8.1 board](docs/board-v81-unsupported.jpg) |

![STM8L052C6 pinout](docs/stm8l052c6-pinout.png)

## Build and flash
Prebuilt firmware, the Z2M converter and the Android APK: **[Releases](https://github.com/bartek666666/hy368-trv-stm8-fw/releases)**
(what changed: [CHANGELOG.md](CHANGELOG.md)).

Requires [SDCC](https://sdcc.sourceforge.net/), [stm8flash](https://github.com/vdudouyt/stm8flash) and an ST-Link V2
(SWIM). Power the board either from the ST-Link 3.3 V (batteries out — fine for flashing, too weak for the motor) or from
the batteries (ST-Link 3.3 V unconnected) — see [docs/hardware.md](docs/hardware.md).

```sh
make clean && make
stm8flash -c stlinkv2 -p stm8l052c6 -s opt -r opt_backup.bin      # back up first
stm8flash -c stlinkv2 -p stm8l052c6 -s flash -r stock_backup.bin
stm8flash -c stlinkv2 -p stm8l052c6 -w build/trvfw.ihx
stm8flash -c stlinkv2 -p stm8l052c6 -R
```
A sleeping valve does not answer SWIM — touch a key right before reading/writing (or turn `display_always_on` ON from HA).
After the first flash the valve calibrates itself; then pair it from the menu (PA).

`build/trvfw.ihx` contains a small **bootloader** (0x8000–0x8FFF) and the firmware (0x9000–): after this one wired flash
the next versions can go over Zigbee (see *Firmware update over Zigbee* below). `make standalone` builds the firmware
alone at 0x8000 (`build/trvfw-standalone.ihx`, no bootloader, OTA dry run only).

![SWIM wiring](docs/swim-wiring.png)

### Flashing from Android
`android/` — **STM8 SWIM Flasher**, an Android app (no root) that backs up and flashes the valve with an ST-Link V2
connected through USB OTG; it can also wake the valve via MQTT (`display_always_on`). See
[android/README.md](android/README.md). The app is a port of stm8flash's ST-Link code and is licensed GPL-2.0-or-later
(the rest of this repository is MIT).

<p align="center">
  <img src="docs/flashing-wired.jpg" alt="Valve with batteries out, ST-Link wired to the V S G R pads" width="380">
  <img src="docs/flashing-phone.jpg" alt="STM8 SWIM Flasher on a phone after a verified write" width="190">
  <img src="android/docs/screenshot-en.png" alt="STM8 SWIM Flasher main screen" width="300">
</p>

## Zigbee2MQTT
`z2m/trv_stm8.js` — external converter (Z2M 2.x, zigbee-herdsman-converters 26.x); datapoint map in `z2m/README.md`.

### Firmware update over Zigbee (experimental)
The stock Zigbee module supports Tuya MCU-OTA, so a valve flashed once with `build/trvfw.ihx` (bootloader included)
takes new firmware from Zigbee2MQTT: `make` → `build/trvfw.ota.json` → publish it as `{"mcu_ota": …}` to
`zigbee2mqtt/<device>/set` (`tools/ota_push.py` does it through Home Assistant). The firmware stores the request and
restarts into the bootloader, which fetches the image block by block (48 B), checks CRC32 and starts it. A new image
that does not run for 2 minutes three times in a row leaves the valve in the bootloader, waiting for another image;
a transfer cut off half way (e.g. batteries out) leaves the bootloader waiting, and sending the image again finishes it.
Tested on one valve: interrupted transfer, a hanging image and the trial start all recovered over Zigbee. Entering the
bootloader by hand (home key at battery insertion) does not work yet — the touch front end does not see the key that
early — so a firmware with a broken update path can only be fixed by wire. Coming from v1.0.x: flash
`trvfw-v1.1.0.ihx` once by wire (calibration, settings and pairing stay in EEPROM), later versions go over Zigbee. Details:
[docs/zigbee2mqtt.md](docs/zigbee2mqtt.md#mcu-firmware-update-ota-experimental).

## Notes
Hobby project, no warranty — flashing erases the stock MCU firmware (make a backup). No vendor code is included in
this repository. Source comments are mostly in Polish. `probe/` holds the small test programs used while
reverse-engineering the board (pins, LCD, stall detection) — kept for reference.

## License
MIT — see [LICENSE](LICENSE), except `android/` (GPL-2.0-or-later, see [android/LICENSE](android/LICENSE)).
