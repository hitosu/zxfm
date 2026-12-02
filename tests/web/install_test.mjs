// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Vasily Kazantsev
// The simulated FM-1's update side (FakeFM1) follows PT/FM's install page test, whose update simulator is
// Copyright (C) 2026 Leo Kuroshita, Hügelton Instruments.
//
// tests/web/install_test.mjs: the install page's parts in node, no browser, no hardware:
// - the built page (build/debug/install.html): its package (identity, size, SHA-256) as its meta says, its scripts
//   compile;
// - INSTALL (fm1ota.js's Updater with the package's logical image): an FM-1 running another firmware (PT/FM) -> the
//   update loader -> ZX/FM, every byte served the image's; an install left in the update mode goes on (resume); another
//   firmware's update mode refused;
// - LIBRARY (zxlink.js) against ZX/FM itself (the emulator's WebAssembly behind simulated MIDI ports): found by its
//   port, the state, an upload (the demo tape), the list, GET (the same bytes), the layout, a file not a tape refused,
//   DELETE.
//   node tests/web/install_test.mjs PACKAGE.fwsc PAGE.html WASM DEMO.tap
import { readFileSync } from "node:fs";
import vm from "node:vm";
import { productOf, logicalImage, sha256hex } from "../../fw/web/fm1pkg.js";
import { Updater, pack7, unpack7 } from "../../fw/web/fm1ota.js";
import { ZxLink, zxKindOf } from "../../fw/web/zxlink.js";
import "../../fw/web/zxzip.js";
const zxUnzip = globalThis.zxUnzip;

const [pkgPath, pagePath, wasmPath, tapPath] = process.argv.slice(2);
let failed = 0;
const ok = (cond, what) => { console.log(`${what.padEnd(84)} ${cond ? "ok" : "FAIL"}`); if (!cond) failed++; };
const eq = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);
const HS = [0xF0, 0x00, 0x32, 0x45, 0x00, 0x00, 0x00, 0x40, 0x7F, 0xF7];
const UPGRADE = [0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7];
const UPGRADE_HASHES = [0xF0, 0x22, 0x24, 0x35, 0x7C, 0xF7];

/* an FM-1's update side: the running firmware's handshake and step 1 (a few reads, then E0000000), the update
 * loader's handshake and step 2 (reads of the image, F0000000), then the new firmware */
class FakeFM1 {
  constructor(image, running) {
    this.image = image; this.served = 0; this.bad = 0; this.installs = 0;
    this.access = { inputs: new Map(), outputs: new Map(), onstatechange: null };
    this.boot(running);
  }
  boot(identity) {
    const ota = identity.startsWith("ota-");
    const name = ota ? "USB MIDI Device" : identity === "FM-1_9089" ? "FM-1 ZX/FM" : "FM-1 PT/FM";
    this.identity = identity; this.waiting = null; this.queue = [];
    for (const m of [this.access.inputs, this.access.outputs]) { for (const p of m.values()) p.state = "disconnected"; m.clear(); }
    const id = Math.random().toString(36).slice(2), listeners = [];
    this.input = { id: "i" + id, name, state: "connected", onmidimessage: null, open: async () => {},
      addEventListener: (t, f) => { if (t === "midimessage") listeners.push(f); }, listeners };
    this.output = { id: "o" + id, name, state: "connected", open: async () => {}, send: (d) => setTimeout(() => this.rx(Array.from(d)), 1) };
    this.access.inputs.set(this.input.id, this.input);
    this.access.outputs.set(this.output.id, this.output);
  }
  tx(bytes) {
    const i = this.input;
    setTimeout(() => { if (i.state !== "connected") return; const e = { data: Uint8Array.from(bytes) };
      if (i.onmidimessage) i.onmidimessage(e); for (const f of i.listeners) f(e); }, 1);
  }
  rx(d) {
    if (eq(d, HS)) {
      const t = [...new TextEncoder().encode(this.identity)];
      this.tx([0xF0, ...pack7([0, 0x59, 0x11, 0, 0, 0, ...t, ...new Array(28 - t.length).fill(0)]), 0xF7]);
    } else if (eq(d, UPGRADE) || eq(d, UPGRADE_HASHES)) {
      const last = this.image.length - 512;
      this.queue = this.identity.startsWith("ota-")
        ? [...Array.from({ length: Math.ceil(this.image.length / 512) - 1 }, (_, k) => [k * 512, 512]), [last, 512], [0xF0000000, 8]]
        : [[0, 64], [0x40, 160], [0x1000, 512], [0xE0000000, 8]];
      this.next();
    } else if (this.waiting) {
      const u = unpack7(d.slice(1, -1));
      const [addr, len] = this.waiting;
      const got = u.slice(14, 14 + (addr >= 0xE0000000 ? 8 : len));
      const want = addr >= 0xE0000000 ? [...new TextEncoder().encode("success"), 0] : Array.from(this.image.subarray(addr, addr + len));
      if (!eq(got, want)) this.bad++;
      this.waiting = null;
      this.served++;
      if (addr === 0xE0000000) setTimeout(() => this.boot("ota-FM-1_901"), 300);
      else if (addr === 0xF0000000) { this.installs++; setTimeout(() => this.boot("FM-1_9089"), 300); }
      else this.next();
    }
  }
  next() {
    const r = this.queue.shift();
    if (!r) return;
    this.waiting = r;
    const [addr, len] = r;
    const u = [0, 0x59, 0x30, 0, 0, 0, 0, addr & 0xFF, (addr >>> 8) & 0xFF, (addr >>> 16) & 0xFF, (addr >>> 24) & 0xFF, len & 0xFF, len >> 8, 0];
    let s = 0;
    for (let i = 6; i < 14; i++) s += u[i];
    u.push(~s & 0xFF);
    this.tx([0xF0, ...pack7(u), 0xF7]);
  }
}

