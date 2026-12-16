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
// czułość krańca: FW liczy półpróbki po 0,05 ms (v1.0.4), HA pokazuje jak dawniej próbki 0,1 ms co 0,5
const halfSamples = {from: (v) => v / 2, to: (v) => Math.round(v * 2)};

// --- OTA firmware MCU (Tuya MCU-OTA przez klaster EF00; moduł TYZS5 przepisuje to na serial 0x0B–0x0E) ---
// Start: MQTT zigbee2mqtt/<urządzenie>/set {"mcu_ota": {"version": "1.0.6", "crc": <crc32>, "data": "<base64>"}}
// (plik z fw/tools/mkota.py). Obraz w pamięci Z2M do końca transferu; MCU sam prosi o kolejne bloki.
const otaImages = new Map();   // ieeeAddr -> {data, crc, size, version, last, requested, notifies, publish}
const OTA_NOTIFY_RETRY_MS = 30000;
const OTA_NOTIFY_TRIES = 3;
const OTA_SILENCE_MS = 60000;  // tyle bez prośby o blok = transfer przerwany (bateria, reset) -> stalled / no_response
const OTA_WATCH_MS = 10000;
const otaResult = ['ok', 'crc_error', 'timeout', 'too_big', 'rejected'];
const crc32 = (buf) => {
    let c = 0xFFFFFFFF;
    for (const b of buf) {
        c ^= b;
        for (let k = 0; k < 8; k++) c = (c & 1) ? (c >>> 1) ^ 0xEDB88320 : c >>> 1;
    }
    return (c ^ 0xFFFFFFFF) >>> 0;
};
// wersja Tuya: (maj<<6)|(min<<4)|patch
const versionByte = (v) => {
    if (typeof v === 'number') return v & 0xFF;
    const [a, b, c] = String(v).split('.').map(Number);
    return ((a & 3) << 6) | ((b & 3) << 4) | (c & 15);
};
const versionText = (b) => `${b >> 6}.${(b >> 4) & 3}.${b & 15}`;
const otaNotify = async (endpoint, img) => {
    img.notifies++;
    img.last = Date.now();
    await endpoint.command('manuSpecificTuya', 'mcuOtaNotify', {
        seq: img.notifies, key_hi: img.crc, key_lo: img.size, version: img.version, imageSize: img.size, crc: img.crc,
    }, {disableDefaultResponse: true});
};
const otaExtend = {
    isModernExtend: true,
    exposes: [
        e.text('mcu_version', ea.STATE_GET).withDescription('MCU firmware version (read on request)'),
        e.enum('mcu_ota_state', ea.STATE, ['notified', 'transferring', ...otaResult, 'stalled', 'no_response'])
            .withDescription('MCU firmware update over Zigbee: state of the last update ' +
                '(stalled = the valve stopped asking for blocks, e.g. batteries out — send the image again; ' +
                'no_response = the valve never asked for the first block)'),
        e.numeric('mcu_ota_progress', ea.STATE).withUnit('%')
            .withDescription('MCU firmware update progress'),
    ],
    toZigbee: [{
        key: ['mcu_ota', 'mcu_version'],
        convertSet: async (entity, key, value, meta) => {
            if (key !== 'mcu_ota') return;
            const img = typeof value === 'string' ? JSON.parse(value) : value;
            const data = Buffer.from(img.data, 'base64');
            const crc = crc32(data);
            if (img.crc !== undefined && (img.crc >>> 0) !== crc) throw new Error(`mcu_ota: CRC ${crc} != ${img.crc}`);
            const st = {data, crc, size: data.length, version: versionByte(img.version), last: 0, requested: false,
                notifies: 0, publish: meta.publish};
            const ieee = meta.device.ieeeAddr;
            otaImages.set(ieee, st);
            await otaNotify(entity, st);
            // pierwsza ramka do śpiącej głowicy bywa gubiona — notify ponownie, dopóki MCU nie poprosi o blok;
            // cisza po ostatnim notify / bloku = koniec (MCU sam nie wznowi: bootloader czeka na nowy notify)
            const watch = setInterval(async () => {
                if (otaImages.get(ieee) !== st) { clearInterval(watch); return; }
                const idle = Date.now() - st.last;
                if (!st.requested && st.notifies < OTA_NOTIFY_TRIES) {
                    if (idle >= OTA_NOTIFY_RETRY_MS) {
                        try { await otaNotify(entity, st); } catch (err) { /* następna próba */ }
                    }
                } else if (idle >= OTA_SILENCE_MS) {
                    clearInterval(watch);
                    otaImages.delete(ieee);
                    st.publish?.({mcu_ota_state: st.requested ? 'stalled' : 'no_response'});
                }
            }, OTA_WATCH_MS);
            return {state: {mcu_ota_state: 'notified', mcu_ota_progress: 0}};
        },
        convertGet: async (entity, key, meta) => {
            await entity.command('manuSpecificTuya', 'mcuVersionRequest', {seq: 1}, {disableDefaultResponse: true});
        },
    }],
    fromZigbee: [{
        cluster: 'manuSpecificTuya',
        type: ['commandMcuOtaBlockDataRequest'],
        convert: async (model, msg, publish, options, meta) => {
            const st = otaImages.get(msg.device.ieeeAddr);
            const d = msg.data;
            if (!st || d.key_hi !== st.crc || d.key_lo !== st.size) return;
            st.requested = true;
            st.last = Date.now();
            st.publish = publish;
            const chunk = st.data.subarray(d.offset, d.offset + d.size);
            await msg.endpoint.command('manuSpecificTuya', 'mcuOtaBlockDataResponse', {
                seq: d.seq, status: chunk.length ? 0 : 1, key_hi: d.key_hi, key_lo: d.key_lo, version: d.version,
                offset: d.offset, imageData: [...chunk],
            }, {disableDefaultResponse: true});
            return {mcu_ota_state: 'transferring', mcu_ota_progress: Math.floor((d.offset + chunk.length) * 100 / st.size)};
        },
    }, {
        cluster: 'manuSpecificTuya',
        type: ['commandMcuOtaResult'],
        convert: (model, msg, publish, options, meta) => {
            otaImages.delete(msg.device.ieeeAddr);
            return {mcu_ota_state: otaResult[msg.data.status] ?? 'rejected'};
        },
    }, {
        cluster: 'manuSpecificTuya',
        type: ['commandMcuVersionResponse'],
        convert: (model, msg, publish, options, meta) => ({mcu_version: versionText(msg.data.version)}),
    }],
};

