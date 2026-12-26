/* SummerStation64 Companion: the N64's SD card over the USB cable.
 *
 * Works in a browser with Web Serial (Chrome, Edge) while the menu is showing
 * on the N64. The cart is a serial port; its protocol is the SummerCart64's
 * docs/03_usb_interface.md, and the menu's file commands are described in
 * src/menu/usb_comm.c. This is the page's counterpart of pc/n64usb/card.c and
 * pc/ra_bridge/sc64_link.c: keep them in step.
 *
 * tests/companion_usb_test.js runs it against the menu's own code.
 */
(function (root) {
  'use strict';

  var TEXT = 1, BINARY = 2;
  var PIECE = 64 * 1024;            /* one request's data */
  var PACKET_MOST = 1024 * 1024;
  var TRIES = 4;
  var FILTER = { usbVendorId: 0x0403, usbProductId: 0x6014 };   /* the cart's USB chip */

  var WORDS = {
    silent: 'The menu did not answer. Is the N64 on, with the menu showing (not a game)?',
    link: 'The USB link failed. Is the cable still in?',
    cart: 'The SummerCart64 did not answer.',
    old: 'The menu on the N64 is too old for this.',
    different: 'What came back is not what was asked for.',
    1: 'The card had a read or write error.',
    4: 'There is no such file on the card.',
    5: 'There is no such folder on the card.',
    7: 'The card is full, or the file can\'t be changed.',
    8: 'A file of that name is there already.',
    16: 'The menu has a zip open: go back out of it first.'
  };

  /* `code`: one of the words above, or the card's own error number. */
  function UsbError(code, detail) {
    var e = new Error((WORDS[code] || 'The card answered with error ' + code + '.') + (detail ? ' (' + detail + ')' : ''));
    e.name = 'UsbError';
    e.code = code;
    return e;
  }

  function sleep(ms) { return new Promise(function (done) { setTimeout(done, ms); }); }

  function withTimeout(promise, ms, error) {
    var timer;
    var late = new Promise(function (_, no) { timer = setTimeout(function () { no(error); }, ms); });
    return Promise.race([promise, late]).finally(function () { clearTimeout(timer); });
  }

  /* ---- the cart ---- */

  function Link(port) {
    this.port = port;
    this.chunks = [];       /* bytes that came in and aren't read yet */
    this.held = 0;
    this.wake = null;       /* the read waiting for bytes */
    this.failed = null;     /* why the link can't be used any more */
    this.closing = false;
    this.reader = null;
    this.writer = null;
  }

  /* Takes bytes in from the port all the time, so none wait there. */
  Link.prototype.pump = async function () {
    while (this.port.readable && !this.closing && !this.failed) {
      this.reader = this.port.readable.getReader();
      try {
        for (;;) {
          var got = await this.reader.read();
          if (got.done) break;
          if (got.value.length) {
            this.chunks.push(got.value);
            this.held += got.value.length;
            if (this.wake) this.wake();
          }
        }
      } catch (e) {
        this.failed = UsbError('link', e && e.message);     /* bytes are gone: the place is lost */
      } finally {
        this.reader.releaseLock();
        this.reader = null;
      }
    }
    if (!this.failed) this.failed = UsbError('link');
    if (this.wake) this.wake();
  };

  /* Wait until `count` bytes are here. false: not in time. */
  Link.prototype.wait = async function (count, ms) {
    var until = Date.now() + ms;
    while (this.held < count) {
      if (this.failed) throw this.failed;
      var left = until - Date.now();
      if (left <= 0) return false;
      var self = this, timer;
      await new Promise(function (done) {
        self.wake = done;
        timer = setTimeout(done, left);
      });
      clearTimeout(timer);
      this.wake = null;
    }
    return true;
  };

  /* The next `count` bytes; they must be here already. */
  Link.prototype.take = function (count) {
    var out = new Uint8Array(count), at = 0;
    while (at < count) {
      var first = this.chunks[0], n = Math.min(first.length, count - at);
      out.set(first.subarray(0, n), at);
      at += n;
      if (n === first.length) this.chunks.shift(); else this.chunks[0] = first.subarray(n);
    }
    this.held -= count;
    return out;
  };

  Link.prototype.drop = function () { this.chunks = []; this.held = 0; };

  Link.prototype.dsr = async function (high) {
    for (var until = Date.now() + 2000; Date.now() < until; ) {
      if (!!(await this.port.getSignals()).dataSetReady === high) return;
      await sleep(5);
    }
    throw UsbError('cart', 'no answer to the reset');
  };

  /* The cart's reset handshake: DTR high, DSR high, forget old bytes, DTR low, DSR low. */
  Link.prototype.reset = async function () {
    await this.port.setSignals({ dataTerminalReady: true, requestToSend: false });
    await this.dsr(true);
    await sleep(50);
    this.drop();
    await this.port.setSignals({ dataTerminalReady: false });
    await this.dsr(false);
  };

  Link.prototype.open = async function () {
    try {
      await this.port.open({ baudRate: 115200, bufferSize: 1024 * 1024 });
    } catch (e) {
      throw UsbError('link', 'the port would not open: close n64usb, sc64deployer and other pages using the cart');
    }
    this.writer = this.port.writable.getWriter();
    this.pumping = this.pump();
    try {
      await this.reset();
      await this.send('v', 0, 0);
      var name = String.fromCharCode.apply(null, await this.answer('v', 2000));
      if (name !== 'SCv2') throw UsbError('cart', 'it calls itself "' + name + '"');
    } catch (e) {
      await this.close();
      throw e;
    }
  };

  Link.prototype.close = async function () {
    this.closing = true;
    if (!this.failed) this.failed = UsbError('link', 'closed');
    try { if (this.reader) await this.reader.cancel(); } catch (e) { /* gone already */ }
    await this.pumping;
    try { this.writer.releaseLock(); } catch (e) { /* gone already */ }
    try { await this.port.close(); } catch (e) { /* gone already */ }
  };

  Link.prototype.send = async function (id, arg0, arg1, data) {
    if (this.failed) throw this.failed;
    var message = new Uint8Array(12 + (data ? data.length : 0)), view = new DataView(message.buffer);
    message.set([0x43, 0x4D, 0x44, id.charCodeAt(0)]);      /* "CMD" */
    view.setUint32(4, arg0);
    view.setUint32(8, arg1);
    if (data) message.set(data, 12);
    try {
      await withTimeout(this.writer.write(message), 10000, new Error('sending took too long'));
    } catch (e) {
      this.failed = UsbError('link', e && e.message);
      throw this.failed;
    }
  };

  /* The next message from the cart, or null if none starts in time. */
  Link.prototype.message = async function (ms) {
    if (!await this.wait(1, ms)) return null;
    if (!await this.wait(8, 2000)) throw this.lost();
    var head = this.take(8), kind = String.fromCharCode(head[0], head[1], head[2]);
    var size = new DataView(head.buffer).getUint32(4);
    if ((kind !== 'PKT' && kind !== 'CMP' && kind !== 'ERR') || size > PACKET_MOST) throw this.lost();
    if (!await this.wait(size, 5000)) throw this.lost();
    return { kind: kind, id: String.fromCharCode(head[3]), data: this.take(size) };
  };

  Link.prototype.lost = function () {
    this.failed = UsbError('link', 'it lost its place: connect again');
    return this.failed;
  };

  /* The cart's own answer to command `id`. */
  Link.prototype.answer = async function (id, ms) {
    for (var until = Date.now() + ms; ; ) {
      var m = await this.message(Math.max(0, until - Date.now()));
      if (!m) throw UsbError('cart');
      if (m.kind === 'PKT' || m.id !== id) continue;
      if (m.kind === 'ERR') throw UsbError('cart', 'it refused "' + id + '"');
      return m.data;
    }
  };

  /* A packet from the program on the N64, or null: none in time, or it didn't take what was sent. */
  Link.prototype.packet = async function (ms) {
    for (var until = Date.now() + ms; ; ) {
      var m = await this.message(Math.max(0, until - Date.now()));
      if (!m || (m.kind === 'PKT' && m.id === 'G')) return null;
      if (m.kind === 'PKT' && m.id === 'U' && m.data.length >= 4) return { type: m.data[0], data: m.data.subarray(4) };
    }
  };

  /* ---- the card, through the menu ---- */

  var ANSWER = /^(list-dir|stat|get-file|put-file|make-dir|delete|rename|free-space):(\d+):(ok|error:(-?\d+))/;

  /* `options.log(text)`: the menu's log lines met on the way. `options.timeout`: ms to wait for an answer. */
  function Card(link, options) {
    this.link = link;
    this.log = (options && options.log) || function () {};
    this.timeout = (options && options.timeout) || 5000;
    this.number = 0;
    this.last = Promise.resolve();
  }

  /* Send a command once and collect its answer's data. */
  Card.prototype.once = async function (name, args) {
    var number = String(++this.number);
    var text = new TextEncoder().encode(name + ':' + number + ' ' + args);
    await this.link.send('U', TEXT, text.length, text);
    var parts = [], length = 0;
    for (;;) {
      var p = await this.link.packet(this.timeout);
      if (!p) throw UsbError('silent');
      if (p.type === BINARY) {
        parts.push(p.data);
        length += p.data.length;
      } else if (p.type === TEXT) {
        var said = new TextDecoder().decode(p.data), a = ANSWER.exec(said);
        if (a && a[1] === name && a[2] === number) {
          if (a[4] !== undefined) throw UsbError(Number(a[4]));
          var out = new Uint8Array(length), at = 0;
          parts.forEach(function (part) { out.set(part, at); at += part.length; });
          return out;
        }
        if (a) {                    /* an earlier request's late answer: so was the data before it */
          parts = [];
          length = 0;
        } else if (/^Unknown command/.test(said)) {
          throw UsbError('old');
        } else {
          this.log(said);
        }
      }
    }
  };

  /* Only for commands that may safely run twice. One at a time, in the order asked. */
  Card.prototype.request = function (name, args, check) {
    var self = this;
    var mine = this.last.then(async function () {
      for (var i = 1; ; i++) {
        try {
          var data = await self.once(name, args);
          if (check && !check(data)) throw UsbError('different');
          return data;
        } catch (e) {
          if (i >= TRIES || (e.code !== 'silent' && e.code !== 'different')) throw e;
        }
      }
    });
    this.last = mine.catch(function () {});
    return mine;
  };

  /* "<attributes> <size> <date> <time> <name>" lines. */
  function readEntries(data) {
    var text = new TextDecoder().decode(data);
    if (!text) return [];
    if (text[text.length - 1] !== '\n') throw UsbError('different');
    return text.slice(0, -1).split('\n').map(function (line) {
      var m = /^(\d+) (\d+) (\d+) (\d+) (.+)$/.exec(line);
      if (!m) throw UsbError('different');
      return { folder: (Number(m[1]) & 0x10) !== 0, size: Number(m[2]), name: m[5] };
    });
  }

  /* Paths start at the card's top: "/menu/art.pak". */
  Card.prototype.list = async function (path) { return readEntries(await this.request('list-dir', path + '\0')); };

  Card.prototype.stat = async function (path) {
    var entry = readEntries(await this.request('stat', path + '\0'))[0];
    if (!entry) throw UsbError('different');
    return entry;
  };

  Card.prototype.space = async function () {
    var m = /^(\d+) (\d+)\n$/.exec(new TextDecoder().decode(await this.request('free-space', '')));
    if (!m) throw UsbError('different');
    return { total: Number(m[1]), free: Number(m[2]) };
  };

  /* A whole file. `progress(done, total)`. */
  Card.prototype.read = async function (path, progress) {
    var entry = await this.stat(path);
    if (entry.folder) throw UsbError(4);
    var out = new Uint8Array(entry.size);
    for (var at = 0; at < entry.size; ) {
      var want = Math.min(PIECE, entry.size - at);
      var got = await this.request('get-file', at + ' ' + want + ' ' + path + '\0', function (d) { return d.length === want; });
      out.set(got, at);
      at += want;
      if (progress) progress(at, entry.size);
    }
    return out;
  };

  /* ---- for the page ---- */

  root.SC64USB = {
    supported: function () { return !!(root.navigator && root.navigator.serial); },
    /* Call from a click: the browser asks which device to use. */
    connect: async function (options) {
      var port;
      try {
        port = await root.navigator.serial.requestPort({ filters: [FILTER] });
      } catch (e) {
        if (e && e.name === 'NotFoundError') return null;     /* the player closed the list */
        throw e;
      }
      return SC64USB.use(port, options);
    },
    use: async function (port, options) {
      var link = new Link(port);
      await link.open();
      var card = new Card(link, options);
      card.close = function () { return link.close(); };
      return card;
    }
  };
  var SC64USB = root.SC64USB;
})(typeof window !== 'undefined' ? window : globalThis);
