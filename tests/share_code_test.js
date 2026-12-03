// PC-side tests for the Theme Maker's share codes (the Theme Maker tab of docs/companion/index.html).
// The code under test is taken straight out of the page, so these check the
// real thing, not a copy. Run with tests/run.sh (needs Node.js).
'use strict';
const fs = require('fs');
const path = require('path');

const html = fs.readFileSync(path.join(__dirname, '..', 'docs', 'companion', 'index.html'), 'utf8');
function between(from, to) {
  const a = html.indexOf(from), b = html.indexOf(to, a);
  if (a < 0 || b < 0) throw new Error('Could not find "' + from + '" in the Theme Maker; did it change?');
  return html.slice(a, b);
}
const source =
  between('var FRAME_STOCK', 'var PRESETS') +
  'var S = Object.assign({}, DEFAULTS);\n' +
  between('var B32', 'function updateShareCode') +
  'return {encodeTheme: encodeTheme, decodeTheme: decodeTheme, crc16: crc16, S: S, DEFAULTS: DEFAULTS, FEATURES: FEATURES, FRAME_KEYS: FRAME_KEYS};';
const tm = new Function(source)();

let checks = 0, failures = 0;
function check(cond, what) {
  checks++;
  if (!cond) { failures++; console.log('  FAIL: ' + what); }
}
function reset(changes) {
  Object.keys(tm.S).forEach(k => delete tm.S[k]);
  Object.assign(tm.S, tm.DEFAULTS, changes || {});
}
function roundTrip(name, changes, version) {
  console.log(name);
  reset(changes);
  const code = tm.encodeTheme();
  const r = tm.decodeTheme(code);
  check(!r.error, 'decodes without an error (' + r.error + ')');
  if (r.error) return code;
  check(r.version === version, 'is a v' + version + ' code (got v' + r.version + ')');
  const keys = ['text', 'textDim', 'accent', 'panel', 'c1', 'c2', 'c3', 'pColor', 'bgType', 'dir', 'useC3', 'dither', 'pattern', 'pSize', 'pOpacity']
    .concat(tm.FRAME_KEYS, tm.FEATURES.map(f => 'f_' + f.key));
  keys.forEach(k => check(String(r.theme[k]).toUpperCase() === String(tm.S[k]).toUpperCase(), k + ' comes back the same (' + tm.S[k] + ' -> ' + r.theme[k] + ')'));
  return code;
}

console.log('CRC-16/CCITT-FALSE matches its published check value');
check(tm.crc16([...'123456789'].map(c => c.charCodeAt(0)), 9) === 0x29B1, 'crc16("123456789") is 0x29B1');

const v1 = roundTrip('The default theme makes a short (v1) code that loads back the same', {}, 1);
check(/^SS64-/.test(v1), 'starts with SS64-');
check(v1.replace(/[^0-9A-Z]/g, '').length === 4 + 52, 'is 52 characters after the prefix');

roundTrip('Every color and setting changed, stock frame: still v1', {
  text: '#102030', textDim: '#405060', accent: '#708090', panel: '#A0B0C0',
  c1: '#D0E0F0', c2: '#010203', c3: '#FEDCBA', useC3: true, pColor: '#00FF00',
  bgType: 'solid', dir: 'radial', dither: false, pattern: 'checker', pSize: 32, pOpacity: 40
}, 1);

roundTrip('A frame color changed: v2', {border: '#123456'}, 2);
roundTrip('A first-eight feature set: v2', {f_quick_launch: 1, f_updown_scroll: 0, f_see_through_covers: 1}, 2);

console.log('A sky background goes in a v3 code (byte 51), with its drift speed');
for (const drift of [0, 1, 3, 7, 10]) {
  reset({bgType: 'sky', c1: '#0452EE', c2: '#0B1328', c3: '#6C86C8', useC3: true, drift: drift});
  const r = tm.decodeTheme(tm.encodeTheme());
  check(!r.error && r.version === 3, 'a sky is a v3 code (got ' + (r.error || 'v' + r.version) + ')');
  check(r.theme && r.theme.bgType === 'sky', 'comes back as a sky (' + (r.theme && r.theme.bgType) + ')');
  check(r.theme && r.theme.drift === drift, 'drift ' + drift + ' comes back (' + (r.theme && r.theme.drift) + ')');
  check(r.theme && r.theme.c3.toUpperCase() === '#6C86C8', 'the clouds keep their color');
}