const definition = {
    fingerprint: tuya.fingerprint('TS0601', ['_TZE200_trvstm8d']),
    model: 'TRV_STM8_DIY',
    vendor: 'DIY',
    description: 'Radiator valve (TRV) with custom STM8L052 firmware',
    // datapoints + magic packet + zapytanie o stan po announce i po configure; bez synchronizacji czasu
    // (FW bezczasowy, harmonogram po stronie HA/Better Thermostat).
    // queryOnConfigure: przy nowym parowaniu announce przychodzi przed interview (definicja jeszcze
    // niepodpięta -> brak zapytania, ustawienia `unknown`); configure biegnie po interview.
    // otaExtend pierwszy: tz z tuyaBase nie ma listy kluczy i przechwyciłby mcu_ota / mcu_version
    extend: [otaExtend, tuya.modernExtend.tuyaBase({dp: true, queryOnDeviceAnnounce: true, queryOnConfigure: true})],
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
        e.binary('unjam', ea.STATE_SET, 'ON', 'OFF')
            .withDescription('Unjam: drive closed at full power for 3 s (no end-stop detection), then home to open (menu od)'),
        e.enum('fault', ea.STATE, ['none', 'stall', 'no_movement', 'sensor', 'ping_pong'])
            .withDescription('Fault: stall/no_movement = E1 (motor), sensor = E2 (NTC), ' +
                'ping_pong = E3 (repeated false end stops, waits for calibration or autotune)'),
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
            .withValueMin(3).withValueMax(10).withValueStep(0.5)
            .withDescription('End stop = motor stopped for this many 0.1 ms within the 1 ms sampling window of a PWM pause ' +
                '(default 9, step 0.5); higher = fewer false end stops, but at 10 (whole window) the end stop is rarely detected'),
        e.numeric('stall_periods', ea.STATE_SET)
            .withValueMin(1).withValueMax(5).withValueStep(1)
            .withDescription('End stop only after the motor stopped in this many PWM periods (10 ms each) in a row (default 1); ' +
                'raise it on a valve that sticks on the way — a sticky spot is brief, the real end stop lasts'),
        e.enum('motor_autotune', ea.STATE_SET, ['start', 'idle', 'running', 'ok', 'failed'])
            .withDescription('Motor speed/sensitivity auto-tune, only on request (quietest working set: speed autotune_min_speed-90%, sensitivity from 7.5 in 0.5 steps ' +
                'up/down by failure type, then end stop persistence 2-3; two calibrations within 10%); write start; failed = previous settings restored (menu AU)'),
        e.numeric('autotune_min_speed', ea.STATE_SET)
            .withUnit('%').withValueMin(40).withValueMax(90).withValueStep(10)
            .withDescription('Auto-tune starts at this motor speed; raise it if the quietest result does not close the valve tightly (menu U)'),
        e.numeric('calibration_open1_time', ea.STATE).withUnit('ms')
            .withDescription('Last calibration: phase 1 time (opening from any position), 0 = not reached'),
        e.numeric('calibration_close_time', ea.STATE).withUnit('ms')
            .withDescription('Last calibration: phase 2 time (closing = valve stroke), 0 = not reached'),
        e.numeric('calibration_open2_time', ea.STATE).withUnit('ms')
            .withDescription('Last calibration: phase 3 time (full opening), 0 = not reached'),
        e.numeric('calibration_speed', ea.STATE).withUnit('%')
            .withDescription('Motor speed used in the last calibration'),
        e.numeric('calibration_sensitivity', ea.STATE)
            .withDescription('End stop sensitivity used in the last calibration'),
        e.numeric('calibration_periods', ea.STATE)
            .withDescription('End stop persistence (PWM periods) used in the last calibration'),
        e.numeric('calibration_min_battery_mv', ea.STATE).withUnit('mV')
            .withDescription('Lowest battery voltage under motor load during the last calibration (PVD thresholds, ~0.2 V steps)'),
        e.enum('calibration_result', ea.STATE, ['ok', 'false_end_stop', 'no_end_stop'])
            .withDescription('Last calibration result: false_end_stop = stopped too early (raise sensitivity), ' +
                'no_end_stop = end stop not detected in time (lower sensitivity)'),
        e.numeric('false_end_stops', ea.STATE)
            .withDescription('False end stops during normal operation since the last successful calibration; growing = marginal end stop detection ' +
                '(raise sensitivity or run autotune). 3 in a row = recalibration, again = ping_pong fault'),
        e.numeric('tx_lost', ea.STATE)
            .withDescription('Frames to the Zigbee module dropped without acknowledgement since FW start (diagnostics; ' +
                'each frame is retried up to 4 times). Growing = weak link or a busy module'),
        e.numeric('tx_overflow', ea.STATE)
            .withDescription('Frames dropped from the full send queue before they were sent, since FW start (diagnostics). ' +
                'Growing = the firmware reports faster than the module accepts'),
        e.numeric('ack_max', ea.STATE).withUnit('ms')
            .withDescription('Longest time the Zigbee module took to acknowledge a frame since FW start (diagnostics)'),
        e.numeric('ack_late', ea.STATE)
            .withDescription('Acknowledgements that arrived after the frame was given up, since FW start (diagnostics)'),
        e.numeric('ack_seq_mismatch', ea.STATE)
            .withDescription('Acknowledgements with a sequence number other than the frame in flight, since FW start (diagnostics)'),
        e.numeric('rx_bad', ea.STATE)
            .withDescription('Frames from the Zigbee module rejected (bad checksum, too long or cut off), since FW start (diagnostics)'),
        e.numeric('rx_junk', ea.STATE)
            .withDescription('Bytes from the Zigbee module outside a frame, since FW start (diagnostics). ' +
                'Growing = frame starts lost, e.g. while the MCU wakes up'),
        e.numeric('module_wakes', ea.STATE)
            .withDescription('Times the Zigbee module woke the MCU (wake line), since FW start (diagnostics)'),
        e.numeric('rx_commands', ea.STATE)
            .withDescription('Commands (set) received from the Zigbee module, since FW start (diagnostics). ' +
                'Compare with the commands sent from Z2M to spot lost ones'),
        e.enum('ota_result', ea.STATE, [...otaResult, 'none'])
            .withDescription('Result of the last MCU firmware transfer as seen by the firmware (diagnostics)'),
        e.numeric('ota_time', ea.STATE).withUnit('s')
            .withDescription('Duration of the last MCU firmware transfer (diagnostics)'),
        e.numeric('ota_retries', ea.STATE)
            .withDescription('Block requests repeated during the last MCU firmware transfer (diagnostics)'),
        e.text('autotune_trace', ea.STATE)
            .withDescription('Auto-tune diagnostics: last try number and result → next speed/sensitivity, try, direction, pass'),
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
                none: 0, stall: 1, no_movement: 2, sensor: 3, ping_pong: 4})],
            [6, 'calibrate', tuya.valueConverter.onOff],                  // DP_CALIBRATE
            [49, 'unjam', tuya.valueConverter.onOff],                     // DP_UNJAM
            // czułość: v1.0.4 na DP 47/48 (półpróbki 0,05 ms), starszy FW na DP 7/33 (próbki 0,1 ms). Zapis idzie
            // pierwszym wpisem (DP 47) — starszy FW go ignoruje, więc z HA nie da się mu wtedy ustawić czułości
            [47, 'stall_sensitivity', halfSamples],                      // DP_STALL_SENS2
            [7, 'stall_sensitivity', tuya.valueConverter.raw],            // DP_STALL_SENS (starszy FW)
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
            // raport ostatniej kalibracji (DP 29–34, z ustawieniami i sam po każdej kalibracji)
            [29, 'calibration_open1_time', tuya.valueConverter.raw],
            [30, 'calibration_close_time', tuya.valueConverter.raw],
            [31, 'calibration_open2_time', tuya.valueConverter.raw],
            [32, 'calibration_speed', tuya.valueConverter.raw],
            [48, 'calibration_sensitivity', halfSamples],                // DP_CAL_SENS2
            [33, 'calibration_sensitivity', tuya.valueConverter.raw],   // starszy FW
            [34, 'calibration_min_battery_mv', tuya.valueConverter.raw],
            [36, 'calibration_result', tuya.valueConverterBasic.lookup({   // DP_CAL_RESULT (enum)
                ok: tuya.enum(0), false_end_stop: tuya.enum(1), no_end_stop: tuya.enum(2)})],
            [37, 'autotune_min_speed', tuya.valueConverter.raw],         // DP_AT_MIN_SPEED %
            [38, 'false_end_stops', tuya.valueConverter.raw],            // DP_FALSE_ENDS
            [40, 'tx_lost', tuya.valueConverter.raw],                    // DP_TX_LOST
            [41, 'tx_overflow', tuya.valueConverter.raw],                // DP_TX_OVF
            [42, 'ack_max', tuya.valueConverter.raw],                    // DP_ACK_MAX ms
            [43, 'ack_late', tuya.valueConverter.raw],                   // DP_ACK_LATE
            [44, 'ack_seq_mismatch', tuya.valueConverter.raw],           // DP_ACK_SEQ
            [50, 'rx_bad', tuya.valueConverter.raw],                     // DP_RX_BAD
            [51, 'rx_junk', tuya.valueConverter.raw],                    // DP_RX_JUNK
            [52, 'module_wakes', tuya.valueConverter.raw],               // DP_MOD_WAKES
            [53, 'rx_commands', tuya.valueConverter.raw],                // DP_RX_CMDS
            [54, 'ota_result', {from: (v) => otaResult[v] ?? 'none'}],   // DP_OTA_RESULT (255 = brak)
            [55, 'ota_time', tuya.valueConverter.raw],                   // DP_OTA_SECS
            [56, 'ota_retries', tuya.valueConverter.raw],                // DP_OTA_RETRY
            [45, 'stall_periods', tuya.valueConverter.raw],              // DP_STALL_PER
            [46, 'calibration_periods', tuya.valueConverter.raw],        // DP_CAL_PER
            // DP_AT_TRACE: [31..30] trwałość, [29..24] próba, [23..16] prędkość, [15..8] czułość (półpróbki),
            // [7..0] try<<6|dir<<4|pass<<2|wynik
            [39, 'autotune_trace', {from: (v) => {
                const b = v & 0xFF;
                const res = ['ok', 'false_end', 'no_end', 'mismatch'][b & 3];
                const dir = ['start', 'up', 'down', '?'][(b >> 4) & 3];
                const per = (v >>> 30) & 3;
                return `#${(v >>> 24) & 0x3F} ${res} → ${(v >> 16) & 0xFF}/${((v >> 8) & 0xFF) / 2}` +
                    `${per > 1 ? ' ×' + per : ''} try ${b >> 6} ${dir} pass ${(b >> 2) & 3}`;
            }}],
            // DP_AUTOTUNE: zapis 'start' = 1, raport enum 0..3
            [35, 'motor_autotune', {
                to: (v) => (v === 'start' ? tuya.enum(1) : tuya.enum(0)),
                from: (v) => ['idle', 'running', 'ok', 'failed'][v] ?? 'idle',
            }],
        ],
    },
};

module.exports = definition;