/* ZX/FM itself behind simulated MIDI ports: the emulator's WebAssembly, its SysEx answered as the page sees them */
class FakeZx {
  constructor(wasm) {
    this.ex = new WebAssembly.Instance(new WebAssembly.Module(readFileSync(wasm)), {}).exports;
    this.ex.web_init();
    this.render(Math.round(2 * 44100 / 128));
    this.access = { inputs: new Map(), outputs: new Map() };
    this.input = { id: "zi", name: "FM-1 ZX/FM", state: "connected", onmidimessage: null, open: async () => {} };
    this.output = { id: "zo", name: "FM-1 ZX/FM", state: "connected", open: async () => {}, send: (d) => setTimeout(() => this.rx(Uint8Array.from(d)), 1) };
    this.access.inputs.set("zi", this.input);
    this.access.outputs.set("zo", this.output);
  }
  render(blocks) {
    const out = [];
    for (let k = 0; k < blocks; k++) {
      this.ex.web_render(128);
      const n = this.ex.web_sysex_out_len();
      if (n) {
        const all = new Uint8Array(this.ex.memory.buffer, this.ex.web_sysex_out(), n).slice();
        this.ex.web_sysex_out_clear();
        let st = 0;
        for (let i = 0; i < n; i++) if (all[i] === 0xF7) { out.push(all.slice(st, i + 1)); st = i + 1; }
      }
    }
    return out;
  }
  rx(b) {
    for (;;) {
      new Uint8Array(this.ex.memory.buffer, this.ex.web_sysex_stage(), b.length).set(b);
      if (this.ex.web_sysex_push(b.length) === 0) break;
      this.render(1);
    }
    for (let k = 0; k < 2000; k++) {             /* (the device's time till it answers) */
      const got = this.render(1);
      if (got.length) { for (const a of got) if (this.input.onmidimessage) this.input.onmidimessage({ data: a }); return; }
    }
  }
}

const pkg = new Uint8Array(readFileSync(pkgPath));
const image = logicalImage(pkg);
const product = productOf(pkg);

