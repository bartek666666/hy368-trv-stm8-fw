# Using the valve without Zigbee2MQTT

Everything below works on the valve alone — no Zigbee network, no HA. The valve then runs its built-in thermostat
(auto mode) from its own NTC sensor. Every setting from the menu is also available from HA
([zigbee2mqtt.md](zigbee2mqtt.md)), and both always show the same value.

## Keys

Three touch keys: **−**, **+** and **⌂** (house / MODE). The display is normally off; touching any key wakes it, and it
switches off again after 10 s without touching (fading out gradually at high brightness).

| Key | Short touch | Long touch (3 s) |
|---|---|---|
| **⌂** | toggle the display between **setpoint** and **room temperature** (works when locked) | open the **settings menu** |
| **+** | wake → setpoint; on the setpoint screen: **+0.5 °C** | **BOOST** on (valve 100 % for the boost time) |
| **−** | wake → setpoint; on the setpoint screen: **−0.5 °C** | **child lock** on/off (works when locked) |

- The first touch of + or − only wakes the display (shows the setpoint); the next ones change it.
- While the setpoint is being changed, the **SET** icon is lit. The new setpoint is saved when the display switches off.
- The setpoint stays within the limits set in menu 4 / 5 (default 5–35 °C).
- **+ / − in OFF mode** switches the valve back to auto.
- **Any short touch stops BOOST.**
- **Locked** (key icon): +, − and long ⌂ only flash the key icon; short ⌂ and long − (unlock) still work.
- In **manual** mode (valve position set from HA / Better Thermostat) the setpoint can be changed, but it is used only
  when the valve falls back to auto (failsafe).

## Display

| Shown | Meaning |
|---|---|
| e.g. `21.5` °C | setpoint or room temperature (⌂ toggles) |
| `OFF` | valve in OFF mode (closed) |
| `E1` | motor fault — blocked pin / valve stuck / no movement; retried automatically every 10 s |
| `E2` | temperature sensor fault (NTC open / short) |
| `E3` | ping-pong — false end stops in a row made the valve jump between open and closed; after one automatic recalibration it stops and waits: run **Ad** or **AU** (best with higher sensitivity / speed) |
| `Ad 1` / `Ad 2` / `Ad 3` | calibration in progress (closing / opening / closing again) |
| `AU 1` / `AU 2` / `AU 3` | motor auto-tune in progress (each try is a calibration) |
| `od` | unjam in progress (3 s closing at full power, then `--` + ⌂ going to the open end stop) |
| `--` + ⌂ | going to the open end stop (reference position) after power-up |

| Icon | Meaning |
|---|---|
| AUTO | built-in regulation active (auto mode) |
| valve | motor moving |
| window | open window detected, valve closed |
| BOOST | BOOST running |
| key | keys locked |
| network | joined to a Zigbee network |
| low battery (blinking) | battery below 15 % |
| SET | setpoint being changed / settings menu |

## Settings menu

Long **⌂** opens the menu (SET icon; the small digit or letter on the right is the item).
**Short ⌂** = next item, **+ / −** = change the value. **Long ⌂** or **10 s without touching** = save and exit. After the
last item the menu closes.

