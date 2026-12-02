// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Vasily Kazantsev
//
// ZX/FM's SysEx over Web MIDI (specs/debug.md), for the install page and the emulator page's THE FM-1 row: the state
// (01), uploads into the library (20-22), its files listed (23), deleted (24), read back (26) and its layout (27).
// One request at a time; an answer is the same command back. pack7 / unpack7: fm1ota.js's (8 bits into 7, low
// bits first, as the firmware's).
import { pack7, unpack7 } from "./fm1ota.js";

const ZX_HEAD = [0xF0, 0x7D, 0x50, 0x54, 0x5A];
export const ZX_PORT = /ZX\/FM|ZXFM/i;            // the port names of an FM-1 running ZX/FM
export const ZX_UP_MAX = 315136;                    // a file's most in the library (its larger region)
export const ZX_TAPE = 1, ZX_SNAP = 2, ZX_DISK = 4, ZX_MAP = 5, ZX_ROM = 7, ZX_PRN = 8;
export const ZX_KIND_NAME = { 1: "TAPE", 2: "SNAPSHOT", 4: "DISK", 5: "MAP", 7: "ROM", 8: "PRINTOUT" };
export function zxKindOf(name) {                    // a file's kind by its name: a tape, a snapshot, a disk, a map, a
  const n = (name || "").toLowerCase();             // machine's ROM (the owner's: none is in ZX/FM), else 0
  return /\.(tap|tzx)$/.test(n) ? ZX_TAPE : /\.(sna|z80)$/.test(n) ? ZX_SNAP : /\.(dsk|trd|scl)$/.test(n) ? ZX_DISK :
         /\.zxmap$/.test(n) ? ZX_MAP : /\.rom$/.test(n) ? ZX_ROM : 0;
}
export function zxNameBytes(s) {                    // a name as the FM-1 takes it (printable, 96 at most: it fits it to 32)
  return [...(s || "")].slice(0, 96).map((c) => { const v = c.charCodeAt(0); return v >= 32 && v < 127 ? v : 95; });
}
// what an upload's end (22) answers, in words
const ZX_WHY = ["", "CUT SHORT", "ANOTHER MACHINE'S", "NOT A FILE ZX/FM READS (A TAPE, A SNAPSHOT, A DISK, A MAP, A SPECTRUM ROM IT KNOWS)", "", "THE FLASH FAILED"];

