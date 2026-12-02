// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Vasily Kazantsev
// site/tools/site_shots.js: the landing's screens (specs/site.md), drawn by ZX/FM's own code as the manual's are
// (tools/manual_shots.js: the emulator's WebAssembly run without a browser), all on ZX/FM's own ROM (no owner's ROM
// sent: nothing of Amstrad's on the page), each written as a 240 x 240 PNG into site/screens/.
//   node site/tools/site_shots.js WASM PROGRAMS_DIR OUT_DIR      (PROGRAMS_DIR: programs/build.py's build/programs)
"use strict";
const fs = require("fs");
const zlib = require("zlib");
const [wasmPath, progDir, outDir] = process.argv.slice(2);
const ex = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(wasmPath)), {}).exports;
const HEAD = [0xF0, 0x7D, 0x50, 0x54, 0x5A];
const answers = [];
let fails = 0;
const B = { GLO: 7, EDIT: 6, SAVE: 9, SEL: 3, PLAY: 12, REC: 13, HOME: 8 }, K = { SELECT: 0, ALG: 1, K1: 2, PRESETS: 6 };

function render(frames) {
    for (let f = 0; f < frames; f += 128) {
        ex.web_render(128);
        const n = ex.web_sysex_out_len();
        if (n) {
            const all = new Uint8Array(ex.memory.buffer, ex.web_sysex_out(), n).slice();
            ex.web_sysex_out_clear();
            let st = 0;
            for (let i = 0; i < n; i++) if (all[i] === 0xF7) { answers.push(all.slice(st, i + 1)); st = i + 1; }
        }
    }
}
const seconds = s => render(Math.round(s * 44100 / 128) * 128);
function sysex(cmd, body) {
    const b = new Uint8Array([...HEAD, cmd, ...(body || []), 0xF7]);
    for (;;) {
        new Uint8Array(ex.memory.buffer, ex.web_sysex_stage(), b.length).set(b);
        if (ex.web_sysex_push(b.length) === 0) return;
        render(128);
    }
}
function pack7(bytes) {
    const out = [];
    let acc = 0, nb = 0;
    for (const v of bytes) { acc |= v << nb; nb += 8; while (nb >= 7) { out.push(acc & 0x7F); acc >>>= 7; nb -= 7; } }
    if (nb) out.push(acc & 0x7F);
    return out;
}
function upload(kind, d, name) {
    const n = d.length;
    sysex(0x20, [kind, n & 0x7F, (n >> 7) & 0x7F, (n >> 14) & 0x7F, ...[...(name || "")].map(c => c.charCodeAt(0))]);
    for (let seq = 0, at = 0; at < n; seq++, at += 448)
        sysex(0x21, [seq & 0x7F, seq >> 7, ...pack7(d.subarray(at, Math.min(n, at + 448)))]);
    sysex(0x22);
}
function state() {
    answers.length = 0;
    sysex(0x01);
    render(256);
    const a = answers.find(b => b[5] === 0x01);
    return a ? String.fromCharCode(...a.slice(6, a.length - 1)) : "";
}
const fb = () => new Uint16Array(ex.memory.buffer, ex.web_fb(), 240 * 240).slice();
const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.15); };
const hold = (id, s) => { ex.web_button(id, 1); seconds(s); ex.web_button(id, 0); seconds(0.15); };
const turn = (k, n) => { ex.web_knob(k, n); seconds(0.15); };
const type = t => { sysex(0x10, [...t].map(c => c.charCodeAt(0))); };
const key = (z, s) => { sysex(0x11, [z, 0]); seconds(s || 0.15); sysex(0x11, [z, 1]); seconds(0.3); };
function png(path, px) {
    const raw = Buffer.alloc(240 * (1 + 240 * 3));
    for (let y = 0; y < 240; y++) {
        raw[y * 721] = 0;
        for (let x = 0; x < 240; x++) {
            const c = px[y * 240 + x], o = y * 721 + 1 + x * 3;
            raw[o] = (c >> 11) * 255 / 31; raw[o + 1] = ((c >> 5) & 63) * 255 / 63; raw[o + 2] = (c & 31) * 255 / 31;
        }
    }
    const crcT = new Int32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; return c; });
    const crc = b => { let c = -1; for (const v of b) c = crcT[(c ^ v) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
    const chunk = (t, d) => { const l = Buffer.alloc(4), cc = Buffer.alloc(4), td = Buffer.concat([Buffer.from(t), d]);
                              l.writeUInt32BE(d.length); cc.writeUInt32BE(crc(td)); return Buffer.concat([l, td, cc]); };
    const ihdr = Buffer.alloc(13);
    ihdr.writeUInt32BE(240, 0); ihdr.writeUInt32BE(240, 4); ihdr[8] = 8; ihdr[9] = 2;
    fs.writeFileSync(path, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", ihdr),
        chunk("IDAT", zlib.deflateSync(raw, { level: 9 })), chunk("IEND", Buffer.alloc(0))]));
}
const shots = [];
function shot(id, ok, what) {
    png(outDir + "/" + id + ".png", fb());
    if (!ok) { console.log("site shots: " + id + ": FAILED (" + what + "): " + state()); fails++; }
    shots.push(id);
}
const menuTo = (row, sub) => { press(B.GLO); turn(K.SELECT, -20); turn(K.SELECT, row); if (sub !== undefined) { press(B.REC); turn(K.SELECT, sub); } };
const prog = n => new Uint8Array(fs.readFileSync(progDir + "/" + n));

