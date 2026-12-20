// PC-side tests for the Companion's Manuals step (Card Prep in docs/companion/index.html). The code under
// test is taken straight out of the page. Given a folder, it writes two manuals there for
// tests/manual_pak_test.c to read with the menu's own code. Run with tests/run.sh.
'use strict';
const fs = require('fs');
const path = require('path');

const html = fs.readFileSync(path.join(__dirname, '..', 'docs', 'companion', 'index.html'), 'utf8');
const a = html.indexOf('// --- manuals logic'), b = html.indexOf('// --- end manuals logic ---');
if (a < 0 || b < 0) throw new Error('Could not find the manuals logic in the page; did it change?');
const mp = new Function(html.slice(a, b) + 'return manualPak;')();

let checks = 0, failures = 0;
function check(cond, what) {
  checks++;
  if (!cond) { failures++; console.log('  FAIL: ' + what); }
}
const same = (x, y) => JSON.stringify(x) === JSON.stringify(y);

console.log('The page itself');
for (const m of html.matchAll(/<script(?![^>]*(?:src=|type="text\/plain"))[^>]*>([\s\S]*?)<\/script>/g)) {
  let ok = true;
  try { new Function(m[1]); } catch (e) { ok = false; console.log('  ' + e.message); }
  check(ok, 'a script of the page reads as JavaScript');
}
const ids = new Set([...html.matchAll(/\bid="([^"]+)"/g)].map((m) => m[1]));
for (const m of html.slice(html.indexOf('// ---------- Manuals: PDFs')).split('</script>')[0].matchAll(/\$\('([^']+)'\)/g)) check(ids.has(m[1]), 'the page has #' + m[1]);
for (const f of ['pdf.min.mjs', 'pdf.worker.min.mjs', 'LICENSE']) check(fs.existsSync(path.join(__dirname, '..', 'docs', 'companion', 'pdfjs', f)), 'pdfjs/' + f);

console.log('Pages');
check(same(mp.fitSize(612, 792, 576, 944), { w: 576, h: 745 }), 'a letter page fills the width ' + JSON.stringify(mp.fitSize(612, 792, 576, 944)));
check(mp.fitSize(300, 900, 576, 944).h === 944 && mp.fitSize(300, 900, 576, 944).w === 312, 'a tall one is made narrower');
check(mp.fitSize(5, 4000, 272, 392).w === 8, 'never under 8 wide');
check(mp.isSpread(1200, 800) && !mp.isSpread(800, 1200) && !mp.isSpread(1000, 1000), 'a spread is wider than tall');
check(same(mp.pageOrder([false, false]), [[0, 'all'], [1, 'all']]), 'single pages as they come');
check(same(mp.pageOrder([true, true, false]), [[0, 'right'], [1, 'left'], [1, 'right'], [2, 'all'], [0, 'left']]), 'a cover laid flat: front first, back last');
check(same(mp.pageOrder([true]), [[0, 'left'], [0, 'right']]), 'one spread alone');
check(same(mp.pageOrder([false, true]), [[0, 'all'], [1, 'left'], [1, 'right']]), 'a front cover on its own');

console.log('Pictures');
function page(w, h, color) {
  const p = new Uint8ClampedArray(w * h * 4);
  for (let y = 0, i = 0; y < h; y++) for (let x = 0; x < w; x++, i += 4) { const c = color(x, y); p[i] = c[0]; p[i + 1] = c[1]; p[i + 2] = c[2]; p[i + 3] = 255; }
  return p;
}
const flat = mp.resize(page(200, 300, () => [200, 100, 50]), 200, 300, 64, 96);
check(flat.length === 64 * 96 * 3 && flat.every((v, i) => v === [200, 100, 50][i % 3]), 'one colour stays that colour');
const halves = mp.resize(page(400, 100, (x) => (x < 200 ? [255, 255, 255] : [0, 0, 0])), 400, 100, 100, 25);
check(halves[0] === 255 && halves[99 * 3] === 0 && halves[(12 * 100 + 20) * 3] === 255 && halves[(12 * 100 + 80) * 3] === 0, 'left and right stay where they are');

function read(bytes) {      // a page's pictures back as the console shows them
  const pal = [];
  for (let i = 0; i < 256; i++) { const v = bytes[i * 2] << 8 | bytes[i * 2 + 1]; pal.push([11, 6, 1].map((s) => { const c = v >> s & 31; return c << 3 | c >> 2; })); }
  return pal;
}
const few = mp.packPage(page(1152, 1500, (x, y) => (y < 300 ? [255, 255, 255] : x < 576 ? [255, 0, 0] : [0, 0, 0])), 1152, 1500);
const pal = read(few.bytes), at = (x, y) => pal[few.bytes[few.bigAt + y * few.big.w + x]];
check(same(at(10, 10), [255, 255, 255]) && same(at(10, 400), [255, 0, 0]) && same(at(500, 400), [0, 0, 0]), 'white, red and black come out exactly');
check((few.bytes[1] & 1) === 1 && few.smallAt === 512 && few.bigAt % 512 === 0 && few.bytes.length % 512 === 0, 'on sectors, colours solid');
const soft = page(1152, 1888, (x, y) => [x / 1152 * 255, y / 1888 * 255, 128 + 100 * Math.sin(x / 90) * Math.cos(y / 70)]);
const many = mp.packPage(soft, 1152, 1888), want = mp.resize(soft, 1152, 1888, many.big.w, many.big.h), got = read(many.bytes);
let off = 0;
for (let i = 0; i < many.big.w * many.big.h; i++) for (let c = 0; c < 3; c++) off += (got[many.bytes[many.bigAt + i]][c] - want[i * 3 + c]) ** 2;
const db = 10 * Math.log10(255 * 255 / (off / want.length));
check(db > 28, 'a picture full of colours stays close (' + db.toFixed(1) + ' dB)');
check(many.bytes.length <= 640 * 1024 && many.big.h === 944 && many.big.w === 576, 'the largest page fits the reader\'s 640 KB');

console.log('Which game');
const games = mp.gameIndex([
  { name: 'Legend of Zelda, The - Majora\'s Mask (USA) (Beta)', code: 'XXXX' },
  { name: 'Legend of Zelda, The - Majora\'s Mask (USA)', code: 'NZSE' }, { name: 'Legend of Zelda, The - Majora\'s Mask (Europe) (En,Fr,De,Es)', code: 'NZSP' },
  { name: 'Super Mario 64 (USA)', code: 'NSME' }, { name: 'Super Mario 64 (Europe) (En,Fr,De)', code: 'NSMP' }, { name: 'GoldenEye 007 (USA)', code: 'NGEE' },
  { name: 'Wave Race 64 - Kawasaki Jet Ski (USA)', code: 'NWRE' }, { name: 'Bass Hunter 64 (Europe)', code: 'NGHP' }, { name: 'Nothing (USA)', code: '' }]);
for (const [file, code] of [['Super Mario 64 (USA).pdf', 'NSME'], ['Super Mario 64 (Europe).pdf', 'NSMP'], ['Super Mario 64 (USA) (Rev A).PDF', 'NSME'],
  ['super_mario_64_manual.pdf', 'NSME'], ['Super Mario 64 (U) [!].pdf', 'NSME'], ['NSME.pdf', 'NSME'], ['Legend of Zelda, The - Majora\'s Mask (USA).pdf', 'NZSE'],
  ['The Legend of Zelda - Majora\'s Mask.pdf', 'NZSE'], ['007 - GoldenEye (USA).pdf', 'NGEE'], ['Wave Race 64 (USA) (Rev A).pdf', 'NWRE'],
  ['Bass Hunter 64.pdf', 'NGHP'], ['Bass Hunter 64 (USA).pdf', ''], ['MARI.pdf', ''], ['Something Else (USA).pdf', ''], ['Nothing (USA).pdf', ''], ['manual.pdf', ''],
  ['Super Mario 64 (USA)_text.pdf', 'NSME'], ['Super Mario 64 (USA) (1).pdf', 'NSME']]) {
  check(mp.codeOfFile(file, games) === code, file + ' -> ' + (code || 'asked') + ' (' + mp.codeOfFile(file, games) + ')');
}
check(games.names.get('NSME') === 'Super Mario 64 (USA)', 'a code\'s game');
check(mp.isLeaflet('Pokemon Stadium 2 (USA) Reference Card.pdf') && !mp.isLeaflet('Super Mario 64 (USA).pdf'), 'leaflets');

console.log('The Internet Archive\'s list');
const list = mp.manualList([{ name: 'Super Mario 64 (USA).pdf', size: '123' }, { name: 'Super Mario 64 (USA)_text.pdf', size: '9' }, { name: 'Super Mario 64 (USA)_jp2.zip', size: '9' },
  { name: 'Super Mario 64 (USA) - Quick Reference Card.pdf', size: '9' }, { name: 'N64 System.pdf', size: '9' }, { name: 'Super Mario 64 (Europe).pdf', size: '7' },
  { name: 'Wave Race 64 (USA) (Rev A).pdf' }], games);
check(same(list, [{ name: 'Super Mario 64 (USA).pdf', size: 123, code: 'NSME' }, { name: 'Super Mario 64 (Europe).pdf', size: 7, code: 'NSMP' },
  { name: 'Wave Race 64 (USA) (Rev A).pdf', size: 0, code: 'NWRE' }]), 'one scan a game, without copies, leaflets and what is no game');
const codes = (c) => mp.manualsFor(list, c).map((m) => m.code);
check(same(codes(['NSME', 'NKTE']), ['NSME']) && same(codes(['NSMP']), ['NSMP']) && same(codes([]), []), 'the manuals for the games on a card');
check(same(codes(['NWRP', 'NSMJ', 'NSME']), ['NSME', 'NWRE']), 'another region\'s game gets the US manual, once');

console.log('The zip');
const zip = mp.zipFile(new Date(2026, 11, 20, 18, 30));
const paks = [[few, few], [few]].map((pages) => [mp.head(pages), ...pages.map((p) => p.bytes)]);
zip.add('menu/manuals/NSME.pak', paks[0]);
zip.add('menu/manuals/NWRE.pak', paks[1], Buffer.concat(paks[1]));
const zipped = Buffer.concat(zip.parts());
check(zip.count() === 2 && zip.size() === zipped.length, 'its size is known before it is made');
const end = zipped.length - 22;
check(zipped.readUInt32LE(end) === 0x06054b50 && zipped.readUInt32LE(end + 16) + zipped.readUInt32LE(end + 12) === end, 'its end points to its list');
let file = zipped.readUInt32LE(end + 16);
for (let i = 0; i < 2; i++) {
  const length = zipped.readUInt16LE(file + 28), name = zipped.toString('utf8', file + 46, file + 46 + length), at = zipped.readUInt32LE(file + 42);
  const want = Buffer.concat(paks[i]), from = at + 30 + length;
  check(name === 'menu/manuals/' + ['NSME', 'NWRE'][i] + '.pak' && zipped.toString('utf8', at + 30, from) === name, name + ': where it goes on the card');
  check(zipped.readUInt32LE(file + 24) === want.length && want.equals(zipped.subarray(from, from + want.length)), name + ': whole');
  file += 46 + length;
}

const out = process.argv[2];
if (out) {
  console.log('Files for the menu\'s own reader');
  const write = (name, pages) => fs.writeFileSync(path.join(out, name), Buffer.concat([mp.head(pages), ...pages.map((p) => p.bytes)]));
  write('NSME.pak', [few, many, few]);
  const tiny = mp.packPage(page(60, 90, () => [9, 9, 9]), 60, 90);
  write('NBGE.pak', Array(mp.PAGES_MOST).fill(tiny));
}
console.log(checks + ' checks, ' + failures + ' failed');
process.exit(failures ? 1 : 0);