console.log('A sky that follows the clock keeps it (byte 51, bit 5), its drift beside it');
for (const on of [false, true]) {
  reset({bgType: 'sky', c3: '#6C86C8', useC3: true, drift: 7, timeOfDay: on});
  const r = tm.decodeTheme(tm.encodeTheme());
  check(r.theme && r.theme.timeOfDay === on, 'follow the clock ' + on + ' comes back (' + (r.theme && r.theme.timeOfDay) + ')');
  check(r.theme && r.theme.drift === 7, 'the drift stays 7 (' + (r.theme && r.theme.drift) + ')');
}

console.log('An overlay goes in a v3 code (byte 51 bits 6-7, byte 25 bits 6-7), beside a sky and its settings');
for (const ov of ['snow', 'leaves', 'fireflies', 'petals', 'season', 'embers', 'rain', 'storm', 'stars', 'bubbles', 'confetti', 'dust']) {
  for (const sky of [false, true]) {
    reset(sky ? {bgType: 'sky', c3: '#6C86C8', useC3: true, drift: 5, timeOfDay: true, overlay: ov} : {overlay: ov, dir: 'radial', dither: true});
    const r = tm.decodeTheme(tm.encodeTheme());
    check(!r.error && r.version === 3, ov + ': a v3 code (got ' + (r.error || 'v' + r.version) + ')');
    check(r.theme && r.theme.overlay === ov, ov + ' comes back (' + (r.theme && r.theme.overlay) + ')');
    if (sky) check(r.theme.bgType === 'sky' && r.theme.drift === 5 && r.theme.timeOfDay === true, 'the sky keeps its drift and clock');
    else check(r.theme.bgType === 'gradient' && r.theme.dir === 'radial' && r.theme.dither === true, 'the gradient keeps its direction and dither');
  }
}
reset({});
check(tm.decodeTheme(tm.encodeTheme()).theme.overlay === 'none', 'no overlay comes back as none');

console.log('A moving pattern goes in a v3 code (byte 52), with its direction and speed');
for (const motion of ['left', 'right', 'up', 'down', 'up-left', 'up-right', 'down-left', 'down-right']) {
  for (const speed of [1, 3, 10]) {
    reset({pattern: 'dots', pSize: 16, pOpacity: 12, pMotion: motion, pSpeed: speed});
    const r = tm.decodeTheme(tm.encodeTheme());
    check(!r.error && r.version === 3, 'a moving pattern is a v3 code (got ' + (r.error || 'v' + r.version) + ')');
    check(r.theme && r.theme.pMotion === motion, motion + ' comes back (' + (r.theme && r.theme.pMotion) + ')');
    check(r.theme && r.theme.pSpeed === speed, 'speed ' + speed + ' comes back (' + (r.theme && r.theme.pSpeed) + ')');
    check(r.theme && r.theme.pattern === 'dots', 'the pattern stays');
  }
}
reset({pattern: 'none', pMotion: 'left', pSpeed: 5});
check(tm.decodeTheme(tm.encodeTheme()).version === 1, 'no pattern: the motion is left out (still a v1 code)');
reset({pattern: 'dots', pMotion: 'none'});
check(tm.decodeTheme(tm.encodeTheme()).theme.pMotion === 'none', 'a still pattern comes back still');
reset({bgType: 'sky', c3: '#6C86C8', useC3: true, drift: 4, pattern: 'grid', pMotion: 'up'});
const skyCode = tm.decodeTheme(tm.encodeTheme());
check(skyCode.theme.pMotion === 'none' && skyCode.theme.drift === 4, 'a sky draws no pattern, so no motion is kept; its drift stays');