fs.mkdirSync(outDir, { recursive: true });
ex.web_init();
seconds(3);
/* 48 BASIC on ZX/FM's own ROM: a program typed, run */
for (const line of ["10 BORDER 0: PAPER 0: CLS", "20 FOR i=1 TO 7", "30 PRINT INK i;\"ZX/FM on the FM-1 \";i",
                    "40 NEXT i"]) { type(line + "\n"); seconds(2.5); }
type("RUN\n");
seconds(2);
shot("basic-run", /ZX\/FM ROM/.test(state()), "the program run on ZX/FM's own ROM");
/* GLO's menu and its MACHINE page */
menuTo(0);
shot("menu", true, "");
press(B.GLO);
menuTo(4, 0);
shot("menu-machine", true, "");
press(B.GLO); press(B.GLO);
/* the 128K's menu, its own ROM's */
sysex(0x14, [1]);
seconds(3);
shot("boot-128k", /^128K /.test(state()), "the 128K's menu");
/* ZX/FM's demo, AUTOLOADed on the 128K, its parts */
upload(1, prog("ZXFM-DEMO128.TAP"), "ZXFM-DEMO128.TAP");
seconds(1);
sysex(0x13);
seconds(4);
const DEMO = [[9, "demo-logo"], [12, "demo-scroller"], [27, "demo-plasma"], [33, "demo-wave"], [42, "demo-keys"], [57, "demo-3d"],
              [75, "demo-tracker"], [84, "demo-star"], [96, "demo-features"], [123, "demo-end"]];   /* (seconds since AUTOLOAD) */
let t = 4;
for (const [at, id] of DEMO) { seconds(at - t); t = at; shot(id, true, ""); }
press(B.PLAY);
shot("tape-overlay", true, "");
press(B.GLO);
/* the keys' pages over the demo */
turn(K.PRESETS, 1); turn(K.PRESETS, -1);
shot("keys-game", true, "");
turn(K.PRESETS, 1);
shot("keys-joystick", true, "");
turn(K.PRESETS, -1);
seconds(2);
press(B.SAVE);
seconds(1);
hold(B.SAVE, 0.8);
shot("snapshots", true, "");
press(B.GLO);
/* PT/FM/ZX with its key map, its song playing */
upload(5, prog("PTFMZX.ZXMAP"), "PTFMZX.ZXMAP");
upload(1, prog("PTFMZX.TAP"), "PTFMZX.TAP");
seconds(1);
sysex(0x13);
seconds(6);
key(35, 0.15);                                    /* (SPACE: play) */
seconds(9);
shot("ptfmzx", /MAP PTFMZX/.test(state()), "PT/FM/ZX with its map");
hold(B.GLO, 0.8);
turn(K.SELECT, 3);
shot("maps", true, "");
press(B.GLO);
console.log("site shots: " + shots.length + (fails ? ", " + fails + " FAILED" : ", ok") + " -> " + outDir);
process.exit(fails ? 1 : 0);