/* the built page */
{
  const html = readFileSync(pagePath, "utf8");
  const meta = JSON.parse(/const meta = (\{.*?\});/.exec(html)[1]);
  const b64 = /const PKG = "([A-Za-z0-9+/=]*)";/.exec(html)[1];
  const inPage = Uint8Array.from(Buffer.from(b64, "base64"));
  ok(meta.product === product && meta.size === pkg.length && meta.sha256 === await sha256hex(pkg) && eq(inPage, pkg),
     `the page: its package ${product}, ${pkg.length} B, its SHA-256 and bytes as its meta says`);
  let compiled = 0;
  for (const m of html.matchAll(/<script>([\s\S]*?)<\/script>/g)) { new vm.Script(m[1]); compiled++; }
  ok(compiled === 2, "the page: its two scripts compile (the update scripts, zxlink.js and zxzip.js inlined; the page's own)");
  const progs = JSON.parse(/const PROGS = (\[.*?\]);/.exec(html)[1]);   /* (ADD THE DEMO TAPES: build/programs's files) */
  const dir = new URL("../../build/programs/", import.meta.url);
  ok(progs.map((p) => p.name).join() === "ZXFM-DEMO128.TAP,PTFMZX.TAP,PTFMZX.ZXMAP" &&
     progs.every((p) => eq(Uint8Array.from(Buffer.from(p.data, "base64")), new Uint8Array(readFileSync(new URL(p.name, dir))))),
     "the page: its demo tapes (ZXFM-DEMO128.TAP, PTFMZX.TAP, PTFMZX.ZXMAP) the programs' own bytes");
}

/* INSTALL */
{
  const fm1 = new FakeFM1(image, "FM-1_7101"), steps = [];
  const up = new Updater(fm1.access, () => {});
  const got = await up.install(image, product, (s) => steps.push(s));
  ok(got === product && fm1.bad === 0 && fm1.installs === 1 && fm1.served > image.length / 512,
     `INSTALL from another firmware: the loader, then ${got}; ${fm1.served} reads, none wrong`);
  ok(["start", "verify", "loader", "write", "reboot", "done"].every((s) => steps.includes(s)), "INSTALL: its steps (start, verify, loader, write, reboot, done)");
}
{
  const fm1 = new FakeFM1(image, "ota-FM-1_901");
  const up = new Updater(fm1.access, () => {});
  const resumed = await up.resume(image, () => {});
  const back = resumed ? await up.waitFor((id) => !/^ota-/i.test(id.model), 10000) : null;
  ok(resumed && back && back.id.text === product && fm1.bad === 0, "INSTALL from the update mode (an install cut short): it goes on, ZX/FM back");
}
{
  const fm1 = new FakeFM1(image, "ota-FM-1_015");
  const up = new Updater(fm1.access, () => {});
  let code = "";
  try { await up.resume(image, () => {}); } catch (e) { code = e.code; }
  ok(code === "foreign" && fm1.served === 0, "INSTALL: another firmware's update mode (the stock updater's) refused, nothing served");
}

