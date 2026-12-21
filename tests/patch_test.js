// PC test for the Companion's patcher (docs/companion/index.html, "patch logic"): node tests/patch_test.js [rom.z64]
// Patches are built here by hand from each format's description, then applied with the page's own code.
// With a real ROM given (never in the repo), the header checksum is worked out and compared with its own.
const fs = require('fs');
const path = require('path');
const html = fs.readFileSync(path.join(__dirname, '..', 'docs', 'companion', 'index.html'), 'utf8');
const a = html.indexOf('// --- patch logic'), b = html.indexOf('// --- end patch logic ---');
if (a < 0 || b < 0) throw new Error('Could not find the patch logic block; did it change?');
const P = new Function(html.slice(a, b) +
  'return {patchKind, applyIps, applyBps, applyAps, applyXdelta, applyPatch, adler32, VCDIFF_TABLE, n64Checksum, checksumVariant, fixChecksum, patchedName};')();

let checks = 0, failures = 0;
function check(cond, what) { checks++; if (!cond) { failures++; console.log('  FAIL: ' + what); } }
function same(x, y) { return x.length === y.length && x.every((v, i) => v === y[i]); }
function throws(f, wrong) { try { f(); return false; } catch (e) { return wrong === undefined || e.wrongSource === wrong; } }
const CRC = (() => { const t = []; for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t.push(c >>> 0); } return t; })();
function crc32(bytes) { let c = 0xFFFFFFFF; for (const x of bytes) c = CRC[(c ^ x) & 0xFF] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; }
const bytes = s => Uint8Array.from(Buffer.from(s, 'latin1'));

const src = bytes('ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789');

// IPS: two records, a run, a cut to size.
{
  const rec = [];
  const put = (...x) => rec.push(...x);
  put(...bytes('PATCH'));
  put(0, 0, 2, 0, 3, ...bytes('xyz'));          // offset 2, 3 bytes
  put(0, 0, 40, 0, 2, ...bytes('!!'));          // past the end: grows
  put(0, 0, 10, 0, 0, 0, 4, 0x2A);              // run of 4 '*' at 10
  put(...bytes('EOF'));
  const want = Uint8Array.from([...bytes('ABxyzFGHIJ****OPQRSTUVWXYZ0123456789'), 0, 0, 0, 0, ...bytes('!!')]);
  check(P.patchKind(Uint8Array.from(rec)) === 'ips', 'IPS: known');
  check(same(P.applyIps(src, Uint8Array.from(rec)), want), 'IPS: records, runs, growing');
  check(same(P.applyIps(src, Uint8Array.from([...rec, 0, 0, 20])), want.slice(0, 20)), 'IPS: cut to the size after EOF');
  check(throws(() => P.applyIps(src, Uint8Array.from(rec.slice(0, 12)))), 'IPS: cut short');
}

// BPS
function bpsNum(n) { const out = []; for (;;) { const x = n % 128; n = Math.floor(n / 128); if (n === 0) { out.push(0x80 | x); return out; } out.push(x); n--; } }
function bpsSigned(v) { return bpsNum(Math.abs(v) * 2 + (v < 0 ? 1 : 0)); }
function bps(source, target, actions) {
  const p = [...bytes('BPS1'), ...bpsNum(source.length), ...bpsNum(target.length), ...bpsNum(0)];
  actions.forEach(x => p.push(...x));
  const le = n => [n & 255, (n >>> 8) & 255, (n >>> 16) & 255, n >>> 24];
  p.push(...le(crc32(source)), ...le(crc32(target)));
  p.push(...le(crc32(Uint8Array.from(p))));
  return Uint8Array.from(p);
}
{
  // target: "ABCD" (SourceRead 4) + "hey" (TargetRead) + "XYZ" (SourceCopy from 23) + "XYZXYZ" (TargetCopy from 7, overlapping itself)
  const target = bytes('ABCDheyXYZXYZXYZ');
  const act = (cmd, len) => bpsNum((len - 1) * 4 + cmd);
  const p = bps(src, target, [act(0, 4), [...act(1, 3), ...bytes('hey')], [...act(2, 3), ...bpsSigned(23)], [...act(3, 6), ...bpsSigned(7)]]);
  check(P.patchKind(p) === 'bps', 'BPS: known');
  check((() => { try { return same(P.applyBps(src, p, crc32), target); } catch (e) { console.log('  ' + e.message); return false; } })(), 'BPS: all four actions');
  const other = src.slice(); other[0] = 0x61;
  check(throws(() => P.applyBps(other, p, crc32), true), 'BPS: another original is refused as the wrong version');
  const broken = p.slice(); broken[8] ^= 1;
  check(throws(() => P.applyBps(src, broken, crc32), false), 'BPS: a damaged patch is refused');
}

