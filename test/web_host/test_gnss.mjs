// Run with Node; no device, browser or network connection is used.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const js = readFileSync(new URL('../../data_embed/script.js', import.meta.url), 'utf8');
const start = js.indexOf('function gnssAge(ms) {');
const end = js.indexOf('function fetchGnss()', start);
assert.ok(start >= 0 && end > start);
const gnssRows = new Function(js.slice(start, end) + 'return gnssRows;')();
const rows = (change) => {
  const list = gnssRows({receiver: true, pps: true, active: true, receiving: true, satellites: 7, hdop: 2.1, time: '16:29:51', ...change});
  return list && Object.fromEntries(list);
};
const fix = {latitude: 10.5, longitude: -20.25, position_age_ms: 400, clock_age_ms: 400};

assert.equal(rows({receiver: false}), null);
assert.deepEqual(Object.keys(rows({active: false})), ['Receiver']);
assert.equal(rows(fix).Position, '10.50000, -20.25000');
assert.equal(rows(fix)['Position age'], 'less than 1 s ago');
assert.equal(rows(fix).Clock, '16:29:51, set by GPS (PPS), checked less than 1 s ago');
assert.equal(rows({...fix, pps: false}).Clock, '16:29:51, set by GPS, checked less than 1 s ago');
// Signal lost: the last position stays, with its real age.
assert.equal(rows({...fix, satellites: 0, hdop: 99.99, position_age_ms: 600000})['Position age'], '10 min ago');
assert.equal(rows({...fix, satellites: 0, hdop: 99.99}).HDOP, 'none');
assert.match(rows({satellites: 4}).Satellites, /6 needed/);
assert.match(rows({}).Position, /None yet/);
assert.match(rows({}).Clock, /Internet/);
assert.equal(rows({time: ''}).Clock, 'Not set');
assert.equal(rows({receiving: false}).Satellites, undefined);
const cal = {error_ppm: -0.4, error_hz: -174, measured_at: 0, running: false, step: ''};
assert.equal(rows(fix)['Frequency error'], undefined);      // board without calibration
assert.equal(rows({...fix, calibration: {running: false, step: ''}})['Frequency error'], 'Not measured');
assert.equal(rows({...fix, calibration: cal})['Frequency error'], '-174 Hz (-0.40 ppm), about 150 Hz either way');
assert.match(rows({...fix, calibration: {...cal, running: true, step: 'Transmitting'}})['Frequency error'], /way\. Transmitting$/);
console.log('PASS: GNSS table');