/* LIBRARY */
{
  const zx = new FakeZx(wasmPath);
  const link = await ZxLink.find(zx.access);
  const st = link ? await link.state() : "";
  ok(!!link && /^48K ZX\/FM ROM FRAME/.test(st), "LIBRARY: ZX/FM found by its port, its state (no ROM of the Spectrum's is in ZX/FM: its own runs): " + (st || "").split(" LCD")[0]);
  const l0 = await link.files();
  const tap = new Uint8Array(readFileSync(tapPath));
  const r = await link.upload(zxKindOf("ZXFM-DEMO.TAP"), tap, "ZXFM-DEMO.TAP");
  const l1 = await link.files();
  ok(l0 && l0.files.length === 0 && r.ok && l1.files.length === 1 && l1.files[0].name === "ZXFM-DEMO.TAP" && l1.files[0].size === tap.length,
     `LIBRARY: an upload, then listed (${l1.files.map((f) => f.name + " " + f.size).join(", ")}; ${l1.free} KB free)`);
  const back = await link.get(l1.files[0]);
  ok(back && eq(back, tap), "LIBRARY: GET gives the file's bytes back");
  const lay = await link.layout();
  ok(lay && lay.blocks === 103 && lay.files.length >= 1 && lay.files[0].blocks === 1, "LIBRARY: the layout (103 blocks; the tape's one)");
  const bad = await link.upload(1, new Uint8Array(3000).fill(0x55), "NOISE.TAP");
  ok(!bad.ok && /NOT A FILE ZX\/FM READS/.test(bad.why) && (await link.files()).files.length === 1, "LIBRARY: a file that is no tape refused: " + bad.why);
  ok(await link.del(l1.files[0]) && (await link.files()).files.length === 0, "LIBRARY: DELETE");
  /* INTERFACE's SEND (the kind's bit 6): into the library only, the tape not put in */
  const s0 = await link.state();
  const ro = await link.upload(zxKindOf("ZXFM-DEMO.TAP"), tap, "ADDED.TAP", null, true);
  const s1 = await link.state(), lo = await link.files();
  ok(ro.ok && /TAPE 0\/0/.test(s0) && /TAPE 0\/0/.test(s1) && lo.files.length === 1 && lo.files[0].name === "ADDED.TAP",
     "LIBRARY: an upload only added (INTERFACE's SEND): listed, no tape put in (" + s1.split(" PC")[1].split(" LCD")[0].trim() + ")");
  await link.del(lo.files[0]);
  /* the owner's ROM (none is in ZX/FM: the tests' copy from ZXFM_REFS), sent as LIBRARY sends a .rom: taken, the machine
     running on ZX/FM's own goes on (a reset starts it on the 48K's) */
  const rom = new Uint8Array(readFileSync(process.env.ZXFM_REFS + "/fuse/roms/48.rom"));
  const rr = await link.upload(zxKindOf("48.ROM"), rom, "48.ROM");
  const st2 = await link.state();
  const l2 = await link.files();
  ok(zxKindOf("48.ROM") === 7 && rr.ok && /^48K ZX\/FM ROM FRAME/.test(st2) && l2.files.some((f) => f.name === "48.ROM"),
     "LIBRARY: the owner's 48K ROM sent (a .rom, kind 7): taken, the machine going on: " + st2.split(" PC")[0]);
  /* CLEAN INSTALL's emptying: every file deleted, the app's own (settings, a disk's changes) too */
  for (const n of ["ONE.TAP", "TWO.TAP"]) await link.upload(zxKindOf(n), new Uint8Array(readFileSync(tapPath)), n, null, true);
  const before = (await link.files()).files.length;
  let calls = 0;
  const cleared = await link.clear(() => calls++);
  const l3 = await link.files();
  ok(before >= 3 && cleared && l3 && l3.files.length === 0 && calls === before,
     "LIBRARY: CLEAN INSTALL's emptying: " + before + " files deleted, the newest first, none left (" + l3.free + " KB free)");
}

/* .zip: a stored and a deflated tape and a text file inside, the tapes taken out */
{
  const { deflateRawSync } = await import("node:zlib");
  const tap = new Uint8Array(readFileSync(tapPath));
  const entries = [["GAMES/ONE.TAP", tap, 0], ["TWO.tzx", tap, 8], ["README.TXT", new TextEncoder().encode("hello"), 0]];
  const parts = [], central = [];
  let off = 0;
  const le = (v, n) => Array.from({ length: n }, (_, i) => (v >>> (8 * i)) & 0xFF);
  for (const [name, data, method] of entries) {
    const nb = new TextEncoder().encode(name), body = method ? new Uint8Array(deflateRawSync(data)) : data;
    const local = [...le(0x04034B50, 4), 20, 0, 0, 0, ...le(method, 2), 0, 0, 0, 0, ...le(0, 4), ...le(body.length, 4), ...le(data.length, 4), ...le(nb.length, 2), 0, 0];
    parts.push(Uint8Array.from(local), nb, body);
    central.push(Uint8Array.from([...le(0x02014B50, 4), 20, 0, 20, 0, 0, 0, ...le(method, 2), 0, 0, 0, 0, ...le(0, 4), ...le(body.length, 4), ...le(data.length, 4),
      ...le(nb.length, 2), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, ...le(off, 4)]), nb);
    off += local.length + nb.length + body.length;
  }
  const clen = central.reduce((s, p) => s + p.length, 0);
  const end = Uint8Array.from([...le(0x06054B50, 4), 0, 0, 0, 0, ...le(entries.length, 2), ...le(entries.length, 2), ...le(clen, 4), ...le(off, 4), 0, 0]);
  const all = new Uint8Array(off + clen + end.length);
  let p = 0;
  for (const q of [...parts, ...central, end]) { all.set(q, p); p += q.length; }
  const got = await zxUnzip(all);
  ok(got.length === 2 && got[0].name === "ONE.TAP" && got[1].name === "TWO.tzx" && eq(got[0].data, tap) && eq(got[1].data, tap),
     ".zip: its two tapes taken out (stored, deflated; the folder dropped from the name), the text file left");
}
console.log(failed ? `install page (node): ${failed} FAILED` : "install page (node): ok");
process.exit(failed ? 1 : 0);