// APS (N64): checks the cartridge ID and checksum in the original's header.
{
  const rom = new Uint8Array(0x60);
  rom.set(bytes('CHKSUM12'), 0x10);
  rom.set(bytes('ZLE'), 0x3C);
  const le = n => [n & 255, (n >>> 8) & 255, (n >>> 16) & 255, n >>> 24];
  const head = [...bytes('APS10'), 1, 0, ...new Array(50).fill(0x20), 1, ...bytes('ZLE'), ...bytes('CHKSUM12'), 0, 0, 0, 0, 0, ...le(0x64)];
  const p = Uint8Array.from([...head, ...le(0x20), 2, 0x11, 0x22, ...le(0x58), 0, 0x77, 8]);
  const want = new Uint8Array(0x64); want.set(rom); want[0x20] = 0x11; want[0x21] = 0x22; want.fill(0x77, 0x58, 0x60);
  check(P.patchKind(p) === 'aps', 'APS: known');
  check(same(P.applyAps(rom, p), want), 'APS: records and runs');
  const other = rom.slice(); other[0x3D] = 0x41;
  check(throws(() => P.applyAps(other, p), true), 'APS: another cartridge is refused as the wrong version');
}

// xdelta / VCDIFF, by the RFC: one window over the source, then one over the target made so far.
function vNum(n) { const out = [n & 0x7f]; n = Math.floor(n / 128); while (n > 0) { out.unshift(0x80 | (n & 0x7f)); n = Math.floor(n / 128); } return out; }
function window(indicator, segLen, segPos, tLen, data, inst, addr, sum) {
  const body = [...vNum(tLen), 0, ...vNum(data.length), ...vNum(inst.length), ...vNum(addr.length), ...(sum !== undefined ? [sum >>> 24, (sum >>> 16) & 255, (sum >>> 8) & 255, sum & 255] : []), ...data, ...inst, ...addr];
  return [indicator, ...(indicator & 3 ? [...vNum(segLen), ...vNum(segPos)] : []), ...vNum(body.length), ...body];
}
const T = P.VCDIFF_TABLE;
const idx = (t1, s1, m1, t2 = 0, s2 = 0, m2 = 0) => T.findIndex(e => e[0] === t1 && e[1] === s1 && e[2] === m1 && e[3] === t2 && e[4] === s2 && e[5] === m2);
{
  check(T.length === 256, 'VCDIFF: the default table has 256 entries');
  check(idx(2, 0, 0) === 0 && idx(1, 0, 0) === 1 && idx(1, 17, 0) === 18 && idx(3, 0, 0) === 19 && idx(3, 18, 8) === 162, 'VCDIFF: table single entries where the RFC puts them');
  check(idx(1, 1, 0, 3, 4, 0) === 163 && idx(1, 4, 0, 3, 4, 8) === 246 && idx(3, 4, 0, 1, 1, 0) === 247 && idx(3, 4, 8, 1, 1, 0) === 255, 'VCDIFF: table pairs where the RFC puts them');
  // Window 1 (source "ABCDEFGHIJ...", segment = the whole source):
  //   ADD "hi" (index 1 + size 2), COPY 5 from 0 (self, size in inst), RUN 3 '#',
  //   COPY 4 near[0]+2 = 2 (mode 2), ADD 1 'q' + COPY 4 here-? (index for ADD1+COPY4 mode 1).
  const S = src.length;
  const data = [...bytes('hi'), 0x23, ...bytes('q')];
  // positions in U: here = S + wo
  // after ADD hi: wo=2; COPY 5 self addr 0 -> "ABCDE", wo=7; RUN 3 -> wo=10; COPY 4 near mode2: near[0]=0 -> 0+2=2 -> "CDEF", wo=14;
  // ADD 'q' wo=15, COPY 4 mode1 (here - 15): here = S+15 -> addr S+0 -> the window's own first 4 bytes "hiAB", wo=19.
  const inst = [idx(1, 0, 0), ...vNum(2), idx(3, 0, 0), ...vNum(5), idx(2, 0, 0), ...vNum(3), idx(3, 4, 2), idx(1, 1, 0, 3, 4, 1)];
  const addr = [...vNum(0), ...vNum(2), ...vNum(15)];
  const w1 = bytes('hiABCDE###CDEFqhiAB');
  const win1 = window(1 | 4, S, 0, w1.length, data, inst, addr, P.adler32(w1));
  // Window 2: segment = the target made so far (window 1), COPY 4 via the "same" cache: first COPY self 3 (sets same[3]),
  // then COPY 4 mode 6 with byte 3 -> address 3 again.
  const inst2 = [idx(3, 4, 0), idx(3, 4, 6)];
  const addr2 = [...vNum(3), 3];
  const w2 = bytes('BCDEBCDE');
  const win2 = window(2, w1.length, 0, w2.length, [], inst2, addr2);
  const p = Uint8Array.from([0xD6, 0xC3, 0xC4, 0, 0, ...win1, ...win2]);
  check(P.patchKind(p) === 'xdelta', 'xdelta: known');
  let out = null;
  try { out = P.applyXdelta(src, p); } catch (e) { console.log('  ' + e.message); }
  check(out && same(out, Uint8Array.from([...w1, ...w2])), 'xdelta: ADD, RUN, COPY (self, here, near, same), table pairs, a window over the target');
  const other = src.slice(); other[1] = 0x7A;
  check(throws(() => P.applyXdelta(other, p), true), 'xdelta: another original fails its window check (wrong version)');
  const app = Uint8Array.from([0xD6, 0xC3, 0xC4, 0, 4, ...vNum(3), 1, 2, 3, ...win1]);
  check((() => { try { return same(P.applyXdelta(src, app), w1); } catch (e) { console.log('  ' + e.message); return false; } })(), 'xdelta: xdelta3\'s note in the header is skipped');
  const packed = Uint8Array.from([0xD6, 0xC3, 0xC4, 0, 1, 2, ...window(1, S, 0, 1, [0x41], [idx(1, 1, 0)], [])]);
  packed[packed.length - 6] = 1;      // its Delta_Indicator: data packed by the second compressor
  check(throws(() => P.applyXdelta(src, packed), false), 'xdelta: a window with extra compression is refused');
}

