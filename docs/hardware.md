# Hardware

## Supported boards: STM8L052C6 (48 pins), e.g. V3.2-20200709 and V4.0-20201124 `HY368MB-RT-VB-ZBT`

| V3.2-20200709 | V4.0-20201124 |
|---|---|
| ![V3.2 board with STM8L052C6](board-v32-stm8.jpg) | ![V4.0 board with STM8L052C6](board-v40-stm8.jpg) |

Programming pads **V S G R** = VDD · SWIM · GND · RST.


![STM8L052C6 pinout as used by the firmware](stm8l052c6-pinout.png)

| Function | MCU pin | Port | Notes |
|---|---|---|---|
| SWIM (programming) | 1 | PA0 | to the SWIM programming pad |
| RESET | 2 | NRST | to the RST programming pad |
| UART TX → Zigbee module | 3 | PA2 | USART1 remapped (SYSCFG_RMPCR1), 9600 8N1 |
| UART RX ← Zigbee module | 4 | PA3 | |
| LCD board power enable | 5 | PA4 | HIGH = LCD powered |
| Motor H-bridge IN0…IN3 | 14–17 | PE0–PE3 | PE0+PE1 extend the pin (close), PE2+PE3 retract (open) |
| Motor bridge enable | 47 | PE6 | |
| Stall sense (back-EMF) | 41 | PC2 | sampled in the PWM off-window |
| LCD driver STB / CLK / DIO | 21 / 22 / 23 | PD1 / PD2 / PD3 | TM16xx-family serial driver on the LCD flex |
| Touch key MODE (house) / + / − | 32 / 33 / 34 | PF0 / PD4 / PD5 | digital, active low, internal pull-up |
| Wake → Zigbee module | 30 | PB6 | falling edge wakes the module before TX |
| Wake ← Zigbee module | 31 | PB7 | EXTI7, module pulls low before sending |
| NTC (ADC1_IN3) | 46 | PC7 | |
| NTC divider power | 48 | PE7 | HIGH only while sampling |
| VDD / GND | 10, 11, 39 / 9, 40 | | batteries feed VDD through a diode (~0.19 V drop) |

## Flashing wiring

![ST-Link V2 SWIM wiring](swim-wiring.png)

![Valve with batteries out, ST-Link wired to the pads](flashing-wired.jpg)

On the V3.2 / V4.0 boards: ST-Link **SWIM → S**, **RST → R**, **GND → G**, and power either way:

- **A — from the ST-Link:** batteries out, ST-Link **3.3 V → V**. Enough to read and flash (clones give ~2.9 V);
  not enough to drive the motor (no calibration test in this mode).
- **B — from the batteries:** batteries in, **V** left unconnected. Needed to test the motor right after flashing.
- Do not use both at once. Never connect the ST-Link **5 V**.
- A sleeping MCU (active-halt) does not answer SWIM — touch a key right before `stm8flash`.
- Always read a backup first (`-s opt`, `-s flash`, `-s eeprom`).

## Unsupported board: V8.1-20220516 `HY368MB-RT-VB-ZBT` (64 pins)

![V8.1 board — 64-pin non-STM8 MCU](board-v81-unsupported.jpg)

Same housing, LCD and gearbox (parts are interchangeable with the STM8 board), but a different, unmarked 64-pin MCU:
VDD on pin 1, RESET on pin 2, 32.768 kHz crystal on pins 5/6, GND on pins 22 and 64, two programming lines on pins 62/63
(via ~100 Ω). It answers neither SWIM nor ARM SWD. Ruled out by datasheet comparison: STM8L052R8, HC32L136,
Nuvoton ML51/54/56, Holtek HT67F, TI MSP430FR4133, Renesas RL78/L12, Hycon HY11P13, Fudan FM33LG0.

Workaround: move a 48-pin STM8 board (with this firmware) into the V8.1 housing.

Full details — known pins, what was tried, ruled-out MCUs: **[v81-board.md](v81-board.md)**.

## Telling the boards apart without opening

Z2M → device → *About* → *Software build ID* → "MCU module" version (re-configure the device if empty).
Observed on the author's 18 valves — a heuristic, not documentation:

| MCU module | Board |
|---|---|
| 1.0.3, 1.0.8, 1.1.8, 2.0.0 | STM8L052C6 ✅ |
| 0.0.1, 1.1.12 | V8.1 ❌ |

The `_TZE200_…` manufacturer name does **not** identify the board (`_TZE200_cpmgn2cf` exists on both).
