# HY368 / ZTRV-368 TRV — custom STM8 firmware

Własny firmware dla głowicy termostatycznej Moes HY368 / ZTRV-368 (Tuya `TS0601`) z MCU **STM8L052C6**.
Moduł Zigbee (Tuya EFR32) zostaje oryginalny — FW MCU rozmawia z nim protokołem Tuya MCU (55AA),
a encje w Home Assistant daje external converter Zigbee2MQTT z `z2m/`.

## Co robi
- Regulacja własna (AUTO, NTC + korekta, pasmo proporcjonalne) albo sterowanie % zaworu z HA / Better Thermostat
  (MANUAL, *Direct Valve Based*); tryb OFF; failsafe MANUAL→AUTO po ustawialnej ciszy HA (0,5–12 h).
- Kalibracja 3-fazowa (czas zamykania i otwierania osobno), wykrywanie krańca z back-EMF (PC2), prędkość silnika 10–90 %.
- Menu na głowicy (korekta, okno, auto-blokada, min/max, BOOST, odkamienianie, obrót ekranu, jasność, typ baterii AA/LiFePO4, …),
  wszystkie ustawienia także z HA.
- Active-halt (RTC/LSE, wybudzanie przyciskami i z modułu), raporty pozycji w trakcie ruchu.

## Sprzęt — czy moja głowica pasuje?
Tylko płytki z **48-pinowym STM8L052C6** (4 pola SWIM: VDD, SWIM, GND, RST). Płytki **V8.1-20220516 `HY368MB-RT-VB-ZBT`**
mają 64-pinowy MCU innego producenta (nie STM8) — **nie pasują**. Poszlaka bez otwierania: Z2M → *About* → „MCU module”
(u autora: 1.0.3 / 1.0.8 / 1.1.8 / 2.0.0 = STM8; 0.0.1 / 1.1.12 = V8.1). Nazwa `_TZE200_…` płytki nie wskazuje.

## Budowa i wgranie
Wymaga [SDCC](https://sdcc.sourceforge.net/) i [stm8flash](https://github.com/vdudouyt/stm8flash), programator ST-Link V2 (SWIM),
głowica zasilana z baterii (bez 3,3 V z ST-Linka).

```sh
make clean && make
stm8flash -c stlinkv2 -p stm8l052c6 -s opt -r opt_backup.bin     # najpierw kopia
stm8flash -c stlinkv2 -p stm8l052c6 -s flash -r stock_backup.bin
stm8flash -c stlinkv2 -p stm8l052c6 -w build/trvfw.ihx
stm8flash -c stlinkv2 -p stm8l052c6 -R
```
Uśpiona głowica nie odpowiada na SWIM — przed odczytem/zapisem dotknąć przycisku (albo `display_always_on` ON z HA).
Po pierwszym wgraniu głowica sama się kalibruje; potem parowanie z menu (PA).

## Zigbee2MQTT
`z2m/trv_stm8.js` — external converter (Z2M 2.x, zigbee-herdsman-converters 26.x), mapa DP w `z2m/README.md`.

## Uwagi
Projekt hobbystyczny, bez gwarancji — wgranie kasuje oryginalny firmware MCU (zrób kopię). Kod producenta nie jest
częścią repozytorium.