console.log('Frame Borders is gone: an old code that set it still loads, the switch ignored, the ones after it in place');
reset({f_frame_borders: 1, f_updown_scroll: 1});
const retired = tm.decodeTheme(tm.encodeTheme());
check(!retired.error, 'decodes without an error (' + retired.error + ')');
check(retired.theme.f_frame_borders === -1, 'frame_borders is dropped');
check(retired.theme.f_updown_scroll === 1, 'the switch after it keeps its place');
const v3 = roundTrip('A game-name feature set: v3', {f_hide_tags: 1, f_tidy_titles: 0, f_side_covers: 1}, 3);
check(v3.replace(/[^0-9A-Z]/g, '').length === 4 + 88, 'v3 is 88 characters after the prefix');

roundTrip('The ocean background: still a short code', {bgType: 'ocean', c1: '#0C78BE', c2: '#A8E4EE'}, 1);
roundTrip('The newer look switches (bits 11-14): v3', {f_memory_badge: 0, f_button_icons: 1, f_favorite_heart: 0, f_rounded_corners: 0}, 3);

console.log('A v3 code from before the look switches leaves them unset');
reset({f_hide_tags: 1});
const older = tm.decodeTheme(tm.encodeTheme());
['memory_badge', 'button_icons', 'favorite_heart', 'rounded_corners'].forEach(k => check(older.theme['f_' + k] === -1, k + ' is not set'));

console.log('Typing slips are forgiven where the alphabet allows');
reset({accent: '#ABCDEF'});
const code = tm.encodeTheme();
check(!tm.decodeTheme(code.toLowerCase()).error, 'lower case');
check(!tm.decodeTheme(code.replace(/-/g, ' ')).error, 'spaces instead of dashes');
check(!tm.decodeTheme(code.slice(5)).error, 'without the SS64- prefix');
const withO = code.replace(/0/g, 'O');
check(withO === code || !tm.decodeTheme(withO).error, 'the letter O for zero');

console.log('Damaged codes are refused with a reason');
const body = code.slice(5).replace(/-/g, '');
const swap = c => (c === 'A' ? 'B' : 'A');
const typo = body.slice(0, 10) + swap(body[10]) + body.slice(11);
check(/typo/.test(tm.decodeTheme(typo).error || ''), 'one wrong character is caught by the check sum');
check(/wrong length/.test(tm.decodeTheme(body.slice(0, -1)).error || ''), 'a missing character');
check(/wrong length/.test(tm.decodeTheme('').error || ''), 'an empty code');
check(/allowed/.test(tm.decodeTheme(body.slice(0, -1) + 'U').error || ''), 'a letter Crockford base32 leaves out (U)');

