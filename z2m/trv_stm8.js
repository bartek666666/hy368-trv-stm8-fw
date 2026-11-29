// Zigbee2MQTT external converter — głowica TRV na własnym FW (STM8L052 reflash).
// Moduł radiowy pozostaje oryginalny (Tuya EFR32, modelID TS0601), więc wpinamy się
// pod protokół Tuya MCU (55AA). Mapowanie DP = 1:1 z fw/src/uart_tuya.h.
//
// Zgodność: Z2M 2.14 / zigbee-herdsman-converters 26.x (API: tuya.fz/tz, modernExtend.tuyaBase).
//
// manufacturerName = "_TZE200_" + PID zgłaszany przez MCU w product info (CMD 0x01).
// FW wysyła PID "trvstm8d" (oryginał: "ckud7u2l"), więc fingerprint nie łapie produkcyjnych
// głowic (_TZE200_cwnjrr72 / _cpmgn2cf / _ckud7u2l / _znlqjmih).

const exposes = require('zigbee-herdsman-converters/lib/exposes');
const tuya = require('zigbee-herdsman-converters/lib/tuya');
const e = exposes.presets;
const ea = exposes.access;

// --- enumy zgodne z FW ---
// DP_MODE (10): 0=AUTO (termostat autonomiczny), 1=MANUAL_POS (% otwarcia)
// DP_FAULT (5): 0=OK, 1=stall nieoczekiwany (E1), 2=brak ruchu (E3)