| Item | Setting | Values | Default |
|---|---|---|---|
| **1** | temperature offset (added to the NTC reading) | −9.0…+9.0 °C, step 0.5 | 0 |
| **2** | open window: how long the valve stays closed | `--` (off), 5–60 min, step 5 | 20 min |
| **3** | auto lock after 10 min without touching | 0 / 1 | 0 |
| **4** | minimum setpoint | 5–15 °C | 5 °C |
| **5** | maximum setpoint | 16–35 °C | 35 °C |
| **6** | BOOST duration, ×10 s | 10–90 (= 100–900 s) | 30 (300 s) |
| **7** | current valve position % | view only | — |
| **8** | anti-calcification: full stroke every N days | `--` (off), 1–14 | 7 |
| **9** | rotate display 180° | 0 / 1 | 1 |
| **L** | display always on (diagnostics / flashing; drains the battery) | 0 / 1 | 0 |
| **J** | display brightness | 1–8 | 8 |
| **b** | battery type: `A` = 2× AA alkaline, `L` = LiFePO4 (sets the % curve and low-battery level) | A / L | A |
| **F** | failsafe: hours without HA before manual → auto (`.5` icon = half hour) | 0.5–12 h | 4 h |
| **n** | motor speed % (lower = quieter, weaker closing force) | 10–90, step 10 | 90 |
| **P** | proportional band: °C below setpoint = valve 100 % | 0.5–6.0 °C, step 0.5 | 2.0 |
| **A** | factory reset: change `88` → `00` with + / −, then short ⌂ | — | — |
| **Ad** | calibration: + / − shows `1`, then short ⌂ starts it | — | — |
| **od** | unjam a seized pin (every move stops right after it starts): + / − shows `1`, then short ⌂ — 3 s closing at full power without end-stop detection, then back to the open end stop | — | — |
| **U** | auto-tune minimum motor speed % (raise it if the auto-tuned valve does not close tightly) | 40–90, step 10 | 40 |
| **AU** | motor auto-tune (from 90 % down to **U**: quietest speed that still closes fully): + / − shows `1`, then short ⌂ starts it | — | — |
| **PA** | Zigbee pairing: + / − shows `1`, then short ⌂ (network icon blinks) | — | — |

- A changed motor speed (**n**) starts a calibration when the menu closes (the stroke time depends on the speed).
- Factory reset restores all defaults above and recalibrates; it does not leave the Zigbee network.

## Power-up and calibration

1. All segments on for 2 s (display test).
2. `Ad 5` … `Ad 1` countdown — time to mount the valve on the radiator.
3. **Not calibrated yet** (first start after flashing, after a factory reset): full calibration `Ad 1` → `Ad 2` →
   `Ad 3` — opens to the end stop, closes fully (measures the closing time = stroke), opens again (measures the opening
   time).
   **Calibrated:** `--` + ⌂ — retracts the pin to the open end stop (reference position), then goes to the target. The
   pin is retracted after every battery insert, so the valve can be mounted without force.
4. Display off; the valve regulates.

Calibrate again (menu **Ad**) after moving the valve to another radiator. End stops are detected from the motor
back-EMF; if the motor stops before the end at low speed (menu **n** ≈ 30 % on some valves), raise the speed.
Calibration also runs automatically every N days (menu **8**), together with the anti-calcification stroke.

Menu **AU** (or `motor_autotune` in HA) picks the motor settings for you, only when asked: it tries speed from menu **U** (default 40 %) up to 90 %; at each speed
sensitivity starts at 7.5 and moves in 0.5 steps up (false end stop) or down (end stop not found); past 9.5 it requires the end stop to last 2, then 3 PWM
periods (a valve that sticks on the way). It keeps the first set where two calibrations in a row succeed with strokes within 10 %. If none works, the previous
settings come back. Usually a few minutes, worst case ~45 min; opening the menu cancels it.

## Built-in regulation (auto mode)

- The valve opens proportionally to how far the room is below the setpoint: at the setpoint 0 %, at
  setpoint − P (menu **P**) 100 %. Dead band ±0.2 °C; moves smaller than 5 % are skipped to save the battery.
- Temperature is read every 10 s from the valve's own NTC plus the offset (menu **1**). The valve sits on the
  radiator, so it reads warmer than the room — use the offset, or an external sensor through HA / Better Thermostat.
- **Open window:** a drop of ≥ 1.0 °C within 3 minutes closes the valve (window icon). It resumes when the
  temperature rises 0.3 °C above the lowest value or after the time from menu **2**. Auto mode only.
- **BOOST** (long +): valve 100 % for the time from menu **6**, then back to the previous state.

## Pairing

Menu **PA** → `1` → short ⌂. The network icon blinks while pairing and stays on when joined. In Zigbee2MQTT, enable
*Permit join* first and load the external converter ([z2m/README.md](../z2m/README.md)).