console.log('Color breathing makes a v4 code (byte 53), beside an overlay and a moving pattern');
for (const k of [1, 4, 10]) {
  for (const bg of ['gradient', 'solid']) {
    reset({bgType: bg, breathe: k, overlay: 'stars', pattern: 'dots', pSize: 16, pOpacity: 12, pMotion: 'up', pSpeed: 5, dir: 'radial', useC3: true, c3: '#123456'});
    const code = tm.encodeTheme(), r = tm.decodeTheme(code);
    check(!r.error && r.version === 4, bg + ' breathing ' + k + ': a v4 code (got ' + (r.error || 'v' + r.version) + ')');
    check(code.replace(/^SS64-/, '').replace(/-/g, '').length === 103, 'a v4 code is 103 characters');
    check(r.theme && r.theme.breathe === k, 'breathing ' + k + ' comes back (' + (r.theme && r.theme.breathe) + ')');
    check(r.theme.overlay === 'stars' && r.theme.pMotion === 'up' && r.theme.pSpeed === 5 && r.theme.bgType === bg, 'the overlay, motion and background stay');
  }
}
for (const bg of ['sky', 'gradient', 'ocean']) {
  reset({bgType: bg, effect: 'aurora', overlay: 'stars', c3: '#6C86C8', useC3: true});
  const r = tm.decodeTheme(tm.encodeTheme());
  check(!r.error && r.version === 4 && r.theme.effect === 'aurora' && r.theme.overlay === 'stars' && r.theme.bgType === bg, 'the aurora over a ' + bg + ' comes back in a v4 code (' + (r.error || r.theme.effect) + ')');
}
for (const palms of [false, true]) {
  reset({effect: 'horizon', palms: palms, breathe: 3, overlay: 'dust'});
  const r = tm.decodeTheme(tm.encodeTheme());
  check(!r.error && r.theme.effect === 'horizon' && r.theme.palms === palms && r.theme.breathe === 3 && r.theme.overlay === 'dust', 'the horizon, palms ' + palms + ', comes back with its breathing and overlay');
}
reset({effect: 'starfield', overlay: 'none', bgType: 'solid', c1: '#05060C'});
check(tm.decodeTheme(tm.encodeTheme()).theme.effect === 'starfield', 'the starfield comes back');
reset({effect: 'planet', overlay: 'stars', bgType: 'gradient'});
check(tm.decodeTheme(tm.encodeTheme()).theme.effect === 'planet', 'the ringed planet comes back');
reset({effect: 'nebula', bgType: 'solid', c1: '#05060C'});
check(tm.decodeTheme(tm.encodeTheme()).theme.effect === 'nebula', 'the nebula comes back');
for (const n of [1, 6, 10]) {
  reset({vignette: n});
  const r = tm.decodeTheme(tm.encodeTheme());
  check(!r.error && r.version === 4 && r.theme.vignette === n, 'dark corners ' + n + ' come back in a v4 code (' + (r.error || r.theme.vignette) + ')');
}
reset({vignette: 4, effect: 'starfield', breathe: 2});
const rv = tm.decodeTheme(tm.encodeTheme());
check(rv.theme.vignette === 4 && rv.theme.effect === 'starfield' && rv.theme.breathe === 2, 'dark corners, an effect and breathing together');
reset({effect: 'aurora', palms: true});
check(tm.decodeTheme(tm.encodeTheme()).theme.palms === false, 'palms only go with the horizon');
reset({});
check(tm.decodeTheme(tm.encodeTheme()).theme.effect === 'none', 'no effect comes back as none');
reset({bgType: 'sky', breathe: 6, c3: '#6C86C8', useC3: true});
check(tm.decodeTheme(tm.encodeTheme()).version === 3, 'a sky doesn\'t breathe: still a v3 code');
reset({breathe: 0});
check(tm.decodeTheme(tm.encodeTheme()).theme.breathe === 0, 'no breathing comes back as 0');

console.log('The newer patterns fit byte 26, in any code version');
for (const pat of ['hexagons', 'triangles', 'waves', 'chevrons', 'bricks', 'zigzag', 'plus', 'stars', 'circuit']) {
  reset({pattern: pat, pSize: 16, pOpacity: 14});
  const r = tm.decodeTheme(tm.encodeTheme());
  check(!r.error && r.theme.pattern === pat && r.theme.pSize === 16 && r.theme.pOpacity === 14, pat + ' comes back (' + (r.error || r.theme.pattern) + ')');
}

console.log('Every single-character typo in a code is caught');
// The last character also carries a few unused filler bits; a slip there
// that leaves the theme the same is harmless, so only a code that loads as a
// *different* theme counts as missed.
const original = JSON.stringify(tm.decodeTheme(code).theme);
let missed = 0;
for (let i = 0; i < body.length; i++) {
  const t = body.slice(0, i) + (body[i] === 'Z' ? 'Y' : 'Z') + body.slice(i + 1);
  const r = tm.decodeTheme(t);
  if (!r.error && JSON.stringify(r.theme) !== original) missed++;
}
check(missed === 0, missed + ' of ' + body.length + ' single-character typos slipped through');

console.log('share codes: ' + checks + ' checks, ' + failures + ' failed');
process.exit(failures ? 1 : 0);