export class ZxLink {
  constructor(input, output) {
    this.input = input; this.output = output; this.wait = null; this.chain = Promise.resolve();
    input.onmidimessage = (e) => this.rx(e.data);
  }
  // an FM-1 running ZX/FM among the ports (it answers the state); null when none
  static async find(access) {
    const pick = (m) => [...m.values()].find((p) => p.state !== "disconnected" && ZX_PORT.test(p.name || ""));
    const i = pick(access.inputs), o = pick(access.outputs);
    if (!i || !o) return null;
    try { await i.open(); await o.open(); } catch (_) { return null; }
    const link = new ZxLink(i, o);
    if (await link.state()) return link;
    link.close();
    return null;
  }
  close() {                                         // (its ports closed too: DISCONNECT lets the FM-1 go)
    this.input.onmidimessage = null;
    try { this.input.close(); this.output.close(); } catch (_) {}
  }
  rx(d) {
    if (d.length < 7 || d[0] !== 0xF0 || d[1] !== 0x7D || d[4] !== 0x5A) return;
    const w = this.wait;
    if (w && d[5] === w.cmd && (!w.match || w.match(d))) { this.wait = null; w.resolve(Array.from(d)); }
  }
  ask(cmd, body = [], ms = 3000, match = null) {
    const run = () => new Promise((resolve) => {
      const t = setTimeout(() => { if (this.wait && this.wait.cmd === cmd) { this.wait = null; resolve(null); } }, ms);
      this.wait = { cmd, match, resolve: (d) => { clearTimeout(t); resolve(d); } };
      try { this.output.send([...ZX_HEAD, cmd, ...body, 0xF7]); }
      catch (_) { clearTimeout(t); this.wait = null; resolve(null); }
    });
    const p = this.chain.then(run, run);
    this.chain = p.then(() => {}, () => {});
    return p;
  }
  async state() { const r = await this.ask(0x01); return r ? String.fromCharCode(...r.slice(6, -1)) : null; }
  // the files (the newest first) and the room: { files: [{ i, kind, size, name }], free, most } (KB), or null
  async files() {
    const files = [];
    for (let i = 0; i < 200; i++) {
      const a = await this.ask(0x23, [i & 0x7F, i >> 7]);
      if (!a || a.length < 10) return null;
      if (a[8] === 0) return { files, free: a[9] | a[10] << 7, most: a[11] | a[12] << 7 };
      files.push({ i, kind: a[8], size: a[9] | a[10] << 7 | a[11] << 14, name: String.fromCharCode(...a.slice(12, -1)) });
    }
    return null;
  }
  // a file (one of files()) deleted by its name (wherever the list has it now): true when gone
  async del(f) { const r = await this.ask(0x24, [f.i & 0x7F, f.i >> 7, ...zxNameBytes(f.name)]); return !!r && !r[6]; }
  // the library emptied (CLEAN INSTALL): its newest file deleted till none is left, the app's own too (the settings, a
  // disk's changes); onLeft(n) before each; true when empty, false when the FM-1 stops answering
  async clear(onLeft) {
    for (let k = 0; k < 400; k++) {
      const l = await this.files();
      if (!l) return false;
      if (!l.files.length) return true;
      if (onLeft) onLeft(l.files.length);
      await this.ask(0x24, [0, 0]);
    }
    return false;
  }
  // a file's bytes, piece by piece (448 a piece): a Uint8Array, or null
  async get(f, onProgress) {
    const all = [];
    for (let k = 0; k < 1000; k++) {
      const r = await this.ask(0x26, [f.i & 0x7F, f.i >> 7, k & 0x7F, k >> 7], 3000, (d) => d[6] === (k & 0x7F) && d[7] === k >> 7);
      if (!r || r.length < 9) return null;
      all.push(...unpack7(r.slice(9, -1)));
      if (onProgress) onProgress(Math.min(all.length, f.size), f.size);
      if (!r[8]) break;
    }
    return all.length === f.size ? Uint8Array.from(all.slice(0, f.size)) : null;
  }
  // the blocks: { files: [{ kind, first, blocks }] (the list's order, the settings last), blocks }, or null
  async layout() {
    const r = await this.ask(0x27);
    if (!r || r.length < 9) return null;
    const b = r.slice(6, -1), files = [];
    for (let k = 0; k + 4 <= b.length - 2; k += 4) files.push({ kind: b[k], first: b[k + 1] | b[k + 2] << 7, blocks: b[k + 3] });
    return { files, blocks: b[b.length - 2] | b[b.length - 1] << 7 };
  }
  // an upload into the library (it goes in, then a tape is put in, a snapshot loaded, a disk started; only: into the
  // library alone, nothing put in, the kind's bit 6): { ok, why }
  async upload(kind, data, name, onProgress, only = false) {
    const n = data.length, pieces = Math.ceil(n / 448);
    if (n > ZX_UP_MAX) return { ok: false, why: "TOO LONG: 307 KB AT MOST" };
    let r = await this.ask(0x20, [kind | (only ? 0x40 : 0), n & 0x7F, (n >> 7) & 0x7F, (n >> 14) & 0x7F, ...zxNameBytes(name)], 30000);
    if (!r) return { ok: false, why: "NO ANSWER" };
    if (r[6]) return { ok: false, why: r[6] === 2 ? "NO ROOM: DELETE A FILE" : "REFUSED" };
    for (let seq = 0, at = 0; at < n; seq++, at += 448) {
      const body = [seq & 0x7F, seq >> 7, ...pack7(data.subarray(at, Math.min(n, at + 448)))];
      for (let tries = 0; ; tries++) {
        r = await this.ask(0x21, body, 3000, (d) => d[6] === (seq & 0x7F) && d[7] === seq >> 7);
        if (r && !r[8]) break;
        if (tries === 3) return { ok: false, why: "SENDING FAILED AT PIECE " + (seq + 1) };
      }
      if (onProgress) onProgress(seq + 1, pieces);
    }
    r = await this.ask(0x22, [], 5000);
    if (!r) return { ok: false, why: "NO ANSWER AT THE END" };
    return r[6] ? { ok: false, why: ZX_WHY[r[6]] || "NOT ALL OF IT CAME" } : { ok: true, why: "" };
  }
}
