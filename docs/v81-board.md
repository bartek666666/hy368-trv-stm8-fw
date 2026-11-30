# V8.1 board (`HY368MB-RT-VB-ZBT V8.1-20220516`) — unidentified MCU

Newer HY368 / ZTRV-368 valves ship with this board. Housing, LCD (TM16xx flex), motor and gearbox are the same as on the
STM8 board (V3.2) and are interchangeable, but the MCU is a different, **unmarked 64-pin LQFP** chip — this firmware
does **not** run on it. If you know what it is, please open an issue.

![V8.1 board](board-v81-unsupported.jpg)

## Known pins (continuity tester, batteries out)

![V8.1 MCU known pins](v81-mcu-pins.png)

| MCU pin | Function | Connected to |
|---|---|---|
| 1 | VDD — the only VDD pin | pad **V** (also ~0.77 V diode drop to every I/O — a supply pin, not SWIM) |
| 2 | RESET | pad **R** (pulling it low blanks the display) |
| 5, 6 | 32.768 kHz crystal | **X1** |
| 22, 64 | GND — the only GND pins (full sweep with pad G) | pad **G** |
| 63 | programming line | pad 2 (unlabeled) via **R90 ≈ 100 Ω** |
| 62 | programming line | pad 3 (unlabeled) via a resistor |

Numbering: pin 1 next to the dot (printed "1°" on the PCB), counter-clockwise, 16 pins per side; confirmed by pad R
beeping with pin 2. The 5-pad header **V · 2 · 3 · G · R** (VDD, two lines, GND, RESET) looks like a vendor
In-Circuit-Programming interface (data + clock), as used by many 8-bit LCD MCUs.

## What was tried

| Attempt | Result |
|---|---|
| ST-Link V2 **SWIM** on pads 2, 3 and V (`stm8flash -p stm8l052c6` / `stm8l052r8`) | `SWIM error 0x04` — no response; RESET works (display blanks) |
| SWIM wire on pad **V** | ST-Link dropped off USB — pad V is VDD, **don't** |
| ST-Link V2 **SWD** (OpenOCD 0.12, `hla_swd`, 100 kHz, both SWDIO/SWCLK orders, with and without `connect_assert_srst`) | `unable to connect to the target` |
| Zigbee side | reports `_TZE200_cpmgn2cf` / `_TZE200_znlqjmih`, MCU module FW `0.0.1` / `1.1.12` |

## Ruled out by datasheet pinout (VDD 1, RESET 2, XTAL 5/6, GND 22/64, ICP 62/63)

| Candidate (LQFP64) | Why not |
|---|---|
| ST STM8L052R8 | GND on 9/10/31/56; pin 22 = PE4, pin 64 = PE7 |
| XHSC/HDSC HC32L136 | RESET on pin 7 |
| Nuvoton ML51 / ML54 / ML56 | pin 64 is a port pin |
| Holtek HT67F (30/40/50/60, 60A/70A, 2350–2390, 2362, 2372, 4892, 5650/60) | ICPDA/ICPCK on pins 3/4, no reset pin |
| TI MSP430FR4133 | XT 6/7, DVSS 8, DVCC 9, RST 10 |
| TI MSP430F41x (F413…F417, 64 PM) | DVCC on pin 1 matches, but XIN/XOUT 8/9, RST/NMI 58, pin 64 = AVCC (supply, ours is GND) |
| TI MSP430F4152 (64 PM) | DVCC 7, XIN/XOUT 8/9, RST/NMI 58, AVCC 64 |
| TI MSP430FR6972 (FR6xx LCD, 64 PM) | LFXIN/LFXOUT 51/52, TEST 22, RST 23 |
| TI MSP430F67xx | no 64-pin package (80/100 only) |
| TI MSP430F5510 (64 RGC = QFN only) | RST/NMI 64, TEST 63, XIN/XOUT 12/13, DVCC 15, DVSS 16; no LCD driver; QFN, ours has leads (LQFP) |
| Renesas RL78/L12 | TOOL0 5, RESET 6, XT 7/8 |
| Hycon HY11P13 | RST on pin 1, VDD on 41 |
| Fudan FM33LG0x6 | NRST on pin 1, XT32K on 48/49 |

Not checked (no public LQFP64 pin table found): SinoWealth SH79F (4-wire JTAG anyway), CMS / BAT32, Sonix SN8F,
Chipsea, Zhongying, Fremont, Megawin.

## Workaround
Move a 48-pin STM8 board (flashed with this firmware) into the V8.1 housing — everything else fits.
