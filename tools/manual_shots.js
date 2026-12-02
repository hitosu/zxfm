// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Vasily Kazantsev
// tools/manual_shots.js: the manual's screenshots (specs/manual.md), drawn by ZX/FM's own code: the emulator's
// WebAssembly run as the page's worklet runs it, without a browser; each figure's state scripted by its id, checked,
// and its screen written as a 240 x 240 PNG.
//   node tools/manual_shots.js WASM DEMO.tap OUT_DIR [PROGRAMS_DIR]   (PROGRAMS_DIR: programs/build.py's, for PT/FM/ZX's
//   chapter: PTFMZX.TAP and PTFMZX.ZXMAP)
"use strict";
const fs = require("fs");
const zlib = require("zlib");
const [wasmPath, tapPath, outDir, progDir] = process.argv.slice(2);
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
function png(path, px) {
    const raw = Buffer.alloc(240 * (1 + 240 * 3));
    for (let y = 0; y < 240; y++) {
        raw[y * 721] = 0;
        for (let x = 0; x < 240; x++) {
            const c = px[y * 240 + x], o = y * 721 + 1 + x * 3;
            raw[o] = (c >> 11) * 255 / 31; raw[o + 1] = (c >> 5 & 63) * 255 / 63; raw[o + 2] = (c & 31) * 255 / 31;
        }
    }
    const crcT = []; for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; crcT[n] = c >>> 0; }
    const crc = b => { let c = 0xFFFFFFFF; for (const v of b) c = crcT[(c ^ v) & 0xFF] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
    const chunk = (type, data) => { const len = Buffer.alloc(4); len.writeUInt32BE(data.length); const td = Buffer.concat([Buffer.from(type), data]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([len, td, c]); };
    const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(240, 0); ihdr.writeUInt32BE(240, 4); ihdr[8] = 8; ihdr[9] = 2;
    fs.writeFileSync(path, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", ihdr),
                                          chunk("IDAT", zlib.deflateSync(raw)), chunk("IEND", Buffer.alloc(0))]));
}
const shots = [];
function shot(id, ok, what) {                         /* the screen now as id.png, its state checked */
    if (!ok) { console.log("FAILED: " + id + ": " + what); fails++; }
    png(outDir + "/" + id + ".png", fb());
    shots.push(id);
}
const menuTo = (row, sub) => { press(B.GLO); turn(K.SELECT, -20); turn(K.SELECT, row); if (sub !== undefined) { press(B.REC); turn(K.SELECT, sub); } };

ex.web_init();
seconds(3);
shot("own-rom", /^48K ZX\/FM ROM /.test(state()), "no ROM sent yet: ZX/FM's own ROM");
{   /* the owner's ROMs (none is in ZX/FM: these from ZXFM_REFS, the tests' own copies) */
    const dir = (process.env.ZXFM_REFS || "") + "/fuse/roms/";
    for (const f of ["48.rom", "128-0.rom", "128-1.rom", "plus2-0.rom", "plus2-1.rom", "plus3-0.rom", "plus3-1.rom",
                     "plus3-2.rom", "plus3-3.rom"])
        upload(7, new Uint8Array(fs.readFileSync(dir + f)), f.toUpperCase());
    seconds(1);
    sysex(0x14, [0]);                                 /* (the 48K picked: on its own ROM now) */
    seconds(3);
}
shot("boot-48k", /^48K /.test(state()), "the 48K at power-on");
menuTo(0);
shot("menu", true, "");
press(B.GLO);
menuTo(5, 0);
shot("menu-keys", true, "");
press(B.GLO); press(B.GLO);
menuTo(7, 0);
shot("menu-screen", true, "");
press(B.GLO); press(B.GLO);
menuTo(4, 0);
shot("menu-machine", true, "");
press(B.GLO); press(B.GLO);
/* the demo tape: in, AUTOLOADed */
upload(1, new Uint8Array(fs.readFileSync(tapPath)), "ZXFM-DEMO.TAP");
sysex(0x13);
seconds(6);
shot("demo", /TAPE 4\/4/.test(state()), "the demo loaded");
type(" ");
sysex(0x11, [35, 0]); seconds(0.3); sysex(0x11, [35, 1]); seconds(1);   /* (SPACE: back to BASIC) */
press(B.PLAY);
shot("tape-overlay", true, "");
press(B.GLO);
menuTo(0, -20);                          /* (FILES: the library's files, the demo tape picked) */
shot("menu-files", true, "");
press(B.GLO); press(B.GLO);
turn(K.PRESETS, 1); turn(K.PRESETS, -1);
shot("keys-game", true, "");
turn(K.PRESETS, 1);
shot("keys-joystick", true, "");
turn(K.PRESETS, 1);
shot("keys-rows1", true, "");
turn(K.PRESETS, -2);
seconds(3);
press(B.SAVE);
seconds(1);
shot("toast-saved", true, "");
hold(B.SAVE, 0.8);
shot("snapshots", true, "");
press(B.GLO);
hold(B.GLO, 0.8);
turn(K.SELECT, 3);
shot("maps", true, "");
press(B.GLO);
/* the screen's fits on the demo's picture */
sysex(0x13);
seconds(6);
const FIT = ["fit", "stretch", "crop", "zoom", "border"];
for (let i = 0; i < FIT.length; i++) {
    menuTo(7, 0); turn(K.K1, -9); turn(K.K1, i); press(B.GLO); press(B.GLO);
    seconds(0.5);
    shot("fit-" + FIT[i], true, "");
}
menuTo(7, 0); turn(K.K1, -9); press(B.GLO); press(B.GLO);
/* the 128K's menu */
sysex(0x14, [1]);
seconds(3);
shot("boot-128k", /^128K /.test(state()), "the 128K's menu");
/* PT/FM/ZX (its chapter): its tape and map, AUTOLOADed on the 128K; the pattern's page, the instrument's (ENV: SYM + T),
   the song playing (PLAY: SPACE) */
if (progDir) {
    const prog = n => new Uint8Array(fs.readFileSync(progDir + "/" + n));
    upload(5, prog("PTFMZX.ZXMAP"), "PTFMZX.ZXMAP");
    upload(1, prog("PTFMZX.TAP"), "PTFMZX.TAP");
    seconds(1);
    sysex(0x13);
    seconds(6);
    shot("ptfmzx-pattern", /MAP PTFMZX/.test(state()), "PT/FM/ZX with its map");
    press(4);                            /* (ENV) */
    seconds(0.5);
    shot("ptfmzx-instrument", true, "");
    press(4);
    seconds(0.5);
    press(B.PLAY);
    seconds(5);
    shot("ptfmzx-playing", true, "");
    press(B.PLAY);
}
console.log("manual shots: " + shots.length + (fails ? ", " + fails + " FAILED" : ", ok"));
process.exit(fails ? 1 : 0);
