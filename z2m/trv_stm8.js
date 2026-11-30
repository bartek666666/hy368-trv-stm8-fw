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
// DP_MODE (10): 0=AUTO (termostat autonomiczny), 1=MANUAL_POS (% otwarcia), 2=OFF (zawór zamknięty);
//   zapis 3 = „heat”: wyjście z OFF do AUTO, inaczej bez zmian (heat od BT nie wybija trybu ręcznego)
// DP_FAULT (5): 0=OK, 1=stall nieoczekiwany (E1), 2=brak ruchu (E3)

// climate system_mode dla HA / Better Thermostat: heat/off (HA nie zna 'manual')
const systemMode = {
    from: (v) => (v === 2 ? 'off' : 'heat'),
    to: (v) => (v === 'off' ? tuya.enum(2) : tuya.enum(3)),
};
const controlMode = tuya.valueConverterBasic.lookup({auto: tuya.enum(0), manual: tuya.enum(1), off: tuya.enum(2)});

const definition = {
    fingerprint: tuya.fingerprint('TS0601', ['_TZE200_trvstm8d']),
    model: 'TRV_STM8_DIY',
    vendor: 'DIY',
    description: 'Radiator valve (TRV) with custom STM8L052 firmware',
    // datapoints + magic packet + zapytanie o stan po announce; bez synchronizacji czasu
    // (FW bezczasowy, harmonogram po stronie HA/Better Thermostat)
    extend: [tuya.modernExtend.tuyaBase({dp: true, queryOnDeviceAnnounce: true})],
    exposes: [
        // regulacja: setpoint + temperatura lokalna + tryb
        e.climate()
            .withLocalTemperature(ea.STATE)
            .withSetpoint('current_heating_setpoint', 5, 35, 0.5, ea.STATE_SET)
            .withSystemMode(['heat', 'off'], ea.STATE_SET,
                'heat = valve controlled (own regulation or valve position); off = valve closed'),
        e.enum('control_mode', ea.STATE_SET, ['auto', 'manual', 'off'])
            .withDescription('auto = built-in regulation to setpoint; manual = valve position set externally (e.g. Better Thermostat); off = valve closed'),
        // nazwa 'valve_opening_degree' -> Better Thermostat rozpoznaje to jako TRV ze
        // sterowaniem zaworem (tryb "Direct Valve Based") i pisze tu wyliczony % (TPI/MPC).
        e.numeric('valve_opening_degree', ea.STATE_SET)
            .withUnit('%').withValueMin(0).withValueMax(100)
            .withDescription('Valve position 0-100% (main channel for Better Thermostat Direct Valve Based); writing switches to manual'),
        e.numeric('local_temperature_calibration', ea.STATE_SET)
            .withUnit('°C').withValueMin(-9).withValueMax(9).withValueStep(0.1)
            .withDescription('Temperature offset (same as device menu 1, stored in EEPROM)'),
        e.numeric('proportional_band', ea.STATE_SET)
            .withUnit('°C').withValueMin(0.5).withValueMax(6).withValueStep(0.1)
            .withDescription('Auto mode proportional band: this many °C below setpoint = valve 100% (menu P)'),
        e.binary('calibrate', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Start valve stroke calibration'),
        e.enum('fault', ea.STATE, ['none', 'stall', 'no_movement', 'sensor'])
            .withDescription('Fault: stall/no_movement = E1 (motor), sensor = E2 (NTC)'),
        e.child_lock(),
        e.binary('boost_heating', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('BOOST: valve 100% for boost_time'),
        e.binary('window_detection', ea.STATE, 'ON', 'OFF')
            .withDescription('Open window detected (valve closed) - based on temperature drop, auto mode only'),
        e.numeric('window_open_time', ea.STATE_SET)
            .withUnit('min').withValueMin(0).withValueMax(60).withValueStep(5)
            .withDescription('Open window: valve closed for this time, 0 = detection off (menu 2); active only in auto mode'),
        e.binary('window_detection_enabled', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Built-in open window detection (temperature drop), auto mode only; ON sets 20 min'),
        e.binary('auto_lock', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Auto child lock after 10 min of inactivity (menu 3)'),
        e.numeric('min_temperature', ea.STATE_SET)
            .withUnit('°C').withValueMin(5).withValueMax(15).withValueStep(1)
            .withDescription('Minimum setpoint (menu 4)'),
        e.numeric('max_temperature', ea.STATE_SET)
            .withUnit('°C').withValueMin(16).withValueMax(35).withValueStep(1)
            .withDescription('Maximum setpoint (menu 5)'),
        e.numeric('boost_time', ea.STATE_SET)
            .withUnit('s').withValueMin(100).withValueMax(900).withValueStep(100)
            .withDescription('BOOST duration (menu 6)'),
        e.numeric('descale_interval', ea.STATE_SET)
            .withUnit('d').withValueMin(0).withValueMax(14).withValueStep(1)
            .withDescription('Anti-calcification: full valve stroke every N days, 0 = off (menu 8)'),
        e.binary('display_flip', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Rotate display 180° (menu 9)'),
        e.binary('display_always_on', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Display always on - diagnostics, drains battery (menu L)'),
        e.numeric('lcd_brightness', ea.STATE_SET)
            .withValueMin(1).withValueMax(8).withValueStep(1)
            .withDescription('Display brightness 1-8; dims gradually before switching off (menu J)'),
        e.enum('battery_type', ea.STATE_SET, ['aa', 'lifepo4'])
            .withDescription('Battery type for % and low-battery threshold: aa = 2x AA alkaline, lifepo4 (menu b)'),
        e.numeric('failsafe_time', ea.STATE_SET)
            .withUnit('h').withValueMin(0.5).withValueMax(12).withValueStep(0.5)
            .withDescription('Failsafe: no command from HA for this long switches manual to built-in auto regulation (menu F)'),
        e.numeric('motor_speed', ea.STATE_SET)
            .withUnit('%').withValueMin(10).withValueMax(90).withValueStep(10)
            .withDescription('Motor speed (PWM duty); lower = quieter, weaker closing force; change starts calibration (menu n)'),
        e.numeric('stall_sensitivity', ea.STATE_SET)
            .withValueMin(3).withValueMax(30).withValueStep(1)
            .withDescription('End stop = this many consecutive motor-stopped samples (default 9); higher = stronger closing force'),
        e.battery(),
        e.numeric('battery_mv', ea.STATE).withUnit('mV')
            .withDescription('Battery voltage (PVD thresholds, coarse steps)'),
    ],
    meta: {
        // [dpid, 'property', valueConverter] — zgodne z uart_tuya.h
        tuyaDatapoints: [
            // optimistic: false — HA pokazuje pozycję zgłoszoną przez głowicę (raporty co 3 s w ruchu), nie zadaną
            [1, 'valve_opening_degree', tuya.valueConverter.raw, {optimistic: false}],   // DP_POSITION % (BT Direct Valve)
            [2, 'local_temperature', tuya.valueConverter.divideBy10],      // DP_LOCAL_TEMP ×10
            // optimistic: false — w MANUAL FW ignoruje nastawę od BT i odsyła własną (failsafe AUTO);
            // bez tego HA skakał 23 (wysłane) ↔ 24 (raport głowicy) przy każdym zapisie BT
            [3, 'current_heating_setpoint', tuya.valueConverter.divideBy10, {optimistic: false}],// DP_TARGET ×10
            [4, 'battery', tuya.valueConverter.raw],                       // DP_BATTERY %
            [5, 'fault', tuya.valueConverterBasic.lookup({                 // DP_FAULT
                none: 0, stall: 1, no_movement: 2, sensor: 3})],
            [6, 'calibrate', tuya.valueConverter.onOff],                  // DP_CALIBRATE
            [7, 'stall_sensitivity', tuya.valueConverter.raw],            // DP_STALL_SENS
            [8, 'battery_mv', tuya.valueConverter.raw],                   // DP_BATT_MV
            [9, 'local_temperature_calibration', tuya.valueConverter.divideBy10], // DP_OFFSET ×10
            // DP_MODE: fz bierze PIERWSZY wpis z danym DP -> wpis bez klucza raportuje oba pola;
            // zapis (tz) szuka po kluczu -> osobne wpisy system_mode / control_mode
            [10, null, {from: (v) => ({system_mode: systemMode.from(v), control_mode: controlMode.from(v)})}],
            [10, 'system_mode', systemMode],                              // heat/off dla HA/BT
            [10, 'control_mode', controlMode],                            // auto/manual/off
            [11, 'proportional_band', tuya.valueConverter.divideBy10],    // DP_PBAND ×10
            // DP bool: FW raportuje typ 0x01 -> fz daje true/false, stąd onOff / lockUnlock
            [12, 'window_detection', tuya.valueConverter.onOff],          // DP_WINDOW (report)
            // DP_WIN_TIME [min]: pierwszy wpis bez klucza raportuje oba pola (jak DP10)
            [13, null, {from: (v) => ({window_open_time: v, window_detection_enabled: v > 0 ? 'ON' : 'OFF'})}],
            [13, 'window_open_time', tuya.valueConverter.raw],
            [13, 'window_detection_enabled', {to: (v) => (v === 'ON' ? 20 : 0)}],   // ON = 20 min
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
            [26, 'lcd_brightness', tuya.valueConverter.raw],              // DP_BRIGHT 1..8
            [27, 'battery_type', tuya.valueConverterBasic.lookup({        // DP_BAT_TYPE (enum)
                aa: tuya.enum(0), lifepo4: tuya.enum(1)})],
            [28, 'failsafe_time', {from: (v) => v / 2, to: (v) => Math.round(v * 2)}],   // DP_FAILSAFE półgodziny
        ],
    },
};

module.exports = definition;
