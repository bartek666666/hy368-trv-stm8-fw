// Zigbee2MQTT external converter — głowica TRV na własnym FW (STM8L052 reflash).
// Moduł radiowy pozostaje oryginalny (Tuya EFR32, modelID TS0601), więc wpinamy się
// pod protokół Tuya MCU (55AA). Mapowanie DP = 1:1 z fw/src/uart_tuya.h.
//
// Zgodność: zigbee-herdsman-converters (Z2M 1.33+ / 2.x). Jeśli API się zmieni,
// aktualne helpery: `const {tuya} = require('zigbee-herdsman-converters/lib/tuya')`.
//
// UWAGA: wstaw właściwy manufacturerName (zakładka "About" urządzenia w Z2M po
// interview, np. _TZE200_xxxxxxxx) — ten sam co miał oryginał, bo moduł nie zmieniony.

const exposes = require('zigbee-herdsman-converters/lib/exposes');
const tuya = require('zigbee-herdsman-converters/lib/tuya');
const e = exposes.presets;
const ea = exposes.access;

// --- enumy zgodne z FW ---
// DP_MODE (10): 0=AUTO (termostat autonomiczny), 1=MANUAL_POS (% otwarcia)
// DP_FAULT (5): 0=OK, 1=stall nieoczekiwany (E1), 2=brak ruchu (E3)

const definition = {
    // fingerprint po modelID+manufacturerName (podmień manufacturerName!)
    fingerprint: [{modelID: 'TS0601', manufacturerName: '_TZE200_PODMIEN_MNIE'}],
    model: 'TRV_STM8_DIY',
    vendor: 'DIY',
    description: 'Głowica TRV na własnym firmware STM8L052 (reflash)',
    fromZigbee: [tuya.fromZigbee.datapoints],
    toZigbee: [tuya.toZigbee.datapoints],
    // brak onEventSetTime — FW jest bezczasowy (harmonogram po stronie HA/Better Thermostat)
    onEvent: tuya.onEvent({queryOnDeviceAnnounce: true}),
    configure: tuya.configureMagicPacket,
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
            .withDescription('Korekta temperatury (offset do czujnika zewnętrznego z HA)'),
        e.numeric('proportional_band', ea.STATE_SET)
            .withUnit('°C').withValueMin(0.5).withValueMax(6).withValueStep(0.1)
            .withDescription('Pasmo proporcjonalne regulatora (domyślnie 2.0)'),
        e.numeric('stall_threshold', ea.STATE_SET)
            .withValueMin(0).withValueMax(255)
            .withDescription('Próg detekcji zatrzymania silnika (strojenie)'),
        e.binary('calibrate', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Wyzwól rekalibrację skoku (bez restartu)'),
        e.enum('fault', ea.STATE, ['none', 'stall', 'no_movement', 'sensor'])
            .withDescription('Stan błędu: stall/no_movement = E1 (silnik), sensor = E2 (NTC)'),
        e.child_lock(),
        e.binary('boost_heating', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('BOOST: zawór 100% na czas z menu głowicy (domyślnie 300 s)'),
        e.binary('window_detection', ea.STATE, 'ON', 'OFF')
            .withDescription('Wykryto otwarte okno (zawór zamknięty) — detekcja po spadku temp'),
        e.binary('window_detection_enable', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Lokalna detekcja otwartego okna (bez czujnika)'),
        e.binary('network', ea.STATE, 'ON', 'OFF')
            .withDescription('Stan sieci Zigbee (dołączony)'),
        e.binary('pairing', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Wyzwól ponowne parowanie Zigbee (re-join)'),
        e.battery(),
        e.numeric('battery_mv', ea.STATE).withUnit('mV')
            .withDescription('Napięcie baterii (diagnostyka, VREFINT)'),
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
            [6, 'calibrate', tuya.valueConverterBasic.lookup({ON: 1, OFF: 0})], // DP_CALIBRATE
            [7, 'stall_threshold', tuya.valueConverter.raw],              // DP_STALL_THR
            [8, 'battery_mv', tuya.valueConverter.raw],                   // DP_BATT_MV
            [9, 'local_temperature_calibration', tuya.valueConverter.divideBy10], // DP_OFFSET ×10
            [10, 'system_mode', tuya.valueConverterBasic.lookup({         // DP_MODE
                auto: 0, manual: 1})],
            [11, 'proportional_band', tuya.valueConverter.divideBy10],    // DP_PBAND ×10
            [12, 'window_detection', tuya.valueConverter.raw],           // DP_WINDOW (report)
            [13, 'window_detection_enable', tuya.valueConverterBasic.lookup({ON: 1, OFF: 0})], // DP_WINDOW_EN
            [14, 'pairing', tuya.valueConverterBasic.lookup({ON: 1, OFF: 0})],  // DP_PAIRING
            [15, 'network', tuya.valueConverter.raw],                           // DP_NET (report)
            [16, 'child_lock', tuya.valueConverterBasic.lookup({LOCK: 1, UNLOCK: 0})], // DP_CHILD_LOCK
            [17, 'boost_heating', tuya.valueConverterBasic.lookup({ON: 1, OFF: 0})],   // DP_BOOST
        ],
    },
};

module.exports = definition;
