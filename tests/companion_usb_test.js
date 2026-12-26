/* The Companion's USB code (docs/companion/usb.js) against the menu's own USB
   commands: usb_card_test's "serve" is the cart and the menu, its card a folder.
     node companion_usb_test.js <usb_card_test> <empty folder> */
'use strict';
const fs = require('fs'), path = require('path');
const { spawn } = require('child_process');
require('../docs/companion/usb.js');

const [, , program, top] = process.argv;
let checks = 0, failed = 0;
function check(what, ok) { checks++; if (!ok) { failed++; console.log('FAIL: ' + what); } }
async function fails(what, promise, code) {
  try { await promise; check(what + ' (no error)', false); } catch (e) { check(what + ': ' + e.message, e.code === code); }
}

/* A SerialPort as the browser gives it, with the cart behind it. */
function pretendPort(o) {
  o = o || {};
  let child, control, dtr = false, sent = 0;
  const port = {
    opened: false, asked: [],
    async open(options) {
      if (o.busy) throw new Error('Failed to open serial port.');
      port.opened = true; port.options = options; dtr = true;
      child = spawn(program, [top, 'serve'], { stdio: ['pipe', 'pipe', 'inherit'] });
      child.stdin.on('error', () => {});
      port.readable = new ReadableStream({ start(c) { control = c; } });
      if (o.stale) control.enqueue(new Uint8Array([80, 75, 84, 85, 0, 1]));     /* half an old packet */
      child.stdout.on('data', (d) => {
        if (port.dead) return;
        const step = o.crumbs || d.length;
        for (let i = 0; i < d.length; i += step) control.enqueue(new Uint8Array(d.subarray(i, i + step)));
      });
      port.writable = new WritableStream({ write(m) {
        if (port.dead) throw new Error('The device has been lost.');
        const command = String.fromCharCode(m[3]);
        if (command === 'U') {
          sent++;
          port.asked.push(Buffer.from(m.subarray(12)).toString('latin1'));
          if (o.pullAfter && sent > o.pullAfter) { port.pull(); return; }
          if (o.off) { control.enqueue(new Uint8Array([80, 75, 84, 71, 0, 0, 0, 0])); return; }  /* PKT G: not taken */
          if (o.loseEvery && sent % o.loseEvery === 0) return;
          if (o.old) { say('Unknown command\n'); return; }
          if (o.garbage) { control.enqueue(new Uint8Array(16)); return; }
        } else if (o.wrongDevice) return;
        child.stdin.write(m);
      } });
    },
    async setSignals(s) { if ('dataTerminalReady' in s) dtr = s.dataTerminalReady; },
    async getSignals() { return { dataSetReady: o.noHandshake ? false : dtr }; },
    async close() {
      if (port.readable && port.readable.locked) throw new Error('locked');
      port.opened = false; child.kill();
    },
    pull() { port.dead = true; try { control.error(new Error('The device has been lost.')); } catch (e) {} port.readable = null; }
  };
  function say(text) {
    const t = Buffer.from(text), m = Buffer.alloc(12 + t.length);
    m.write('PKTU'); m.writeUInt32BE(t.length + 4, 4); m[8] = 1; t.copy(m, 12);
    control.enqueue(new Uint8Array(m));
  }
  return port;
}

(async function () {
  const big = Buffer.alloc(300001);
  for (let i = 0, s = 7; i < big.length; i++) { s = (s * 1103515245 + 12345) >>> 0; big[i] = s >>> 16; }
  fs.mkdirSync(path.join(top, 'menu', 'many'), { recursive: true });
  fs.writeFileSync(path.join(top, 'big.bin'), big);
  fs.writeFileSync(path.join(top, 'empty.bin'), '');
  fs.writeFileSync(path.join(top, 'edge.bin'), big.subarray(0, 131072));
  fs.writeFileSync(path.join(top, 'ポケモン 100% (J).z64'), 'x');
  for (let i = 0; i < 300; i++) fs.writeFileSync(path.join(top, 'menu', 'many', 'a game with quite a long name ' + i), 'y'.repeat(i));

  for (const o of [{}, { stale: true }, { crumbs: 7 }, { loseEvery: 3 }]) {
    const name = JSON.stringify(o), port = pretendPort(o), log = [];
    const card = await SC64USB.use(port, { log: (t) => log.push(t), timeout: 300 });
    const list = await card.list('/');
    check(name + ' top of the card', list.length === 5 && list.find((e) => e.name === 'menu').folder);
    check(name + ' Japanese name', list.some((e) => e.name === 'ポケモン 100% (J).z64' && e.size === 1 && !e.folder));
    const many = await card.list('/menu/many');
    check(name + ' long folder', many.length === 300 && many.reduce((n, e) => n + e.size, 0) === 299 * 150);
    let last = 0;
    const back = await card.read('/big.bin', (done) => { last = done; });
    check(name + ' a file', Buffer.compare(Buffer.from(back), big) === 0 && last === big.length);
    check(name + ' a file of whole pieces', Buffer.compare(Buffer.from(await card.read('/edge.bin')), big.subarray(0, 131072)) === 0);
    check(name + ' an empty file', (await card.read('/empty.bin')).length === 0);
    const space = await card.space();
    check(name + ' space', space.total === 32768000 && space.free === 16384000);
    await fails(name + ' no such file', card.read('/none'), 4);
    await fails(name + ' no such folder', card.list('/none'), 5);
    const both = await Promise.all([card.list('/menu/many'), card.stat('/big.bin')]);
    check(name + ' two asked at once', both[0].length === 300 && both[1].size === big.length);
    check(name + ' the log came through', log.length > 0 && log.every((t) => t.startsWith('stats:')));
    check(name + ' only reading', port.asked.every((t) => /^(list-dir|stat|get-file|free-space):/.test(t)));
    await card.close();
    check(name + ' closed', !port.opened);
    await fails(name + ' after closing', card.list('/'), 'link');
  }

  /* what goes wrong */
  async function open(o) { const port = pretendPort(o); return { port, card: await SC64USB.use(port, { timeout: 200 }) }; }
  await fails('port in use', open({ busy: true }), 'link');
  for (const o of [{ noHandshake: true }, { wrongDevice: true }]) {
    const port = pretendPort(o);
    await fails(JSON.stringify(o), SC64USB.use(port), 'cart');
    check(JSON.stringify(o) + ' let go of the port', !port.opened);
  }
  for (const [o, code] of [[{ off: true }, 'silent'], [{ old: true }, 'old'], [{ garbage: true }, 'link'], [{ pullAfter: 2 }, 'link']]) {
    const { port, card } = await open(o);
    await fails(JSON.stringify(o), card.read('/big.bin'), code);
    await card.close();
    check(JSON.stringify(o) + ' let go of the port', !port.opened);
  }

  console.log(checks + ' checks, ' + failed + ' failed');
  process.exit(failed ? 1 : 0);
})().catch((e) => { console.error(e); process.exit(1); });