const definition = {
    fingerprint: tuya.fingerprint('TS0601', ['_TZE200_trvstm8d']),
    model: 'TRV_STM8_DIY',
    vendor: 'DIY',
    description: 'Głowica TRV na własnym firmware STM8L052 (reflash)',
    // datapoints + magic packet + zapytanie o stan po announce; bez synchronizacji czasu
    // (FW bezczasowy, harmonogram po stronie HA/Better Thermostat)
    extend: [tuya.modernExtend.tuyaBase({dp: true, queryOnDeviceAnnounce: true})],
    exposes: [
        // regulacja: setpoint + temperatura lokalna + tryb
        e.climate()
            .withLocalTemperature(ea.STATE)
            .withSetpoint('current_heating_setpoint', 5, 35, 0.5, ea.STATE_SET)
            .withSystemMode(['auto', 'manual'], ea.STATE_SET,
                'auto = termostat (reguluje sam); manual = sterowanie % otwarcia'),
        // nazwa 'valve_opening_degree' -> Better Thermostat rozpoznaje to jako TRV ze
        // sterowaniem zaworem (tryb "Direct Valve Based") i pisze tu wyliczony % (TPI/MPC).
        e.numeric('valve_opening_degree', ea.STATE_SET)
            .withUnit('%').withValueMin(0).withValueMax(100)
            .withDescription('Pozycja zaworu 0-100% (główny kanał dla Better Thermostat Direct Valve Based)'),
        e.numeric('local_temperature_calibration', ea.STATE_SET)
            .withUnit('°C').withValueMin(-9).withValueMax(9).withValueStep(0.1)
            .withDescription('Korekta temperatury (wspólna z menu 1 głowicy, zapisywana w pamięci)'),
        e.numeric('proportional_band', ea.STATE_SET)
            .withUnit('°C').withValueMin(0.5).withValueMax(6).withValueStep(0.1)
            .withDescription('Pasmo regulatora w trybie auto: tyle °C poniżej nastawy = zawór 100% (menu P)'),
        e.binary('calibrate', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Wyzwól rekalibrację skoku (bez restartu)'),
        e.enum('fault', ea.STATE, ['none', 'stall', 'no_movement', 'sensor'])
            .withDescription('Stan błędu: stall/no_movement = E1 (silnik), sensor = E2 (NTC)'),
        e.child_lock(),
        e.binary('boost_heating', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('BOOST: zawór 100% na czas boost_time'),
        e.binary('window_detection', ea.STATE, 'ON', 'OFF')
            .withDescription('Wykryto otwarte okno (zawór zamknięty) — detekcja po spadku temperatury'),
        e.numeric('window_open_time', ea.STATE_SET)
            .withUnit('min').withValueMin(0).withValueMax(60).withValueStep(5)
            .withDescription('Okno: czas zamknięcia zaworu, 0 = detekcja wyłączona (menu 2)'),
        e.binary('auto_lock', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Auto-blokada klawiatury po 10 min bez obsługi (menu 3)'),
        e.numeric('min_temperature', ea.STATE_SET)
            .withUnit('°C').withValueMin(5).withValueMax(15).withValueStep(1)
            .withDescription('Minimalna nastawa (menu 4)'),
        e.numeric('max_temperature', ea.STATE_SET)
            .withUnit('°C').withValueMin(16).withValueMax(35).withValueStep(1)
            .withDescription('Maksymalna nastawa (menu 5)'),
        e.numeric('boost_time', ea.STATE_SET)
            .withUnit('s').withValueMin(100).withValueMax(900).withValueStep(100)
            .withDescription('Czas BOOST (menu 6)'),
        e.numeric('descale_interval', ea.STATE_SET)
            .withUnit('d').withValueMin(0).withValueMax(14).withValueStep(1)
            .withDescription('Odkamienianie: pełny ruch zaworu co N dni, 0 = wyłączone (menu 8)'),
        e.binary('display_flip', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Obrót ekranu o 180° (menu 9)'),
        e.binary('display_always_on', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Ekran stale włączony — diagnostyka, zużywa baterię (menu L)'),
        e.numeric('motor_speed', ea.STATE_SET)
            .withUnit('%').withValueMin(60).withValueMax(90).withValueStep(10)
            .withDescription('Prędkość silnika (wypełnienie PWM); mniej = ciszej i słabszy docisk; zmiana = kalibracja (menu n)'),
        e.numeric('stall_sensitivity', ea.STATE_SET)
            .withValueMin(3).withValueMax(30).withValueStep(1)
            .withDescription('Kraniec = tyle kolejnych próbek zatrzymania silnika (domyślnie 9); więcej = mocniejszy docisk'),
        e.battery(),
        e.numeric('battery_mv', ea.STATE).withUnit('mV')
            .withDescription('Napięcie baterii (próg PVD, schodkowo)'),
    ],
    meta: {
        // [dpid, 'property', valueConverter] — zgodne z uart_tuya.h
        tuyaDatapoints: [
            [1, 'valve_opening_degree', tuya.valueConverter.raw],          // DP_POSITION % (BT Direct Valve)
            [2, 'local_temperature', tuya.valueConverter.divideBy10],      // DP_LOCAL_TEMP ×10
            [3, 'current_heating_setpoint', tuya.valueConverter.divideBy10],// DP_TARGET ×10
            [4, 'battery', tuya.valueConverter.raw],                       // DP_BATTERY %
            [5, 'fault', tuya.valueConverterBasic.lookup({                 // DP_FAULT
                none: 0, stall: 1, no_movement: 2, sensor: 3})],
            [6, 'calibrate', tuya.valueConverter.onOff],                  // DP_CALIBRATE
            [7, 'stall_sensitivity', tuya.valueConverter.raw],            // DP_STALL_SENS
            [8, 'battery_mv', tuya.valueConverter.raw],                   // DP_BATT_MV
            [9, 'local_temperature_calibration', tuya.valueConverter.divideBy10], // DP_OFFSET ×10
            [10, 'system_mode', tuya.valueConverterBasic.lookup({         // DP_MODE (enum)
                auto: tuya.enum(0), manual: tuya.enum(1)})],
            [11, 'proportional_band', tuya.valueConverter.divideBy10],    // DP_PBAND ×10
            // DP bool: FW raportuje typ 0x01 -> fz daje true/false, stąd onOff / lockUnlock
            [12, 'window_detection', tuya.valueConverter.onOff],          // DP_WINDOW (report)
            [13, 'window_open_time', tuya.valueConverter.raw],            // DP_WIN_TIME [min]
            [16, 'child_lock', tuya.valueConverter.lockUnlock],           // DP_CHILD_LOCK
            [17, 'boost_heating', tuya.valueConverter.onOff],             // DP_BOOST
            [18, 'auto_lock', tuya.valueConverter.onOff],                 // DP_AUTOLOCK
            [19, 'min_temperature', tuya.valueConverter.raw],             // DP_SP_MIN °C
            [20, 'max_temperature', tuya.valueConverter.raw],             // DP_SP_MAX °C
            [21, 'boost_time', tuya.valueConverter.raw],                  // DP_BOOST_T s
            [22, 'descale_interval', tuya.valueConverter.raw],            // DP_DESCALE dni
            [23, 'display_flip', tuya.valueConverter.onOff],              // DP_FLIP
            [24, 'display_always_on', tuya.valueConverter.onOff],         // DP_LCD_ON
            [25, 'motor_speed', tuya.valueConverter.raw],                 // DP_SPEED %
        ],
    },
};

module.exports = definition;