check(P.patchedName('Super Mario Star Road (v1.1).bps') === 'Super Mario Star Road (v1.1).z64', 'name from the patch');
check(P.patchedName('C:\\fakepath\\a:b.xdelta') === 'a b.z64', 'name: no folder, no characters the card can\'t take');

// The checksum, on a real ROM when one is given.
const romPath = process.argv[2];
if (romPath && fs.existsSync(romPath)) {
  const rom = new Uint8Array(fs.readFileSync(romPath));
  const v = P.checksumVariant(rom);
  check(v >= 0, 'checksum: worked out as the header has it (' + path.basename(romPath) + ', kind ' + v + ')');
  const changed = rom.slice(); changed[0x2000] ^= 0xFF;
  check(P.fixChecksum(rom, changed) === 'fixed' && P.checksumVariant(changed) === v, 'checksum: put right after a change');
  check(P.fixChecksum(rom, rom.slice()) === 'ok', 'checksum: left alone when right');
  const boot = changed.slice(); boot[0x100] ^= 1; boot[0x2000] ^= 1;
  check(P.fixChecksum(rom, boot) === 'unchecked', 'checksum: not touched when the boot code changed');
} else {
  console.log('  (no ROM given: the checksum checks are skipped)');
}

console.log(checks + ' checks, ' + failures + ' failed');
process.exit(failures ? 1 : 0);
