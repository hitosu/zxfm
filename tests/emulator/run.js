// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Vasily Kazantsev
// tests/emulator/run.js: the emulator's WebAssembly (build/emulator/zxfm.wasm) run as the page's worklet runs it, without
// a browser: switched on, ZX/FM's own demo uploaded over SysEx and AUTOLOADed on the 48K and on the 128K; its text on
// the screen, the border's stripes, the AY's tune in the sound, the state line; the page's joystick (Kempston's port
// read by BASIC); PNGs of the screen.
//   node tests/emulator/run.js WASM DEMO.tap OUT_DIR
"use strict";
const fs = require("fs");
const zlib = require("zlib");
const [wasmPath, tapPath, outDir] = process.argv.slice(2);
let fails = 0;
const check = (ok, what) => { if (!ok) { console.log("FAILED: " + what); fails++; } };

const ex = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(wasmPath)), {}).exports;
const HEAD = [0xF0, 0x7D, 0x50, 0x54, 0x5A];
const answers = [];
function sysex(cmd, body) {
    const b = new Uint8Array([...HEAD, cmd, ...(body || []), 0xF7]);
    for (;;) {
        new Uint8Array(ex.memory.buffer, ex.web_sysex_stage(), b.length).set(b);
        if (ex.web_sysex_push(b.length) === 0) return;
        render(128);                                  // (the queue full: the device's time first)
    }
}
let sq = 0, ns = 0;
function render(frames) {
    for (let f = 0; f < frames; f += 128) {
        ex.web_render(128);
        const s = new Int16Array(ex.memory.buffer, ex.web_out(), 256);
        for (let i = 0; i < 256; i += 2) { sq += s[i] * s[i]; ns++; }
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
    return a ? String.fromCharCode(...a.slice(6, a.length - 1)) : "(no answer)";
}
function fb() { return new Uint16Array(ex.memory.buffer, ex.web_fb(), 240 * 240).slice(); }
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

ex.web_init();
seconds(3);
{   /* no ROM of the Spectrum's is in ZX/FM: a fresh start runs ZX/FM's own (its BASIC: BORDER 2 typed and run, the
       border red); a file that is no ROM it knows refused (3); the owner's ROMs uploaded (kind 7: the 48K's, the 128K's
       as one file of 32 KB, the +2's as two, the +3's as one of 64 KB): the machine running goes on, the 48K picked
       starts on its ROM */
    const dir = (process.env.ZXFM_REFS || "") + "/fuse/roms/", rom = f => new Uint8Array(fs.readFileSync(dir + f));
    const cat = (...p) => { const o = new Uint8Array(p.reduce((n, a) => n + a.length, 0)); let k = 0; for (const a of p) { o.set(a, k); k += a.length; } return o; };
    const s0 = state();
    png(outDir + "/emu-own-rom.png", fb());
    sysex(0x10, [..."BORDER 2\n"].map(c => c.charCodeAt(0)));
    seconds(2);
    const own = fb()[5 * 240 + 120];
    answers.length = 0;
    upload(7, new Uint8Array(16384).fill(0x5A), "NOT A ROM.ROM");
    render(256);
    const bad = (answers.find(b => b[5] === 0x22) || [])[6];
    upload(7, rom("48.rom"), "48.ROM");
    seconds(2);
    const s1 = state();
    upload(7, cat(rom("128-0.rom"), rom("128-1.rom")), "128.ROM");
    upload(7, rom("plus2-0.rom"), "PLUS2-0.ROM");
    upload(7, rom("plus2-1.rom"), "PLUS2-1.ROM");
    upload(7, cat(rom("plus3-0.rom"), rom("plus3-1.rom"), rom("plus3-2.rom"), rom("plus3-3.rom")), "PLUS3.ROM");
    seconds(1);
    sysex(0x14, [0]);
    seconds(2);
    const s2 = state();
    console.log("no ROM: a fresh start says " + s0.slice(0, 22) + ", BORDER 2 typed: the border " + own.toString(16) +
                "; a bad file answered " + bad + "; 48.ROM in: " + s1.slice(0, 20) + "; the 48K picked: " + s2.slice(0, 12));
    check(/^48K ZX\/FM ROM /.test(s0), "no ROM in ZX/FM: a fresh start runs ZX/FM's own ROM");
    check(own === 0xD000, "ZX/FM's own ROM: BORDER 2 typed and run, the border red");
    check(bad === 3, "a file that is no ROM ZX/FM knows: refused (3)");
    check(/^48K ZX\/FM ROM /.test(s1), "the 48K's ROM uploaded: the machine running goes on");
    check(/^48K FRAME/.test(s2), "the 48K picked: on its own ROM");
    seconds(2);
}
{   /* (AFTERGLOW off for the pictures' checks: the frame before under each would mix the demo's colours; the menu's
       own check below turns it on) */
    const click = (id) => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    click(7); ex.web_knob(0, 20); seconds(0.1); click(13); ex.web_knob(0, 2); seconds(0.1); ex.web_knob(2, -9); seconds(0.1);
    click(7); ex.web_knob(0, -20); seconds(0.1); click(7);   // (SCREEN, REC: its AFTERGLOW, OFF; back to FILES, closed)
}
let s = state();
console.log("switched on, 3 s: " + s);
check(/^48K FRAME/.test(s), "the 48K at power-on");
let px = fb();
png(outDir + "/emu-boot.png", px);
check(px[230 * 240 + 120] === px[20 * 240 + 120], "the screen drawn (the border's strips alike)");
const tap = new Uint8Array(fs.readFileSync(tapPath));
for (const m of [0, 1]) {
    const name = m ? "128K" : "48K";
    if (m) { sysex(0x14, [1]); seconds(3); }
    upload(1, tap);
    sysex(0x13);
    sq = ns = 0;
    seconds(m ? 8 : 5);
    sq = ns = 0;
    seconds(1);
    const rms = Math.round(Math.sqrt(sq / ns));
    px = fb();
    png(outDir + "/emu-demo-" + name.toLowerCase() + ".png", px);
    const top = new Set(), yellow = px.filter(c => c >> 11 >= 20 && (c >> 5 & 63) >= 40 && (c & 31) <= 10).length;
    for (let y = 0; y < 24; y++) top.add(px[y * 240 + 120]);
    s = state();
    console.log(name + ": " + s + "; the border's top strip " + top.size + " colours, " + yellow + " yellow pixels, the sound rms " + rms);
    check(/TAPE 4\/4/.test(s), name + ": the demo's 4 blocks loaded");
    check(top.size >= 4, name + ": the border's stripes");
    check(yellow > 100, name + ": the demo's title");
    check(rms > 300, name + ": the AY's tune");
    check(new RegExp("^" + name + " ").test(s), name + ": the machine");
}
{   /* the joystick from the page (SysEx 19, a gamepad's or the arrows'): Kempston's port, as BASIC reads it */
    sysex(0x14, [0]);
    seconds(3);
    const prog = "10 LET k=IN 31: BORDER k-8*INT (k/8): GO TO 10\nRUN\n";
    sysex(0x10, [...prog].map(c => c.charCodeAt(0)));
    seconds(5);
    const got = [];
    for (const d of [1, 2, 4, 0]) {
        sysex(0x19, [d]);
        seconds(0.5);
        got.push(fb()[5 * 240 + 120]);
    }
    console.log("the joystick (right, left, down, none): the border " + got.map(c => c.toString(16)).join(" "));
    check(got[0] === 0x001A && got[1] === 0xD000 && got[2] === 0x06A0 && got[3] === 0, "the joystick: Kempston's port");
}
{   /* GLO's menu from the panel: GLO opens it (the machine stands), SELECT picks a row, K1 / ALGORITHM change its
       value (stopping at both ends), EDIT runs an action and closes it, GLO closes it; its hints at the foot */
    const B_EDIT = 6, B_GLO = 7, B_REC = 13, K_SELECT = 0, K_ALG = 1, K_K1 = 2;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    const frame = () => +((/FRAME (\d+)/.exec(state()) || [0, -1])[1]);
    const led = id => new Uint8Array(ex.memory.buffer, ex.web_leds(), 64)[id];
    press(B_GLO);
    const f0 = frame();
    seconds(0.5);
    check(frame() === f0, "the menu: the machine stands while it is open");
    let px = fb();
    check(px[30 * 240 + 175] === 0xF800, "the menu: its box (the 128's look: its title bar's red stripe)");
    let hintY = 0;
    for (let y = 190; y < 216; y++) for (let x = 20; x < 220; x++) if (px[y * 240 + x] === 0x001A) hintY++;
    check(hintY > 50, "the menu: its hints (the controls' names in blue)");
    check(led(B_REC) === 255 && led(B_EDIT) === 0 && led(B_GLO) === 255 && led(9) === 0 && led(12) === 0,
          "the menu's lights: REC on a submenu (FILES, the first row), EDIT dark, GLO lit, SAVE and PLAY dark");
    turn(K_SELECT, 20);                                  // (SCREEN, the last row: stopping there)
    turn(K_SELECT, -1);                                  // (SOUND, a submenu)
    press(B_REC);                                        // (its OUTPUT)
    check(led(B_EDIT) === 0, "the menu: EDIT dark on a value row");
    turn(K_K1, 5);                                       // (MUTED, the last value: stopping there)
    check(/ MUTED/.test(state()), "the menu: K1 changes SOUND to MUTED");
    png(outDir + "/emu-menu.png", fb());
    turn(K_ALG, -1);
    check(!/ MUTED/.test(state()), "the menu: ALGORITHM changes it back (STEREO ACB)");
    turn(K_ALG, -5);                                     // (MONO)
    press(B_EDIT);                                       // (a value row: EDIT does nothing)
    check(frame() === f0, "the menu: EDIT on a value row runs nothing");
    press(B_GLO);                                        // (back: SOUND)
    turn(K_SELECT, -2); press(B_REC);                    // (MACHINE: its list, on the machine in use)
    turn(K_SELECT, 20); turn(K_SELECT, -7);              // (after the machines: RESET, NMI, FAST, SPEED, PAUSE, ZX PRINTER, the ROMs' two; RESET)
    check(led(B_EDIT) === 255 && led(B_REC) === 0, "the menu's lights: EDIT on an action (RESET), REC dark");
    press(B_EDIT);
    seconds(1);
    const f1 = frame();
    check(f1 >= 0 && f1 < 120, "the menu: EDIT runs RESET (the frames count again from 0: " + f1 + ")");
    check(fb()[30 * 240 + 175] !== 0xF800, "the menu: closed after RESET");
    press(B_GLO); press(B_REC); turn(K_SELECT, 20); press(B_EDIT); seconds(1);   // (MACHINE: ZX/FM'S ROM, its last row)
    const sOwn = state();
    press(B_GLO); press(B_REC); turn(K_SELECT, 20); turn(K_SELECT, -1); press(B_EDIT); seconds(1);   // (OWNER'S ROMS)
    const sBack = state();
    console.log("MACHINE's ROM rows: ZX/FM'S ROM picked: " + sOwn.slice(0, 22) + "; OWNER'S ROMS: " + sBack.slice(0, 12));
    check(/^48K ZX\/FM ROM /.test(sOwn) && /^48K FRAME/.test(sBack), "MACHINE's ROM rows: ZX/FM's picked, then the owner's");
    press(B_GLO); press(B_REC); turn(K_SELECT, -20); turn(K_SELECT, 2); press(B_EDIT);   // (MACHINE again: 16K, 48K, the 128K)
    seconds(2);
    const sm = state();
    press(B_GLO); press(B_REC); turn(K_SELECT, -20); press(B_EDIT);   // (its list on the 128K: the first, the 16K)
    seconds(3);
    const s16 = state();
    sysex(0x10, [..."BORDER (PEEK 23733=127)*2\n"].map(c => c.charCodeAt(0)));   /* (P-RAMT's high byte: 7F on a 16K) */
    seconds(3);
    const b16 = fb()[5 * 240 + 120];
    press(B_GLO); press(B_REC); turn(K_SELECT, -20); turn(K_SELECT, 1); press(B_EDIT);   // (the 48K)
    seconds(2);
    console.log("MACHINE's list: the 128K picked: " + sm.slice(0, 20) + "; the 16K: " + s16.slice(0, 20) + ", RAMTOP's border " + b16.toString(16) + "; the 48K: " + state().slice(0, 20));
    check(/^128K /.test(sm) && /^48K /.test(state()), "the menu: MACHINE is a list, EDIT starts the machine picked");
    check(/^16K /.test(s16) && b16 === 0xD000, "the 16K: the 48K's ROM finds RAM up to 32767 only (P-RAMT 7FFF: the border red)");
    press(B_GLO);
    press(B_GLO);
    const f2 = frame();
    seconds(0.5);
    check(frame() > f2, "the menu: GLO closes it (the machine goes on)");
    /* AFTERGLOW: the frame before under this one (at 50%: half of each where they differ), not adding up; OFF: none */
    const border = () => fb()[5 * 240 + 120];
    const watch = cmd => {
        const seen = new Set();
        sysex(0x10, [...cmd].map(c => c.charCodeAt(0)));
        for (let i = 0; i < 700; i++) { render(128); seen.add(border()); }
        return seen;
    };
    press(B_GLO); turn(K_SELECT, 20); press(B_REC); turn(K_SELECT, 2); turn(K_K1, -5); turn(K_K1, 3);
    press(B_GLO); press(B_GLO);                                      // (SCREEN, AFTERGLOW 50%)
    const white = border(), s50 = watch("BORDER 2\n");
    console.log("AFTERGLOW 50%, white to red: the border " + [...s50].map(c => c.toString(16)).join(" "));
    check(white === 0xD6BA && border() === 0xD000, "AFTERGLOW: white, then red");
    check(s50.has(0xD34D) && s50.size === 3, "AFTERGLOW 50%: one frame half white, half red between");
    press(B_GLO); press(B_REC); turn(K_SELECT, 2); turn(K_K1, -5); press(B_GLO); press(B_GLO);   // (OFF)
    const s0 = watch("BORDER 4\n");
    check(s0.size === 2 && border() === 0x06A0, "AFTERGLOW OFF: red, then green, nothing between");
    console.log("the menu: ok so far (" + fails + " failed)");
}
{   /* the library (the user area): files by name, listed (23), deleted (24); the menu's FILE and LOAD THE FILE */
    const files = () => {
        const out = [];
        for (let i = 0; i < 50; i++) {
            answers.length = 0;
            sysex(0x23, [i & 0x7F, i >> 7]);
            render(256);
            const a = answers.find(b => b[5] === 0x23);
            if (!a || a[8] === 0) { out.free = a ? a[9] | a[10] << 7 : -1; break; }
            const size = a[9] | a[10] << 7 | a[11] << 14;
            if (a[8] === 7) { out.romKB = (out.romKB || 0) + Math.ceil((size + 256) / 4096) * 4; continue; }   /* (the
                                                         * owner's ROMs, sent at the start: left out, their room counted) */
            out.push(String.fromCharCode(...a.slice(12, a.length - 1)) + " " + size);
        }
        return out;
    };
    upload(1, tap, "ZXFM-DEMO.TAP");
    seconds(0.5);
    let l = files();
    console.log("the library: " + l.join(", ") + "; " + l.free + " KB free");
    check(l.length === 3 && l[0] === "ZXFM-DEMO.TAP " + tap.length && /^TAPE \d+ /.test(l[2]) && l[2].endsWith(" " + tap.length), "the library: three, the newest first, by name");
    upload(1, tap, "ZXFM-DEMO.TAP");
    seconds(0.5);
    check(files().length === 3, "the library: the same name again replaces it");
    for (const i of [2, 1]) { answers.length = 0; sysex(0x24, [i, 0]); render(256); }
    l = files();
    check(l.length === 1 && l[0].startsWith("ZXFM-DEMO.TAP") && l.free === 404 - l.romKB, "the library: two deleted (" + l.free + " KB free: 412 but the settings' 4 and the ROMs' " + l.romKB + ")");
    /* long names: their start, ~, their end (Side A and Side B apart); a delete by name; a file not a tape refused, the
       old one of its name kept */
    const longA = "A VERY LONG GAME NAME (1985)(SOMEONE)(SIDE A).TAP", longB = longA.replace("SIDE A", "SIDE B");
    const fitted = s => s.length <= 32 ? s : s.slice(0, 15) + "~" + s.slice(-16);
    const bytesOf = s => [...s].map(c => c.charCodeAt(0));
    upload(1, tap, longA);
    seconds(0.5);
    upload(1, tap, longB);
    seconds(0.5);
    l = files();
    console.log("the library, long names: " + l.slice(0, 2).join(", "));
    check(l.length === 3 && l[0] === fitted(longB) + " " + tap.length && l[1] === fitted(longA) + " " + tap.length,
          "the library: long names fitted (start ~ end), Side A and Side B both kept");
    answers.length = 0; sysex(0x24, [0, 0, ...bytesOf(fitted(longA))]); render(256);   // (index 0 is B's: A's name goes)
    l = files();
    check(l.length === 2 && l[0].startsWith(fitted(longB)), "the library: a delete by name takes that file, wherever the list has it");
    answers.length = 0; sysex(0x24, [0, 0, ...bytesOf(fitted(longB))]); render(256);
    answers.length = 0;
    upload(1, new Uint8Array(3000).fill(0x55), "ZXFM-DEMO.TAP");
    seconds(0.5);
    const bad = answers.find(b => b[5] === 0x22);
    l = files();
    check(bad && bad[6] === 3 && l.length === 1 && l[0] === "ZXFM-DEMO.TAP " + tap.length,
          "the library: a file not a tape refused (3), the old one of its name kept");
    const B_EDIT = 6, B_GLO = 7, K_SELECT = 0, K_K1 = 2;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    sysex(0x14, [0]);                                    // (the 48K, the tape still in)
    seconds(2);
    press(B_GLO); turn(K_SELECT, -20); press(13); turn(K_SELECT, -20);   // (FILES, REC: the files, the newest picked)
    png(outDir + "/emu-menu-file.png", fb());
    press(13); press(B_EDIT);                            // (REC: the file's own actions; EDIT on the first: AUTOLOAD)
    seconds(6);
    const s = state();
    console.log("LOAD THE FILE: " + s);
    check(/TAPE 4\/4/.test(s) && /PC 80[0-9A-F]{2}/.test(s), "the menu: LOAD THE FILE puts the tape in and AUTOLOADs it (the demo runs)");
    /* the TAPE overlay (PLAY): the tape's blocks; PLAY puts it in at the one picked (no reset), EDIT AUTOLOADs from it */
    const B_PLAY = 12, frameNo = () => +((/FRAME (\d+)/.exec(state()) || [0, -1])[1]);
    sysex(0x14, [0]);
    seconds(2);
    sysex(0x10, [..."10 PAUSE 0\nRUN\n"].map(c => c.charCodeAt(0)));   // (a program running: PAUSE 0)
    seconds(4);
    press(B_PLAY);
    check(fb()[30 * 240 + 175] === 0xF800, "the TAPE overlay: PLAY opens it");
    turn(K_K1, 2);                                       // (its third block)
    png(outDir + "/emu-tape-overlay.png", fb());
    const fr0 = frameNo();
    press(B_PLAY);
    const s2 = state();
    console.log("the TAPE overlay, a program running, PLAY at the third block: " + s2);
    check(/TAPE 2\/4/.test(s2) && /^48K FRAME/.test(s2) && frameNo() >= fr0 && fb()[30 * 240 + 175] !== 0xF800,
          "the TAPE overlay: PLAY with a program running puts the tape at the block picked, no reset, closed");
    sysex(0x14, [0]);
    seconds(2);
    press(B_PLAY); turn(K_K1, -9); press(B_PLAY);        // (the machine idle in BASIC: PLAY loads, AUTOLOAD)
    seconds(6);
    const s2b = state();
    console.log("the TAPE overlay, idle, PLAY at the first block: " + s2b);
    check(/TAPE 4\/4/.test(s2b) && /PC 80[0-9A-F]{2}/.test(s2b), "the TAPE overlay: PLAY with the machine idle AUTOLOADs from the block picked (the demo runs)");
    press(B_PLAY); turn(K_K1, -9); press(B_EDIT);        // (EDIT from the first block: AUTOLOAD)
    seconds(6);
    const s3 = state();
    check(/TAPE 4\/4/.test(s3) && /PC 80[0-9A-F]{2}/.test(s3), "the TAPE overlay: EDIT AUTOLOADs from the block picked (the demo runs)");
    /* SEL in the overlay, FAST FORWARD: a load at its own speed (REAL+SOUND) made INSTANT where it stands, no reset; GLO:
       it goes on */
    const B_SEL = 3, frame = () => +((/FRAME (\d+)/.exec(state()) || [0, -1])[1]);
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 1); press(13); turn(K_SELECT, 4); turn(K_K1, -9); turn(K_K1, 2);
    press(B_GLO); press(B_GLO);                          // (TAPE, REC: TAPE LOADS REAL+SOUND)
    sysex(0x14, [0]);
    seconds(2);
    sysex(0x13);                                         // (AUTOLOAD)
    seconds(5);
    const s4 = state();
    press(B_PLAY); press(B_GLO);                         // (opened and closed: the signal goes on)
    const s5 = state();
    const f0 = frame();
    press(B_PLAY); press(B_SEL);
    seconds(3);
    const s6 = state();
    console.log("FAST FORWARD (SEL in the overlay): REAL+SOUND, 5 s: " + s4 + "; PLAY, GLO: " + s5 + "; PLAY, SEL, 3 s: " + s6);
    check(/PLAYING/.test(s4) && /PLAYING/.test(s5), "the TAPE overlay: GLO closes it, the load going on");
    check(/TAPE 4\/4/.test(s6) && /PC 80[0-9A-F]{2}/.test(s6) && frame() > f0, "the TAPE overlay: SEL, FAST FORWARD: the load done where it stands (no reset), in 3 s");
    seconds(3);                                          // (the tape quiet 2 s: FAST FORWARD over, TAPE LOADS's mode back)
    sysex(0x13);                                         // (AUTOLOAD again: at REAL+SOUND's own speed)
    seconds(3);
    const s7 = state();
    console.log("FAST FORWARD over, AUTOLOAD again, 3 s: " + s7);
    check(/PLAYING/.test(s7), "the TAPE overlay: FAST FORWARD for that load only: TAPE LOADS still REAL+SOUND after it");
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 1); press(13); turn(K_SELECT, 4); turn(K_K1, -9);
    press(B_GLO); press(B_GLO);                          // (TAPE LOADS INSTANT again for what follows)
    sysex(0x14, [0]);
    seconds(1);
}
{   /* SAVE / ARP: the current slot, a file of the library named after the tape in (ZXFM-DEMO 1.Z80, its pages coded),
       either model's; held, the SNAPSHOT overlay */
    const B_ARP = 10, B_SAVE = 9, K_SELECT = 0;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const hold = id => { ex.web_button(id, 1); seconds(0.8); ex.web_button(id, 0); seconds(0.1); };
    const type = t => { sysex(0x10, [...t].map(c => c.charCodeAt(0))); seconds(2); };
    const border = () => fb()[5 * 240 + 120];
    const slot = (n = 1) => {
        for (let i = 0; i < 50; i++) {
            answers.length = 0;
            sysex(0x23, [i & 0x7F, i >> 7]);
            render(256);
            const a = answers.find(b => b[5] === 0x23);
            if (!a || a[8] === 0) return -1;
            if (String.fromCharCode(...a.slice(12, a.length - 1)).endsWith(" " + n + ".Z80")) return a[9] | a[10] << 7 | a[11] << 14;
        }
        return -1;
    };
    sysex(0x14, [0]);
    seconds(3);
    type("BORDER 2\n");
    press(B_SAVE);
    seconds(1);
    const n48 = slot();
    type("BORDER 5\n");
    const cyan = border();
    press(B_ARP);
    seconds(1);
    console.log("SAVE / ARP, the 48K: slot 1 " + n48 + " B; the border " + cyan.toString(16) + " then " + border().toString(16));
    check(n48 > 0 && n48 < 49247 && cyan === 0x06BA && border() === 0xD000, "ARP: the 48K as SAVE left it (coded, its border red again)");
    sysex(0x14, [1]);
    seconds(3);
    press(B_SAVE);
    seconds(1);
    const n128 = slot();
    sysex(0x14, [0]);
    seconds(2);
    press(B_ARP);
    seconds(1);
    const s = state();
    console.log("SAVE / ARP, the 128K: slot 1 " + n128 + " B; " + s);
    check(n128 > 0 && n128 < 131182 && /^128K /.test(s), "ARP: the 128K's slot (the same file replaced) loads, the machine the 128K again");
    /* held: the SNAPSHOT overlay (SAVE mode), SELECT to slot 2, SAVE; ARP held: LOAD mode at the current slot (2), ARP */
    sysex(0x14, [0]);
    seconds(3);
    type("BORDER 4\n");
    hold(B_SAVE);
    const box = fb()[30 * 240 + 175];
    png(outDir + "/emu-snapshots.png", fb());
    ex.web_knob(K_SELECT, 1); seconds(0.1);
    press(B_SAVE);
    seconds(1);
    const n2 = slot(2);
    type("BORDER 1\n");
    hold(B_ARP);
    const box2 = fb()[30 * 240 + 175];
    press(B_ARP);
    seconds(1);
    console.log("the SNAPSHOT overlay: slot 2 " + n2 + " B; loaded back: the border " + border().toString(16));
    check(box === 0xF800 && n2 > 0 && box2 === 0xF800 && border() === 0x06A0 && fb()[30 * 240 + 175] !== 0xF800,
          "SAVE held: the SNAPSHOT overlay, slot 2 saved; ARP held: LOAD at the current slot (2), loaded (the border green again)");
}
{   /* the library kept by the page: the flash's image out, a fresh firmware with it written in before web_init */
    const gen = ex.web_flash_gen(), image = new Uint8Array(ex.memory.buffer, ex.web_flash(), ex.web_flash_len()).slice();
    const ex2 = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(wasmPath)), {}).exports;
    new Uint8Array(ex2.memory.buffer, ex2.web_flash(), image.length).set(image);
    ex2.web_init();
    for (let k = 0; k < 400; k++) ex2.web_render(128);
    new Uint8Array(ex2.memory.buffer, ex2.web_sysex_stage(), 7).set([0xF0, 0x7D, 0x50, 0x54, 0x5A, 0x01, 0xF7]);
    ex2.web_sysex_push(7);
    let line = "";
    for (let k = 0; k < 20 && !line; k++) {
        ex2.web_render(128);
        const n = ex2.web_sysex_out_len();
        if (n) { const a = new Uint8Array(ex2.memory.buffer, ex2.web_sysex_out(), n); line = String.fromCharCode(...a.slice(6, n - 1)); }
    }
    console.log("the library kept (" + image.length + " B, " + gen + " changes): a fresh start says " + line);
    check(gen > 0 && /FILES 8 /.test(line) && /^48K FRAME/.test(line), "the library kept by the page: its files found by a fresh start (the demo tape, slots 1 and 2, the five ROM files: the 48K starts)");
}
{   /* the screen's fits (GLO, SCREEN, FIT): the border red, BASIC's white paper; row 5 and row 120's left edge */
    const B_GLO = 7, B_REC = 13, K_SELECT = 0, K_K1 = 2;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    sysex(0x14, [0]);
    seconds(3);
    sysex(0x10, [..."BORDER 2\n"].map(c => c.charCodeAt(0)));
    seconds(2);
    const at = (x, y) => fb()[y * 240 + x];
    const seen = {};
    for (const [name, v] of [["FIT", 0], ["STRETCH", 1], ["CROP", 2], ["ZOOM", 3], ["BORDER", 4]]) {
        press(B_GLO); turn(K_SELECT, 20); press(B_REC); turn(K_K1, -9); if (v) turn(K_K1, v); press(B_GLO); press(B_GLO);
        seconds(0.5);
        seen[name] = [at(120, 5), at(2, 120)];
        png(outDir + "/emu-fit-" + name.toLowerCase() + ".png", fb());
    }
    console.log("the fits (row 5, row 120's left edge): " + Object.entries(seen).map(([n, v]) => n + " " + v.map(c => c.toString(16)).join("/")).join(", "));
    const red = 0xD000, white = 0xD6BA, black = 0;
    check(seen.FIT[0] === red && seen.STRETCH[0] === white && seen.CROP[0] === red && seen.ZOOM[0] === white &&
          seen.BORDER[0] === black && seen.BORDER[1] === red, "the fits: the border's lines in FIT and CROP, the picture at the top in STRETCH and ZOOM, black then the side border in BORDER");
    /* the filters in BORDER (4 to 3 both ways): NEAREST only the picture's colours, AVERAGE mixes too */
    const colours = () => { const c = new Set(); const p = fb(); for (let y = 30; y < 210; y++) for (let x = 0; x < 240; x++) c.add(p[y * 240 + x]); return c.size; };
    press(B_GLO); turn(K_SELECT, 20); press(B_REC); turn(K_SELECT, 1); turn(K_K1, -9); turn(K_K1, 1); press(B_GLO); press(B_GLO);
    seconds(0.5);
    const nearest = colours();
    press(B_GLO); press(B_REC); turn(K_SELECT, 1); turn(K_K1, -9); press(B_GLO); press(B_GLO);
    seconds(0.5);
    const average = colours();
    png(outDir + "/emu-fit-border-average.png", fb());
    console.log("BORDER's colours: NEAREST " + nearest + ", AVERAGE " + average);
    check(nearest <= 3 && average > nearest, "the filters: NEAREST the picture's colours only, AVERAGE blends");
    press(B_GLO); turn(K_SELECT, 20); press(B_REC); turn(K_K1, -9); press(B_GLO); press(B_GLO);   // (back to FIT)
    /* CROP's and ZOOM's pan (BASE: ALGORITHM, a cell a click): a line of text shifted by 8 pixels in CROP, by 10 (8 at
       1.25) in ZOOM, back again by a click the other way */
    sysex(0x10, [...'PRINT AT 10,0;"ABCDEFGHIJKLMNOPQRSTUVWXYZ012345"\n'].map(c => c.charCodeAt(0)));
    seconds(3);
    const rowOf = y => Array.from(fb().slice(y * 240, y * 240 + 240));
    const shifted = (a, b, d) => { for (let x = 0; x + d < 240; x++) if (b[x] !== a[x + d]) return false; return true; };
    const pan = (fit, y, d) => {
        press(B_GLO); turn(K_SELECT, 20); press(B_REC); turn(K_K1, -9); turn(K_K1, fit); press(B_GLO); press(B_GLO);
        seconds(0.5);
        const a = rowOf(y);
        turn(1, 1); seconds(0.3);
        const b = rowOf(y);
        turn(1, -1); seconds(0.3);
        const c = rowOf(y);
        return a.join() !== b.join() && shifted(a, b, d) && a.join() === c.join();
    };
    const pc = pan(2, 107, 8), pz = pan(3, 105, 10);
    press(B_GLO); turn(K_SELECT, 20); press(B_REC); turn(K_K1, -9); press(B_GLO); press(B_GLO);   // (back to FIT)
    console.log("the pan (ALGORITHM): CROP " + (pc ? "8 px a click" : "WRONG") + ", ZOOM " + (pz ? "10 px a click" : "WRONG"));
    check(pc && pz, "CROP's and ZOOM's pan: ALGORITHM moves the picture a cell (8 pixels; 10 in ZOOM), and back");
}
{   /* rows not drawn again equal a full redraw (SysEx 25: every row): the demo running, each fit, AFTERGLOW at 50% */
    const B_GLO = 7, B_REC = 13, K_SELECT = 0, K_K1 = 2;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    const fit = v => { press(B_GLO); turn(K_SELECT, 20); press(B_REC); turn(K_K1, -9); if (v) turn(K_K1, v); press(B_GLO); press(B_GLO); };
    const diffs = [];
    sysex(0x14, [0]);
    seconds(2);
    sysex(0x13);                                         // (AUTOLOAD: the demo, its border stripes moving)
    seconds(6);
    for (const [name, v] of [["FIT", 0], ["STRETCH", 1], ["CROP", 2], ["ZOOM", 3], ["BORDER", 4]]) {
        fit(v);
        seconds(1);
        press(B_GLO);                                    // (the machine stands: the menu)
        seconds(0.7);
        const a = fb().slice();
        sysex(0x25, [1]);
        seconds(0.7);
        const b = fb().slice();
        sysex(0x25, [0]);
        press(B_GLO);
        let d = 0;
        for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) d++;
        diffs.push(name + " " + d);
    }
    fit(0);
    console.log("rows kept against a full redraw (pixels that differ): " + diffs.join(", "));
    check(diffs.every(s => / 0$/.test(s)), "the LCD: the rows not drawn again are what a full redraw draws");
}
{   /* GLO's options kept: changed, the menu closed (SETTINGS written), a fresh start with the flash has them */
    const B_GLO = 7, B_REC = 13, K_SELECT = 0, K_K1 = 2;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 6); press(B_REC); turn(K_K1, 5); press(B_GLO); press(B_GLO);   // (MUTED)
    press(B_GLO); turn(K_SELECT, 20); press(B_REC); turn(K_K1, -9); turn(K_K1, 4); press(B_GLO); press(B_GLO);   // (FIT BORDER)
    seconds(0.5);
    const image = new Uint8Array(ex.memory.buffer, ex.web_flash(), ex.web_flash_len()).slice();
    const ex2 = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(wasmPath)), {}).exports;
    new Uint8Array(ex2.memory.buffer, ex2.web_flash(), image.length).set(image);
    ex2.web_init();
    for (let k = 0; k < 400; k++) ex2.web_render(128);
    new Uint8Array(ex2.memory.buffer, ex2.web_sysex_stage(), 7).set([0xF0, 0x7D, 0x50, 0x54, 0x5A, 0x01, 0xF7]);
    ex2.web_sysex_push(7);
    let line = "";
    for (let k = 0; k < 20 && !line; k++) {
        ex2.web_render(128);
        const n = ex2.web_sysex_out_len();
        if (n) { const a = new Uint8Array(ex2.memory.buffer, ex2.web_sysex_out(), n); line = String.fromCharCode(...a.slice(6, n - 1)); }
    }
    const top = new Uint16Array(ex2.memory.buffer, ex2.web_fb(), 240 * 240)[5 * 240 + 120];
    console.log("GLO's options kept (SOUND MUTED, FIT BORDER): a fresh start says " + line + "; row 5 " + top.toString(16));
    check(/ MUTED/.test(line) && top === 0 && /FILES \d+ /.test(line), "GLO's options kept: a fresh start has them (MUTED, BORDER's black top), the settings' file not listed");
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 6); press(B_REC); turn(K_K1, -5); press(B_GLO); press(B_GLO);   // (back: MONO, FIT)
    press(B_GLO); turn(K_SELECT, 20); press(B_REC); turn(K_K1, -9); press(B_GLO); press(B_GLO);
}
{   /* REC: 48 BASIC's SAVE into a new tape file of the library (named after its header), loaded back */
    const B_GLO = 7, B_EDIT = 6, B_REC = 13, K_SELECT = 0;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    const type = t => sysex(0x10, [...t].map(c => c.charCodeAt(0)));
    const list = () => {
        const out = [];
        for (let i = 0; i < 50; i++) {
            answers.length = 0;
            sysex(0x23, [i & 0x7F, i >> 7]);
            render(256);
            const a = answers.find(b => b[5] === 0x23);
            if (!a || a[8] === 0) break;
            out.push(String.fromCharCode(...a.slice(12, a.length - 1)) + " " + (a[9] | a[10] << 7 | a[11] << 14));
        }
        return out;
    };
    sysex(0x14, [0]);
    seconds(3);
    press(B_REC);
    const s0 = state();
    type("10 BORDER 2\nSAVE \"hello\"\n");
    seconds(5);
    type(" ");                                           // (Start tape, then press any key)
    seconds(3);
    const l = list();
    press(B_REC);
    const s1 = state();
    console.log("REC: " + (/ REC /.test(s0) ? "on" : "OFF") + "; the library: " + l.slice(0, 2).join(", ") + "; then " + (/ REC /.test(s1) ? "still on" : "off"));
    check(/ REC /.test(s0) && !/ REC /.test(s1) && l[0] === "hello.TAP 38", "REC: SAVE \"hello\" into hello.TAP (its header's block and its program's, 38 bytes)");
    sysex(0x14, [0]);                                    // (a reset: the program gone)
    seconds(3);
    press(B_GLO); turn(K_SELECT, -20); press(B_REC); turn(K_SELECT, -20); press(B_EDIT);   // (FILES: hello.TAP, the newest; EDIT loads it)
    seconds(5);
    type("RUN\n");
    seconds(2);
    const border = fb()[5 * 240 + 120];
    console.log("REC: hello.TAP loaded, RUN: the border " + border.toString(16));
    check(border === 0xD000, "REC: the recorded tape loads back (its program sets the border red)");
    /* the 128K: 128 BASIC's SAVE reaches 48 BASIC's SA-BYTES (ROM 1 paged): recorded the same way */
    const key = (k, shift) => { if (shift !== undefined) sysex(0x11, [shift, 0]); sysex(0x11, [k, 0]); seconds(0.15); sysex(0x11, [k, 1]); if (shift !== undefined) sysex(0x11, [shift, 1]); seconds(0.3); };
    sysex(0x14, [1]);
    seconds(3);
    key(24, 0); key(30); seconds(2);                      // (the menu: down, ENTER: 128 BASIC)
    press(B_REC);
    type("10 BORDER 4\nSAVE \"h128\"\n");
    seconds(6);
    type(" ");                                           // (Start tape, then press any key)
    seconds(3);
    const l2 = list();
    press(B_REC);
    console.log("REC on the 128K (128 BASIC): the library: " + l2.slice(0, 2).join(", ") + "; " + state().slice(0, 30));
    check(l2[0] === "h128.TAP 38", "REC on the 128K: 128 BASIC's SAVE \"h128\" into h128.TAP (38 bytes)");
    sysex(0x14, [0]);
    seconds(2);
}
{   /* REC with TAPE LOADS REAL: SAVE at its own speed (the pilot's 5 s, the stripes), the block taken from memory as
       SA-BYTES returns: the same 38 bytes as INSTANT's, loading back; BREAK (CAPS SHIFT and SPACE) in the pilot: nothing
       recorded. The owner's ROM's SA-BYTES, then ZX/FM's ROM's SA_REAL */
    const B_GLO = 7, B_EDIT = 6, B_REC = 13, K_SELECT = 0, K_K1 = 2;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    const type = t => sysex(0x10, [...t].map(c => c.charCodeAt(0)));
    const key = (k, shift) => { if (shift !== undefined) sysex(0x11, [shift, 0]); sysex(0x11, [k, 0]); seconds(0.15); sysex(0x11, [k, 1]); if (shift !== undefined) sysex(0x11, [shift, 1]); seconds(0.3); };
    const frame = () => +((/FRAME (\d+)/.exec(state()) || [0, -1])[1]);
    const toastNow = () => { answers.length = 0; sysex(0x02); render(256); const a = answers.find(b => b[5] === 0x02); return a ? String.fromCharCode(...a.slice(6, a.length - 1)) : ""; };
    const list = () => {
        const out = [];
        for (let i = 0; i < 50; i++) {
            answers.length = 0;
            sysex(0x23, [i & 0x7F, i >> 7]);
            render(256);
            const a = answers.find(b => b[5] === 0x23);
            if (!a || a[8] === 0) break;
            out.push(String.fromCharCode(...a.slice(12, a.length - 1)) + " " + (a[9] | a[10] << 7 | a[11] << 14));
        }
        return out;
    };
    const del = name => { answers.length = 0; sysex(0x24, [0, 0, ...name.split("").map(c => c.charCodeAt(0))]); render(256); seconds(0.5); };
    const tapeLoads = n => { press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 1); press(B_REC); turn(K_SELECT, 4); turn(K_K1, -9); turn(K_K1, n); press(B_GLO); press(B_GLO); };
    tapeLoads(1);                                        // (TAPE LOADS REAL)
    for (const own of [0, 1]) {
        const who = own ? "ZX/FM's ROM" : "the owner's ROM";
        const restart = () => { if (own) { press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 4); press(B_REC); turn(K_SELECT, 20); press(B_EDIT); } else sysex(0x12); seconds(3); };   // (ZX/FM's ROM: MACHINE's last row)
        restart();
        press(B_REC);
        const sR = state();
        type("10 BORDER 2\nSAVE \"real\"\n");
        seconds(1.5);
        key(10);                                         // (Start tape, then press any key: Q)
        const f0 = frame();
        let secs = -1, at1 = -1, stripes = 0;
        for (let i = 0; i < 300 && secs < 0; i++) {
            seconds(0.05);
            const c = fb()[5 * 240 + 120];
            if (i % 5 === 0 && (c === 0xD000 || c === 0x06BA || c === 0x001A || c === 0xD6A0)) stripes++;
            const l = list();
            if (at1 < 0 && l.length && /^real\.TAP 21$/.test(l[0])) at1 = (frame() - f0) / 50;
            if (l.length && /^real\.TAP 38$/.test(l[0])) secs = (frame() - f0) / 50;
        }
        press(B_REC);
        console.log("REC, REAL, " + who + " (" + sR.slice(0, 14) + "): the header in " + at1.toFixed(2) + " s, both blocks (38 bytes) in " + secs.toFixed(2) + " s; border samples in the stripes' colours " + stripes);
        check(at1 >= 4.5 && at1 < 6 && secs >= at1 + 2.9 && secs < at1 + 3.3 && stripes > 5, "REC with TAPE LOADS REAL (" + who + "): SAVE \"real\" at its own speed (the header after its 5 s pilot), real.TAP 38 bytes");
        restart();
        press(B_GLO); turn(K_SELECT, -20); press(B_REC); turn(K_SELECT, -20); press(B_EDIT);   // (FILES: real.TAP, the newest: loaded)
        seconds(own ? 12 : 12);
        type("RUN\n");
        seconds(2);
        const b = fb()[5 * 240 + 120];
        check(b === 0xD000, "REC with TAPE LOADS REAL (" + who + "): real.TAP loads back (at its own speed) and runs: the border red");
        del("real.TAP");
        /* SPACE alone held at a header's pilot end: the save stops (D), nothing of it recorded, no data after it */
        restart();
        press(B_REC);
        type("SAVE \"spc\"\n");
        seconds(1.5);
        key(10);
        seconds(4.3);
        sysex(0x11, [35, 0]);
        seconds(1.2);
        sysex(0x11, [35, 1]);
        let tP = "";
        for (let i = 0; i < 12 && !tP; i++) { seconds(0.25); tP = toastNow(); }
        seconds(6);
        const lP = list();
        press(B_REC);
        console.log("REC, REAL, " + who + ", SPACE alone at the header's pilot end: |" + tP + "|; the library's newest " + lP[0]);
        check(!/^spc/.test(lP[0] || "") && /^SAVE STOPPED: NOT RECORDED$/.test(tP), "REC with TAPE LOADS REAL (" + who + "): SPACE at the header's pilot end stops the save, nothing recorded");
        if (lP[0] && /^spc/.test(lP[0])) del(lP[0].replace(/ \d+$/, ""));
        /* BREAK held a second inside a header's pilot: not heard there (the original's way), the save goes on */
        restart();
        press(B_REC);
        type("SAVE \"hp\"\n");
        seconds(1.5);
        key(10);
        seconds(2);
        sysex(0x11, [0, 0]); sysex(0x11, [35, 0]);
        seconds(1);
        sysex(0x11, [35, 1]); sysex(0x11, [0, 1]);
        seconds(8);
        const l1 = list();
        press(B_REC);
        console.log("REC, REAL, " + who + ", BREAK inside the header's pilot: the library's newest " + l1[0] + "; " + state().slice(0, 40));
        check(/^hp\.TAP (25|38)$/.test(l1[0] || ""), "REC with TAPE LOADS REAL (" + who + "): BREAK held inside the header's pilot, the save goes on (hp.TAP)");
        if (l1[0]) del(l1[0].replace(/ \d+$/, ""));
        /* BREAK (CAPS SHIFT and SPACE) in a long block's data (SAVE "brk" CODE 16384,6912: 40 s of bits): stopped, nothing
           of it recorded (its header is) */
        restart();
        press(B_REC);
        type("SAVE \"brk\" CODE 16384,6912\n");
        seconds(4);
        key(10);
        seconds(12);                                     // (the header, then 2 s of the data's pilot, then its bits)
        const sB = state();
        sysex(0x11, [0, 0]); sysex(0x11, [35, 0]);       // (CAPS SHIFT and SPACE held a second: BREAK)
        seconds(1);
        sysex(0x11, [35, 1]); sysex(0x11, [0, 1]);
        let t = "";
        for (let i = 0; i < 12 && !t; i++) { seconds(0.25); t = toastNow(); }
        const sA = state();
        seconds(3);
        const l2 = list();
        press(B_REC);
        console.log("REC, REAL, " + who + ", BREAK in the data: " + sB.slice(0, 26) + " then " + sA.slice(0, 26) + "; |" + t + "|; the library's newest " + l2[0]);
        check(/^brk(\.| 2\.)TAP 21$/.test(l2[0] || "") && /^SAVE STOPPED: NOT RECORDED$/.test(t), "REC with TAPE LOADS REAL (" + who + "): BREAK in the data, that block not recorded (said so), its header kept");
        del(l2[0].replace(/ \d+$/, ""));
        if (own) { press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 4); press(B_REC); turn(K_SELECT, 20); turn(K_SELECT, -1); press(B_EDIT); seconds(1); }   // (OWNER'S ROMS)
        const sE = state();
        check(own ? /^48K FRAME/.test(sE) : true, "REC with TAPE LOADS REAL: back on the owner's ROMs");
    }
    {   /* the 128K on ZX/FM's ROM (its ROM 0 paged: 128 BASIC's SAVE reaching its own SA-BYTES), REAL: recorded */
        press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 4); press(B_REC); turn(K_SELECT, 20); press(B_EDIT); seconds(1);   // (ZX/FM'S ROM)
        sysex(0x14, [1]);
        seconds(3);
        key(24, 0); key(30); seconds(2);                  // (the menu: down, ENTER: 128 BASIC)
        const s128 = state();
        press(B_REC);
        type("10 BORDER 4\nSAVE \"r128\"\n");
        seconds(6);
        key(10);
        let l128 = [];
        for (let i = 0; i < 24; i++) { seconds(0.5); l128 = list(); if (/^r128\.TAP 38$/.test(l128[0] || "")) break; }
        press(B_REC);
        console.log("REC, REAL, the 128K on ZX/FM's ROM (" + s128.slice(0, 22) + "): the library's newest " + l128[0]);
        check(/^r128\.TAP 38$/.test(l128[0] || ""), "REC with TAPE LOADS REAL: the 128K on ZX/FM's ROM, 128 BASIC's SAVE recorded (r128.TAP 38)");
        if (l128[0] && /^r128/.test(l128[0])) del("r128.TAP");
        press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 4); press(B_REC); turn(K_SELECT, 20); turn(K_SELECT, -1); press(B_EDIT); seconds(1);   // (OWNER'S ROMS)
    }
    tapeLoads(0);                                        // (back to INSTANT)
    sysex(0x14, [0]);
    seconds(2);
}
{   /* SysEx 26: a library file read back whole (the page's GET, the tool's -ZxGet) */
    const all = [];
    for (let k = 0; k < 50; k++) {
        answers.length = 0;
        sysex(0x26, [0, 0, k & 0x7F, k >> 7]);
        render(256);
        const a = answers.find(b => b[5] === 0x26);
        if (!a) break;
        const body = a.slice(9, a.length - 1);
        let acc = 0, nb = 0;
        for (const v of body) { acc |= v << nb; nb += 7; if (nb >= 8) { all.push(acc & 0xFF); acc >>= 8; nb -= 8; } }
        if (!a[8]) break;
    }
    answers.length = 0; sysex(0x23, [0, 0]); render(256);
    const a23 = answers.find(b => b[5] === 0x23) || [];
    const first = String.fromCharCode(...a23.slice(12, a23.length - 1)), size = a23[9] | a23[10] << 7 | a23[11] << 14;
    const same = all.length === size && (first !== "ZXFM-DEMO.TAP" || all.every((v, i) => v === tap[i])) &&
                 (first !== "hello.TAP" || (all[0] === 19 && all[1] === 0 && all[2] === 0 && all[21] === 15));
    console.log("SysEx 26: file 0 (" + first + ", " + size + " B) read back, " + all.length + " B: " + all.slice(0, 8).join(" "));
    check(same, "SysEx 26: a library file read back byte for byte");
}
{   /* PALETTE (GLO, SCREEN): the picture's colours, the menus' kept; the demo in each */
    const B_GLO = 7, B_REC = 13, K_SELECT = 0, K_K1 = 2;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    const pal = v => { press(B_GLO); turn(K_SELECT, 20); press(B_REC); turn(K_SELECT, 3); turn(K_K1, -9); if (v) turn(K_K1, v); press(B_GLO); press(B_GLO); };
    sysex(0x14, [0]);
    seconds(3);
    const seen = {};
    for (const [name, v] of [["spectrum", 0], ["greyscale", 1], ["green", 2], ["amber", 3]]) {
        pal(v);
        seconds(0.5);
        seen[name] = fb()[5 * 240 + 120];
        if (v === 2) { press(B_GLO); seconds(0.3); seen.menuBox = fb()[30 * 240 + 175]; press(B_GLO); }
    }
    upload(1, tap, "ZXFM-DEMO.TAP");                     // (the newest tape again: AUTOLOAD takes it)
    seconds(0.5);
    sysex(0x13);                                         // (the demo, for the pictures)
    seconds(6);
    for (const [name, v] of [["green", 2], ["amber", 3], ["greyscale", 1], ["spectrum", 0]]) {
        pal(v);
        seconds(0.5);
        png(outDir + "/emu-palette-" + name + ".png", fb());
    }
    console.log("PALETTE: the white border " + Object.entries(seen).map(([n, c]) => n + " " + c.toString(16)).join(", "));
    check(seen.spectrum === 0xD6BA && seen.greyscale === 0xD6BA && seen.green === 0x36A6 && seen.amber !== 0xD6BA && seen.menuBox === 0xF800,
          "PALETTE: white as each palette has it; the menu's box keeps its colours");
}
{   /* TURBOSOUND (GLO, SOUND): a tone set up on the second AY (OUT 65533,254 picks it), then the first's A silenced: on,
       the tone goes on (the second's); off, every write was the first's: silence */
    const B_GLO = 7, B_REC = 13, K_SELECT = 0, K_K1 = 2;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    const ts = v => { press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 6); press(B_REC); turn(K_SELECT, 2); turn(K_K1, v ? 1 : -1); press(B_GLO); press(B_GLO); };   // (SOUND: OUTPUT, CHIP, TURBOSOUND)
    const run = v => {
        sysex(0x14, [0]);
        seconds(3);
        ts(v);
        console.log("  TURBOSOUND " + v + ": " + state().replace(/ LCD.*/, ""));
        sysex(0x10, [..."OUT 65533,254: OUT 65533,7: OUT 49149,62: OUT 65533,8: OUT 49149,15: OUT 65533,0: OUT 49149,100\n"].map(c => c.charCodeAt(0)));
        seconds(16);                                     // (typed key by key: then it runs)
        sysex(0x10, [..."OUT 65533,255: OUT 65533,8: OUT 49149,0\n"].map(c => c.charCodeAt(0)));
        seconds(8);
        sq = ns = 0;
        seconds(1);
        return Math.round(Math.sqrt(sq / ns));
    };
    const on = run(1), off = run(0);
    console.log("TURBOSOUND: the tone on the second AY, the first's A silenced: on rms " + on + ", off rms " + off);
    check(on > 300 && off < 100, "TURBOSOUND: the second AY heard; off, the same writes are the first's");
}
{   /* the keys' picture (a page change) stays till the first note key, button or knob is used, whatever its job; that
       first one does its own job too: here 08 C4 (CAPS SHIFT + 5) turns the border red while held */
    const type = t => { sysex(0x10, [...t].map(c => c.charCodeAt(0))); };
    const foot = () => Array.from(fb().slice(170 * 240, 238 * 240)).join(",");
    sysex(0x14, [0]);
    seconds(3);
    type("10 BORDER 1+(IN 63486=239 AND IN 65278=254)+2*(IN 32766=254): GO TO 10\nRUN\n");
    seconds(14);
    const plain = foot();
    ex.web_knob(6, 1); seconds(0.3); ex.web_knob(6, -1);   // (JOYSTICK, then GAME again: its picture)
    seconds(4);
    const shown = foot() !== plain;
    sysex(0x18, [7, 400 & 0x7F, 400 >> 7]);
    seconds(0.15);
    const border = fb()[5 * 240 + 120];
    seconds(0.6);
    const gone = foot() === plain;                      // (let go: the border as it was, the picture not back)
    console.log("the keys' picture: shown 4 s after the page changed " + shown + "; 08 pressed: gone " + gone + ", the border " + border.toString(16));
    check(shown && gone && border !== fb()[5 * 240 + 120], "the keys' picture stays till a key, which closes it and does its job (the border while held)");
}
{   /* the note keys' pages: GAME at power-on (08 C4: CAPS SHIFT + 5, the cursor's left; 01 F3: SPACE), PRESETS on:
       JOYSTICK (20 C5: the joystick's left, 01 F3: fire; Kempston) */
    const note = (n, ms) => { sysex(0x18, [n, ms & 0x7F, ms >> 7]); seconds(0.15); const c = fb()[5 * 240 + 120]; seconds(ms / 1000); return c; };
    const type = t => { sysex(0x10, [...t].map(c => c.charCodeAt(0))); };
    sysex(0x14, [0]);
    seconds(3);
    type("10 BORDER 1+(IN 63486=239 AND IN 65278=254)+2*(IN 32766=254): GO TO 10\nRUN\n");
    seconds(14);
    const g = [fb()[5 * 240 + 120], note(7, 400), note(0, 400)];
    ex.web_knob(6, 1);                                   // (PRESETS: the next page, JOYSTICK)
    seconds(0.5);
    png(outDir + "/emu-page-joystick.png", fb());
    sysex(0x14, [0]);
    seconds(3);
    type("10 LET k=IN 31: BORDER (k=2)*2+(k=16)*4+(k=0): GO TO 10\nRUN\n");
    seconds(12);
    const j = [fb()[5 * 240 + 120], note(19, 400), note(0, 400), note(26, 400)];
    ex.web_knob(6, -1);                                  // (back to GAME)
    seconds(0.5);
    png(outDir + "/emu-page-game.png", fb());
    console.log("the pages: GAME (none, 08, 01): " + g.map(c => c.toString(16)).join(" ") + "; JOYSTICK (none, 20, 01, 27): " + j.map(c => c.toString(16)).join(" "));
    check(g[0] === 0x001A && g[1] === 0xD000 && g[2] === 0xD000 + 0x001A, "GAME: 08 the cursor's left (CAPS SHIFT + 5), 01 SPACE");
    check(j[0] === 0x001A && j[1] === 0xD000 && j[2] === 0x06A0, "JOYSTICK: 20 the joystick's left, 01 fire (Kempston)");
}
{   /* a key map uploaded (.zxmap, kind 5): in use at once (its 01 Q over GAME's SPACE), the state names it; GLO's KEYS >
       MAP back to BASE; kept by the settings: a fresh start with the flash finds it again */
    const B_GLO = 7, B_EDIT = 6, B_REC = 13, K_SELECT = 0;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    const note = (n, ms) => { sysex(0x18, [n, ms & 0x7F, ms >> 7]); seconds(0.15); const c = fb()[5 * 240 + 120]; seconds(ms / 1000); return c; };
    const type = t => { sysex(0x10, [...t].map(c => c.charCodeAt(0))); };
    sysex(0x14, [0]);
    seconds(3);
    type("10 BORDER 1+(IN 64510=254)+2*(IN 32766=254): GO TO 10\nRUN\n");   // (Q: red; SPACE: magenta)
    seconds(12);
    const before = note(0, 400);
    const text = "MAP TEST KEYS\n# a map of the test's\nPARENT BASE\n01 KEY Q\n";
    upload(5, new Uint8Array([...text].map(c => c.charCodeAt(0))), "TEST.ZXMAP");
    seconds(1);
    const s1 = state();
    const after = note(0, 400);
    png(outDir + "/emu-map.png", fb());
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 5); press(B_REC);   // (KEYS: MAP first)
    press(B_REC); turn(K_SELECT, -20); press(B_EDIT);                    // (MAP's list: BASE, picked; closed: the settings written)
    seconds(1);
    const s2 = state(), base = note(0, 400);
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 5); press(B_REC); press(B_REC); turn(K_SELECT, 20); press(B_EDIT);
    seconds(1);
    const image = new Uint8Array(ex.memory.buffer, ex.web_flash(), ex.web_flash_len()).slice();
    const ex2 = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(wasmPath)), {}).exports;
    new Uint8Array(ex2.memory.buffer, ex2.web_flash(), image.length).set(image);
    ex2.web_init();
    for (let k = 0; k < 400; k++) ex2.web_render(128);
    new Uint8Array(ex2.memory.buffer, ex2.web_sysex_stage(), 7).set([0xF0, 0x7D, 0x50, 0x54, 0x5A, 0x01, 0xF7]);
    ex2.web_sysex_push(7);
    let line = "";
    for (let k = 0; k < 20 && !line; k++) {
        ex2.web_render(128);
        const n = ex2.web_sysex_out_len();
        if (n) { const a = new Uint8Array(ex2.memory.buffer, ex2.web_sysex_out(), n); line = String.fromCharCode(...a.slice(6, n - 1)); }
    }
    console.log("a map: before " + before.toString(16) + ", uploaded " + after.toString(16) + " (" + s1.replace(/ LCD.*/, "").replace(/.*TAPE \S+/, "") +
                "); BASE again " + base.toString(16) + " (" + s2.replace(/ LCD.*/, "").replace(/.*TAPE \S+/, "") + "); a fresh start: " + line.replace(/ LCD.*/, "").replace(/.*TAPE \S+/, ""));
    check(before === 0xD01A && after === 0xD000 && / MAP TEST KEYS/.test(s1) && base === 0xD01A && !/ MAP /.test(s2) &&
          / MAP TEST KEYS/.test(line),
          "a .zxmap: in use at once (01 Q, not SPACE), KEYS > MAP back to BASE, the choice kept through a fresh start");
    sysex(0x14, [0]);
    seconds(2);
}
{   /* a map named as the program: DEMO.ZXMAP's map ZXFM-DEMO in use while ZXFM-DEMO.TAP is in (chosen, then BASE
       chosen in the menu, another tape in: BASE; the demo tape back: its map again), the settings keeping the choice */
    const B_GLO = 7, B_EDIT = 6, B_REC = 13, B_PLAY = 12, K_SELECT = 0;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    const mapOf = () => (state().match(/ MAP (.*?)( LCD|$)/) || [])[1] || "BASE";
    const bytes = s => new Uint8Array([...s].map(c => c.charCodeAt(0)));
    upload(5, bytes("MAP ZXFM-DEMO\nPARENT BASE\n01 KEY Q\n"), "DEMO.ZXMAP");
    seconds(1);
    const m1 = mapOf();
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 5); press(B_REC); press(B_REC); turn(K_SELECT, -20); press(B_EDIT);
    seconds(1);
    const m2 = mapOf();
    const hdr = [0x00, 3, ...bytes("OTHER     "), 1, 0, 0, 0x80, 0, 0x80];       /* (a tape of a 1-byte CODE file) */
    const blk = b => { let x = 0; for (const v of b) x ^= v; return [b.length + 1 & 0xFF, b.length + 1 >> 8, ...b, x]; };
    upload(1, new Uint8Array([...blk(hdr), ...blk([0xFF, 0x55])]), "OTHER.TAP");
    seconds(1);
    const m3 = mapOf();
    press(B_PLAY); turn(K_SELECT, 1); press(B_PLAY);                     // (the TAPE overlay: the demo tape put in)
    seconds(2);
    const m4 = mapOf();
    sysex(0x14, [0]);                                                    // (a reset: the tape stays in, its map put away)
    seconds(1);
    const m5 = mapOf();
    upload(5, bytes("MAP LATER\nPARENT BASE\n01 KEY Q\n"), "LATER.ZXMAP");      // (a map with no program of its name yet: chosen)
    seconds(1);
    const m7 = mapOf();
    upload(1 | 0x40, new Uint8Array([...blk(hdr), ...blk([0xFF, 0x55])]), "LATER.TAP");   // (its program after it, only added)
    seconds(1);
    const m8 = mapOf();
    console.log("a map sent before its program: chosen " + m7 + "; the program's tape added: " + m8);
    check(m7 === "LATER" && m8 === "BASE", "a map chosen before its program came: the program's own then, the choice BASE again");
    for (const n of ["LATER.ZXMAP", "LATER.TAP"]) { answers.length = 0; sysex(0x24, [0, 0, ...bytes(n)]); render(256); }
    seconds(1);
    press(B_PLAY); press(B_PLAY);                                        // (the TAPE overlay: the same tape put in again)
    seconds(2);
    const m6 = mapOf();
    console.log("a program's map: uploaded " + m1 + ", BASE chosen " + m2 + ", another tape " + m3 + ", the demo tape back " + m4 +
                ", a reset " + m5 + ", the tape in again " + m6);
    check(m1 === "ZXFM-DEMO" && m2 === "BASE" && m3 === "BASE" && m4 === "ZXFM-DEMO" && m5 === "BASE" && m6 === "ZXFM-DEMO",
          "a map named as the program in its tape: in use while it is in, the map chosen otherwise and after a reset");
    sysex(0x13, []);                                                     // (AUTOLOAD: the demo running, its map)
    seconds(6);
    const k0 = mapOf();
    press(B_PLAY); turn(K_SELECT, 1); press(B_PLAY);                     // (the other tape put in as the demo runs)
    seconds(2);
    const k1 = mapOf(), kt = (state().match(/ TAPE (\d+\/\d+)/) || [])[1];
    console.log("another tape put in as the program runs: the map " + k0 + " -> " + k1 + ", the tape " + kt);
    check(k0 === "ZXFM-DEMO" && k1 === "ZXFM-DEMO" && /\/2$/.test(kt || ""), "a tape put in as a program runs (no reset): the program's map kept");
    sysex(0x14, [0]);                                                    // (a reset; the demo tape AUTOLOADed again, as before)
    seconds(2);
    press(B_PLAY); turn(K_SELECT, 1); press(B_PLAY);
    seconds(4);
    for (const n of ["DEMO.ZXMAP", "OTHER.TAP"]) { answers.length = 0; sysex(0x24, [0, 0, ...bytes(n)]); render(256); }
    seconds(1);
    sysex(0x14, [0]);
    seconds(2);
    check(mapOf() === "BASE", "its map file deleted: BASE again");
}
{   /* a +3 disk (.dsk) uploaded: drive A, the +2A/+3 started with it, its Loader running its DISK (the border red);
       FILES' EJECT THE DISK */
    const B_GLO = 7, B_EDIT = 6, B_REC = 13, K_SELECT = 0;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    const img = new Uint8Array(0x100 + 40 * 0x1300);   /* (as tests/zx/live_host.c's make_disk) */
    const put = (at, s) => { for (let i = 0; i < s.length; i++) img[at + i] = s.charCodeAt(i); };
    put(0, "MV - CPCEMU Disk-File\r\nDisk-Info\r\n");
    img[0x30] = 40; img[0x31] = 1; img[0x33] = 0x13;
    for (let t = 0; t < 40; t++) {
        const tr = 0x100 + t * 0x1300;
        put(tr, "Track-Info\r\n");
        img[tr + 0x10] = t; img[tr + 0x14] = 2; img[tr + 0x15] = 9; img[tr + 0x16] = 0x52; img[tr + 0x17] = 0xE5;
        for (let s = 0; s < 9; s++) { img[tr + 0x18 + 8 * s] = t; img[tr + 0x1A + 8 * s] = s + 1; img[tr + 0x1B + 8 * s] = 2; }
        img.fill(0xE5, tr + 0x100, tr + 0x100 + 9 * 512);
    }
    let d = 0x200;
    img.fill(0, d, d + 512);
    img.set([0, 0, 40, 9, 2, 1, 3, 2, 0x2A, 0x52], d);
    d = 0x100 + 0x1300 + 0x100;
    img[d] = 0; put(d + 1, "DISK       "); img.fill(0, d + 12, d + 32); img[d + 15] = 2; img[d + 16] = 2;
    d += 4 * 512;
    img.fill(0, d, d + 1024);
    put(d, "PLUS3DOS"); img.set([0x1A, 1, 0, 141, 0, 0, 0, 0, 13, 0, 10, 0, 13, 0], d + 8);
    let sum = 0; for (let i = 0; i < 127; i++) sum += img[d + i]; img[d + 127] = sum & 0xFF;
    img.set([0x00, 0x0A, 0x09, 0x00, 0xE7, 0x32, 0x0E, 0x00, 0x00, 0x02, 0x00, 0x00, 0x0D], d + 128);
    answers.length = 0;
    upload(4, img, "BORDER2.DSK");
    seconds(6);
    const s1 = state(), b1 = fb()[5 * 240 + 120];
    png(outDir + "/emu-disk.png", fb());
    press(9);                            // (SAVE: a slot keeps the disk)
    seconds(1);
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 2); press(B_REC); press(B_EDIT);   // (FILES, EJECT THE DISK)
    seconds(0.5);
    const s2 = state();
    press(10);                            // (ARP: the slot, its disk in again)
    seconds(1);
    const s3 = state();
    console.log("a slot keeps the disk: ejected, then the slot loaded: " + s3.replace(/ LCD.*/, ""));
    check(/ DISK/.test(s3) && /^\+2A\/\+3 /.test(s3), "a slot keeps the +3's disk: loaded, the disk in drive A again");
    {   /* +3 disk writes: +3 BASIC saves TEST (10 BORDER 4) to the disk; its changes kept in the library when the motor
           stops (fewer KB free); the disk out; the slot loaded (its disk in again, with its changes); LOAD "TEST": green */
        const key = (k, shift) => { if (shift !== undefined) sysex(0x11, [shift, 0]); sysex(0x11, [k, 0]); seconds(0.15); sysex(0x11, [k, 1]); if (shift !== undefined) sysex(0x11, [shift, 1]); seconds(0.3); };
        const type = t => { sysex(0x10, [...t].map(c => c.charCodeAt(0))); };
        const free = () => +(state().match(/ FREE (\d+)K/) || [0, -1])[1];
        const p3basic = () => { sysex(0x14, [4]); seconds(3); key(24, 0); key(30); seconds(2); };   /* (the menu, DOWN, ENTER) */
        p3basic();
        const f0 = free();
        type("10 BORDER 4\n");
        seconds(3);
        type("SAVE \"TEST\" LINE 10\n");
        seconds(8);
        const f1 = free();
        png(outDir + "/emu-disk-saved.png", fb());
        {   /* GET the disk: its directory (track 1, the sector at 0x100 + 0x1300 + 0x100) with TEST in; the image as sent without */
            let fi = -1;
            for (let i = 0; i < 40 && fi < 0; i++) { answers.length = 0; sysex(0x23, [i & 0x7F, i >> 7]); render(256); const a = answers.find(b => b[5] === 0x23); if (!a || !a[8]) break; if (String.fromCharCode(...a.slice(12, a.length - 1)) === "BORDER2.DSK") fi = i; }
            const all = [];
            for (let k = 0; k < 600 && fi >= 0; k++) {
                answers.length = 0;
                sysex(0x26, [fi & 0x7F, fi >> 7, k & 0x7F, k >> 7]);
                render(256);
                const a = answers.find(b => b[5] === 0x26);
                if (!a) break;
                let acc = 0, nb = 0;
                for (const v of a.slice(9, a.length - 1)) { acc |= v << nb; nb += 7; if (nb >= 8) { all.push(acc & 0xFF); acc >>= 8; nb -= 8; } }
                if (!a[8]) break;
            }
            const dir = 0x100 + 0x1300 + 0x100, has = (b) => { for (let i = dir; i < dir + 2048; i += 32) if (String.fromCharCode(...b.slice(i + 1, i + 5)) === "TEST") return true; return false; };
            console.log("GET a written disk: " + all.length + " B, TEST in its directory: " + has(all) + " (the image as sent: " + has(img) + ")");
            check(all.length === img.length && has(all) && !has(img), "GET of a written disk: the image with its changes in");
        }
        press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 2); press(B_REC); press(B_EDIT);   // (EJECT)
        seconds(1);
        const s4 = state();
        press(10);                        // (ARP: the slot, its disk in again)
        seconds(1);
        p3basic();
        type("LOAD \"TEST\"\n");
        seconds(6);
        const b = fb()[5 * 240 + 120];
        png(outDir + "/emu-disk-load.png", fb());
        console.log("+3 disk writes: free " + f0 + "K, after SAVE " + f1 + "K; ejected" + (/ DISK/.test(s4) ? " NOT" : "") + "; LOAD \"TEST\": the border " + b.toString(16));
        check(f1 > 0 && f1 <= f0 - 4 && !/ DISK/.test(s4) && b === 0x06A0, "+3 disk writes: SAVE to the disk, kept in the library, the disk in again, LOAD: the program");
    }
    {   /* a disk whose name is cut to 32 (sent as a longer one): its changes kept, not taken for another disk's */
        const key = (k, shift) => { if (shift !== undefined) sysex(0x11, [shift, 0]); sysex(0x11, [k, 0]); seconds(0.15); sysex(0x11, [k, 1]); if (shift !== undefined) sysex(0x11, [shift, 1]); seconds(0.3); };
        const type = t => { sysex(0x10, [...t].map(c => c.charCodeAt(0))); };
        const free = () => +(state().match(/ FREE (\d+)K/) || [0, -1])[1];
        press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 2); press(B_REC); press(B_EDIT);   // (EJECT)
        seconds(0.5);
        answers.length = 0; sysex(0x24, [0, 0, ...[..."BORDER2.DSK"].map(c => c.charCodeAt(0))]); render(256);   // (room for it)
        seconds(0.5);
        upload(4, img, "Head Over Heels (1987)(Ocean) side A.dsk");
        seconds(6);
        console.log("  a long-named disk in: " + state().replace(/ LCD.*/, ""));
        sysex(0x14, [4]); seconds(3); key(24, 0); key(30); seconds(2);
        const f0 = free();
        type("10 BORDER 1\n"); seconds(3);
        type("SAVE \"LONG\" LINE 10\n"); seconds(8);
        const f1 = free();
        console.log("a disk with a long name: free " + f0 + "K, after SAVE " + f1 + "K");
        check(f1 > 0 && f1 <= f0 - 4, "a disk whose name is cut to 32: its changes kept (not deleted as another's)");
    }
    {   /* FILES > NEW DISK: a blank +3 disk made in the library, in drive A; +3 BASIC saves NEW (10 BORDER 6) on it, LOAD
           "NEW": the border yellow */
        const key = (k, shift) => { if (shift !== undefined) sysex(0x11, [shift, 0]); sysex(0x11, [k, 0]); seconds(0.15); sysex(0x11, [k, 1]); if (shift !== undefined) sysex(0x11, [shift, 1]); seconds(0.3); };
        const type = t => { sysex(0x10, [...t].map(c => c.charCodeAt(0))); };
        press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 2); press(B_REC); press(B_EDIT);   // (EJECT)
        seconds(0.5);
        for (let i = 0; i < 40; i++) {   /* (the disks out of the library: room for a new one) */
            answers.length = 0; sysex(0x23, [i & 0x7F, i >> 7]); render(256);
            const a = answers.find(b => b[5] === 0x23);
            if (!a || !a[8]) break;
            if (a[8] === 4) { answers.length = 0; sysex(0x24, [i & 0x7F, i >> 7]); render(256); i = -1; }
        }
        seconds(0.5);
        press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 2); press(B_REC); turn(K_SELECT, 1); press(B_EDIT);   // (DISK: NEW DISK)
        seconds(4);
        const s1 = state();
        png(outDir + "/emu-new-disk.png", fb());
        key(24, 0); key(30); seconds(2);   // (+3 BASIC)
        type("10 BORDER 6\n"); seconds(3);
        type("SAVE \"NEW\" LINE 10\n"); seconds(8);
        sysex(0x14, [4]); seconds(3); key(24, 0); key(30); seconds(2);
        type("LOAD \"NEW\"\n"); seconds(6);
        const b = fb()[5 * 240 + 120];
        console.log("FILES > NEW DISK: " + s1.replace(/ LCD.*/, "") + "; NEW saved and loaded: the border " + b.toString(16));
        check(/^\+2A\/\+3 /.test(s1) && / DISK/.test(s1) && b === 0xD6A0, "FILES > NEW DISK: a blank +3 disk, saved on, loaded from");
    }
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 2); press(B_REC); press(B_EDIT);   // (out again for the tests after)
    seconds(0.5);
    for (let i = 0; i < 40; i++) {       /* (the disks out of the library too: room for the tests after, beside the ROMs) */
        answers.length = 0; sysex(0x23, [i & 0x7F, i >> 7]); render(256);
        const a = answers.find(b => b[5] === 0x23);
        if (!a || !a[8]) break;
        if (a[8] === 4) { answers.length = 0; sysex(0x24, [i & 0x7F, i >> 7]); render(256); i = -1; }
    }
    console.log("a +3 disk uploaded: " + s1.replace(/ LCD.*/, "") + "; the border " + b1.toString(16) + "; ejected: " + s2.replace(/ LCD.*/, ""));
    check(/^\+2A\/\+3 /.test(s1) && / DISK/.test(s1) && b1 === 0xD000 && !/ DISK/.test(s2), "a .dsk: in drive A, the +2A/+3 started with it, its Loader ran DISK (the border red); EJECT THE DISK");
    sysex(0x14, [0]);
    seconds(2);
}
{   /* a slot keeps the tape: the demo tape at 4/4 saved with slot 2, the tape to its start (TAPE 0/4), ARP: 4/4 again */
    const B_GLO = 7, B_EDIT = 6, B_REC = 13, B_SAVE = 9, B_ARP = 10, K_SELECT = 0;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    const tapeOf = () => (state().match(/ TAPE (\d+\/\d+)/) || [])[1];
    const t0 = tapeOf();
    press(B_SAVE);
    seconds(1);
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 1); press(B_REC); turn(K_SELECT, 2); press(B_EDIT);   // (TAPE, TAPE TO ITS START)
    seconds(0.5);
    const t1 = tapeOf();
    press(B_ARP);
    seconds(0.3);
    png(outDir + "/emu-slot-tape.png", fb());
    seconds(0.7);
    const t2 = tapeOf();
    console.log("a slot keeps its tape: " + t0 + ", to its start " + t1 + ", the slot loaded " + t2);
    check(t0 === "4/4" && t1 === "0/4" && t2 === "4/4", "a snapshot keeps the tape's state: loading it puts the tape back where it stood");
}
{   /* the MAPS screen: GLO held 0.8 s (a tap is the menu); SELECT, ALGORITHM; GLO closes */
    const B_GLO = 7, K_SELECT = 0, K_ALG = 1;
    ex.web_button(B_GLO, 1); seconds(0.8); ex.web_button(B_GLO, 0); seconds(0.2);
    const top = fb()[8 * 240 + 4];
    ex.web_knob(K_SELECT, 30); seconds(0.2);
    png(outDir + "/emu-maps.png", fb());
    ex.web_knob(K_ALG, 1); seconds(0.2);
    png(outDir + "/emu-maps-joystick.png", fb());
    ex.web_knob(K_ALG, -1); seconds(0.2);
    ex.web_button(B_GLO, 1); seconds(0.1); ex.web_button(B_GLO, 0); seconds(0.3);
    const s = state();
    console.log("the MAPS screen: opened by GLO held, closed by GLO: " + s.replace(/ LCD.*/, ""));
    check(top === 0 && !/MENU/.test(s), "GLO held: the MAPS screen (its top black), GLO closes it");
}
{   /* a macro: 01 MACRO BORDER RED (TYPE BORDER 2, KEY ENTER) on the 48K's BASIC: the border red */
    const bytes = s => new Uint8Array([...s].map(c => c.charCodeAt(0)));
    const border = () => fb()[5 * 240 + 120];
    sysex(0x14, [0]);
    seconds(3);
    upload(5, bytes("MACRO BORDER RED\n  TYPE BORDER 2\n  KEY ENTER\nMAP MACROS\nPARENT BASE\n01 MACRO \"BORDER RED\"\n"), "MACROS.ZXMAP");
    seconds(1);
    const b0 = border();
    sysex(0x18, [0, 100, 0]);
    seconds(3);
    const b1 = border();
    console.log("a macro: the border " + b0.toString(16) + ", 01 pressed: " + b1.toString(16));
    check(b0 === 0xD6BA && b1 === 0xD000, "a macro run by a key: TYPE BORDER 2, KEY ENTER (the border red)");
    answers.length = 0; sysex(0x24, [0, 0, ...bytes("MACROS.ZXMAP")]); render(256);
    sysex(0x14, [0]);
    seconds(2);
}
{   /* an upload's map: the file's first that can be in use (MINE, not BASE's GAME it also replaces), kept without the
       menu (a fresh start finds it); a line refused: its toast names the line */
    const bytes = s => new Uint8Array([...s].map(c => c.charCodeAt(0)));
    const mapOf = st => (st.match(/ MAP (.*?)( LCD|$)/) || [])[1] || "BASE";
    upload(5, bytes("MAP MINE\nPARENT BASE\n01 KEY Q\nMAP GAME\n01 KEY W\n"), "MINE.ZXMAP");
    seconds(1);
    const m1 = mapOf(state());
    const image = new Uint8Array(ex.memory.buffer, ex.web_flash(), ex.web_flash_len()).slice();
    const ex2 = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(wasmPath)), {}).exports;
    new Uint8Array(ex2.memory.buffer, ex2.web_flash(), image.length).set(image);
    ex2.web_init();
    for (let k = 0; k < 400; k++) ex2.web_render(128);
    new Uint8Array(ex2.memory.buffer, ex2.web_sysex_stage(), 7).set([0xF0, 0x7D, 0x50, 0x54, 0x5A, 0x01, 0xF7]);
    ex2.web_sysex_push(7);
    let line = "";
    for (let k = 0; k < 20 && !line; k++) {
        ex2.web_render(128);
        const n = ex2.web_sysex_out_len();
        if (n) { const a = new Uint8Array(ex2.memory.buffer, ex2.web_sysex_out(), n); line = String.fromCharCode(...a.slice(6, n - 1)); }
    }
    upload(5, bytes("MAP BAD ONE\nPARENT BASE\n01 KEY NOTAKEY\n"), "BAD.ZXMAP");
    seconds(0.3);
    png(outDir + "/emu-map-error.png", fb());
    for (const n of ["MINE.ZXMAP", "BAD.ZXMAP"]) { answers.length = 0; sysex(0x24, [0, 0, ...bytes(n)]); render(256); }
    seconds(1);
    const m3 = mapOf(state());
    console.log("an upload's map: " + m1 + "; a fresh start: " + mapOf(line) + "; files gone: " + m3);
    check(m1 === "MINE" && mapOf(line) === "MINE" && m3 === "BASE", "an upload's map: its first usable one, kept without the menu");
}
{   /* the knobs as a Kempston mouse: K1 MOUSE X 2, 01 MOUSE LEFT; BASIC reads its ports (FBDF X, FADF the buttons) */
    const bytes = s => new Uint8Array([...s].map(c => c.charCodeAt(0)));
    const border = () => fb()[5 * 240 + 120];
    sysex(0x14, [0]);
    seconds(3);
    upload(5, bytes("MAP ART\nPARENT BASE\nK1 MOUSE X 2\n01 MOUSE LEFT\n"), "ART.ZXMAP");
    seconds(0.5);
    sysex(0x10, [..."10 BORDER (IN 64479=6)*2+(IN 64223=253)*4: GO TO 10\nRUN\n"].map(c => c.charCodeAt(0)));
    seconds(14);
    const b0 = border();
    ex.web_knob(2, 3); seconds(0.3);
    const b1 = border();
    sysex(0x18, [0, 100, 3]); seconds(0.4);
    const b2 = border();
    seconds(3);
    console.log("a Kempston mouse: the border " + b0.toString(16) + ", K1 3 clicks " + b1.toString(16) + ", 01 held " + b2.toString(16));
    check(b0 === 0x0000 && b1 === 0xD000 && b2 === 0xD6A0, "knobs as a Kempston mouse: X by K1's clicks, 01 its left button (BASIC reads them)");
    answers.length = 0; sysex(0x24, [0, 0, ...bytes("ART.ZXMAP")]); render(256);
    sysex(0x14, [0]);
    seconds(2);
}
{   /* MOUSE AMX: the map's mouse an AMX: its buttons on port DF (0 down: 7 EXECUTE, 6 MOVE, 5 CANCEL), the Kempston
       mouse's ports quiet; BASIC reads them */
    const bytes = s => new Uint8Array([...s].map(c => c.charCodeAt(0)));
    const border = () => fb()[5 * 240 + 120];
    sysex(0x14, [0]);
    seconds(3);
    upload(5, bytes("MAP AMX TEST\nPARENT BASE\nMOUSE AMX\nK1 MOUSE X 1\n01 MOUSE LEFT\n03 MOUSE MIDDLE\n"), "AMX TEST.ZXMAP");
    seconds(0.5);
    sysex(0x10, [..."10 BORDER (IN 223=127)*2+(IN 223=191)*4: GO TO 10\nRUN\n"].map(c => c.charCodeAt(0)));
    seconds(14);
    const b0 = border();
    sysex(0x18, [0, 100, 3]); seconds(0.4);
    const b1 = border();
    seconds(3);
    sysex(0x18, [2, 100, 3]); seconds(0.4);
    const b2 = border();
    seconds(3);
    console.log("an AMX mouse: the border " + b0.toString(16) + ", 01 held (EXECUTE) " + b1.toString(16) + ", 03 held (MOVE) " + b2.toString(16));
    check(b0 === 0x0000 && b1 === 0xD000 && b2 === 0x06A0, "MOUSE AMX: its buttons on port DF (01 EXECUTE: 127, 03 MOVE: 191), BASIC reads them");
    answers.length = 0; sysex(0x24, [0, 0, ...bytes("AMX TEST.ZXMAP")]); render(256);
    sysex(0x14, [0]);
    seconds(2);
}
{   /* a snapshot names the program (no tape in): KNIGHT.Z80's slots are KNIGHT n.Z80, the map KNIGHT in use; a reset
       forgets it */
    const bytes = s => new Uint8Array([...s].map(c => c.charCodeAt(0)));
    const mapOf = st => (st.match(/ MAP (.*?)( LCD|$)/) || [])[1] || "BASE";
    const slotOf = () => { for (let i = 0; i < 60; i++) { answers.length = 0; sysex(0x23, [i & 0x7F, i >> 7]); render(256); const a = answers.find(b => b[5] === 0x23); if (!a || a[8] === 0) return ""; const n = String.fromCharCode(...a.slice(12, a.length - 1)); if (/^KNIGHT [1-8]\.Z80$/.test(n)) return n; } return ""; };
    upload(5, bytes("MAP KNIGHT\nPARENT BASE\n01 KEY Q\n"), "KNIGHT.ZXMAP");
    seconds(0.5);
    const B_GLO = 7, B_EDIT = 6, B_REC = 13, B_SAVE = 9, K_SELECT = 0;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.15); };
    press(B_GLO); ex.web_knob(K_SELECT, -20); seconds(0.1); ex.web_knob(K_SELECT, 5); seconds(0.1); press(B_REC); press(B_REC); ex.web_knob(K_SELECT, -20); seconds(0.1); press(B_EDIT);
    seconds(0.5);
    sysex(0x14, [0]);                    // (no tape: the 48K started again, the tape left out by the reset? the tape stays in)
    seconds(2);
    answers.length = 0; sysex(0x24, [0, 0, ...bytes("ZXFM-DEMO.TAP")]); render(256);   // (the demo tape out of the library: no tape)
    seconds(1);
    answers.length = 0; sysex(0x24, [0, 0, ...bytes("OTHER.TAP")]); render(256);
    seconds(1);
    const z = new Uint8Array(49179); z[19] = 0; z[23] = 0x00; z[24] = 0x80;   /* (a 48K .sna: SP 0x8000, the RAM empty) */
    z[27 + 0x8000 - 0x4000] = 0x00; z[27 + 0x8001 - 0x4000] = 0x00;
    upload(2, z, "KNIGHT.SNA");
    seconds(1);
    const m1 = mapOf(state());
    press(B_SAVE);
    seconds(0.3);
    png(outDir + "/emu-snap-prog.png", fb());
    seconds(0.7);
    const sl = slotOf();
    sysex(0x14, [0]);
    seconds(1);
    press(9);
    console.log("a snapshot's program: the map " + m1 + ", its slot " + sl);
    check(m1 === "KNIGHT" && /^KNIGHT [1-8]\.Z80$/.test(sl), "a snapshot loaded with no tape in names the program: its map, its slots");
    for (const n of ["KNIGHT.ZXMAP", "KNIGHT.SNA", sl]) { answers.length = 0; sysex(0x24, [0, 0, ...bytes(n)]); render(256); }
    seconds(1);
}
{   /* the ZX Printer (on the 48K, MACHINE > ZX PRINTER ON at the start): LPRINT's rows into the library, PRINTOUT 1.PRN
       (32 bytes a row) once the printer has stood a second; GET as a PNG (zxprn.js, the pages' own) */
    sysex(0x14, [0]);
    seconds(2);
    sysex(0x10, [..."LPRINT \"PRINTER TEST\"\n"].map(c => c.charCodeAt(0)));
    seconds(5);
    let fi = -1, size = 0, kind = 0;
    for (let i = 0; i < 50 && fi < 0; i++) {
        answers.length = 0; sysex(0x23, [i & 0x7F, i >> 7]); render(256);
        const a = answers.find(b => b[5] === 0x23);
        if (!a || !a[8]) break;
        if (/^PRINTOUT \d+\.PRN$/.test(String.fromCharCode(...a.slice(12, a.length - 1)))) { fi = i; kind = a[8]; size = a[9] | a[10] << 7 | a[11] << 14; }
    }
    const all = [];
    for (let k = 0; fi >= 0 && k < 50; k++) {
        answers.length = 0; sysex(0x26, [fi & 0x7F, fi >> 7, k & 0x7F, k >> 7]); render(256);
        const a = answers.find(b => b[5] === 0x26);
        if (!a) break;
        let acc = 0, nb = 0;
        for (const v of a.slice(9, a.length - 1)) { acc |= v << nb; nb += 7; if (nb >= 8) { all.push(acc & 0xFF); acc >>= 8; nb -= 8; } }
        if (!a[8]) break;
    }
    const vm = require("vm"), ctx = {};
    vm.createContext(ctx);
    vm.runInContext(fs.readFileSync(require("path").join(__dirname, "../../fw/web/zxprn.js"), "utf8") + "\nthis.f = zxPrnPng;", ctx);
    const pngb = ctx.f(Uint8Array.from(all)), dots = all.reduce((s, v) => s + (v ? 1 : 0), 0);
    const h = pngb[20] << 24 | pngb[21] << 16 | pngb[22] << 8 | pngb[23];
    fs.writeFileSync(outDir + "/emu-printout.png", pngb);
    console.log("the ZX Printer: " + (fi < 0 ? "no printout" : "kind " + kind + ", " + size + " B, " + all.length + " read back, " + dots + " bytes with dots") + "; its PNG " + pngb.length + " B, " + h + " rows");
    check(fi >= 0 && kind === 8 && size === 256 && all.length === 256 && dots > 20 && pngb[1] === 0x50 && h === 8,
          "the ZX Printer: LPRINT's line a printout of 8 rows in the library, read back, a PNG of it");
    {   /* the printout viewer: FILES, the printout (the newest), EDIT: its paper on the screen, GLO closes */
        const B_GLO = 7, B_EDIT = 6, B_REC = 13, K_SELECT = 0;
        const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
        const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
        press(B_GLO); turn(K_SELECT, -20); press(B_REC); turn(K_SELECT, -20); press(B_EDIT);
        seconds(0.5);
        const p = fb();
        let ink = 0, grey = 0;
        for (let y = 16; y < 24; y++) for (let x = 0; x < 240; x++) { const c = p[y * 240 + x]; if (c === 0) ink++; else grey++; }
        const below = p[40 * 240 + 120], bar = p[5 * 240 + 150];
        const shot = Array.from(p.slice(0, 240 * 240));
        press(B_GLO);
        seconds(0.3);
        const after = fb()[5 * 240 + 20];
        console.log("the printout viewer: the paper's 8 rows " + ink + " dark, " + grey + " grey; under them " + below.toString(16) + "; the title bar " + bar.toString(16) + "; closed: " + after.toString(16));
        check(ink > 40 && grey > 1000 && bar === 0 && below !== p[20 * 240 + 239] && after !== 0, "the printout viewer: EDIT on the printout in FILES shows its paper (8 rows, the text's dots), GLO closes it");
        png(outDir + "/emu-printout-view.png", Uint16Array.from(shot));
    }
    if (fi >= 0) { answers.length = 0; sysex(0x24, [fi & 0x7F, fi >> 7, ...[..."PRINTOUT 1.PRN"].map(c => c.charCodeAt(0))]); render(256); }
    seconds(1);
}
{   /* a tape for the 128K (its BASIC uses PLAY) on the 48K: THIS TAPE NEEDS A 128K when it goes in and at AUTOLOAD, the
       machine left as it is; on the 128K, AUTOLOAD's own toast (TAPE LOADER) */
    const blk = b => { let x = 0; for (const v of b) x ^= v; return [(b.length + 1) & 0xFF, (b.length + 1) >> 8, ...b, x]; };
    const lines = [0, 10, 5, 0, 0xA4, 0x22, 0x61, 0x22, 0x0D];   // (10 PLAY "a")
    const tap = new Uint8Array([...blk([0, 0, ..."PLAY TEST ".split("").map(c => c.charCodeAt(0)), lines.length, 0, 0, 0x80, lines.length, 0]),
                                ...blk([0xFF, ...lines])]);
    const toastNow = () => { answers.length = 0; sysex(0x02); render(256); const a = answers.find(b => b[5] === 0x02); return a ? String.fromCharCode(...a.slice(6, a.length - 1)) : "(no answer)"; };
    sysex(0x14, [0]);
    seconds(3);
    upload(1, tap, "PLAY TEST.TAP");
    render(256);
    const t1 = toastNow();
    seconds(5);
    sysex(0x13);
    seconds(0.5);
    const t2 = toastNow(), s48 = state();
    seconds(5);
    sysex(0x14, [1]);
    seconds(3);
    sysex(0x13);
    seconds(0.5);
    const t3 = toastNow(), s128 = state();
    console.log("a tape for the 128K: sent on the 48K |" + t1 + "|, AUTOLOAD |" + t2 + "| (" + s48.slice(0, 4) + "); on the 128K |" + t3 + "|");
    check(t1 === "THIS TAPE NEEDS A 128K" && t2 === "THIS TAPE NEEDS A 128K" && /^48K/.test(s48),
          "a tape whose BASIC uses PLAY, on the 48K: THIS TAPE NEEDS A 128K (sent, AUTOLOAD), the machine kept");
    check(t3 === "TAPE LOADER" && /^128K/.test(s128), "the same tape on the 128K: AUTOLOAD's own toast");
    answers.length = 0; sysex(0x24, [0, 0, ..."PLAY TEST.TAP".split("").map(c => c.charCodeAt(0))]); render(256);
    sysex(0x14, [0]);
    seconds(2);
}
{   /* a macro recorded on the FM-1 (GLO > KEYS > MACROS > RECORD): BORDER 2 and ENTER typed (the Spectrum's keys over
       SysEx), GLO, then 05 given it; on a fresh 48K, 05 types it again: the border red. MY MACROS.ZXMAP deleted after */
    const B_EDIT = 6, B_GLO = 7, B_REC = 13, K_SELECT = 0;
    const press = id => { ex.web_button(id, 1); seconds(0.1); ex.web_button(id, 0); seconds(0.1); };
    const turn = (k, n) => { ex.web_knob(k, n); seconds(0.1); };
    const zkey = k => { sysex(0x11, [k, 0]); seconds(0.12); sysex(0x11, [k, 1]); seconds(0.2); };
    const toastNow = () => { answers.length = 0; sysex(0x02); render(256); const a = answers.find(b => b[5] === 0x02); return a ? String.fromCharCode(...a.slice(6, a.length - 1)) : "(no answer)"; };
    const border = () => fb()[5 * 240 + 120];
    sysex(0x14, [0]);
    seconds(3);
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 5); press(B_REC);   // (KEYS)
    turn(K_SELECT, 3); press(B_REC);                                     // (MACROS)
    turn(K_SELECT, -20); press(B_EDIT);                                  // (RECORD)
    seconds(0.5);
    const t0 = toastNow();
    zkey(39); zkey(16); zkey(30);                                        // (B: BORDER in K mode, 2, ENTER)
    seconds(0.5);
    const b0 = border();
    press(B_GLO);
    seconds(0.3);
    const t1 = toastNow();
    sysex(0x18, [4, 100, 0]);                                            // (05 held: its key)
    seconds(1);
    const t2 = toastNow();
    sysex(0x14, [0]);                                                    // (a fresh 48K)
    seconds(3);
    const b1 = border();
    sysex(0x18, [4, 100, 0]);                                            // (05: the macro)
    seconds(3);
    const b2 = border();
    console.log("a macro recorded: |" + t0 + "|, the border " + b0.toString(16) + "; GLO |" + t1 + "|; 05 |" + t2 + "|; a fresh 48K " + b1.toString(16) + ", 05: " + b2.toString(16));
    check(/^RECORDING MACRO \d+: GLO STOPS$/.test(t0) && b0 === 0xD000 && /^MACRO \d+: PRESS A KEY FOR IT$/.test(t1) && /^MACRO \d+ ON 05$/.test(t2) &&
          b1 !== 0xD000 && b2 === 0xD000, "a macro recorded (RECORD, GLO, its key 05), played on a fresh 48K by 05: the border red");
    press(B_GLO); turn(K_SELECT, -20); turn(K_SELECT, 5); press(B_REC);   // (KEYS > MACROS > MACRO 1 > DELETE)
    turn(K_SELECT, 3); press(B_REC); turn(K_SELECT, 1); press(B_REC); turn(K_SELECT, 2); press(B_EDIT);
    seconds(0.3);
    const t3 = toastNow();
    press(B_GLO); press(B_GLO); press(B_GLO);
    seconds(0.5);
    let mine = 0;
    for (let i = 0; i < 40; i++) {
        answers.length = 0; sysex(0x23, [i & 0x7F, i >> 7]); render(256);
        const a = answers.find(b => b[5] === 0x23);
        if (!a || !a[8]) break;
        if (/^MY MACROS\.ZXMAP$/.test(String.fromCharCode(...a.slice(12, a.length - 1)))) mine = 1;
    }
    console.log("DELETE in MACROS: |" + t3 + "|; MY MACROS.ZXMAP " + (mine ? "still there" : "without macros"));
    check(/^DELETED: MACRO \d+$/.test(t3), "MACROS > a macro > DELETE: deleted");
    answers.length = 0; sysex(0x24, [0, 0, ..."MY MACROS.ZXMAP".split("").map(c => c.charCodeAt(0))]); render(256);
    seconds(1);
}
{   /* a TR-DOS disk (ZX/FM's own, tools/zxfm_trd.py: its boot 10 BORDER 2): sent without the TR-DOS ROM, booted on ZX/FM's
       ROMs and TR-DOS (the border red); the owner's TR-DOS ROM (5.04, found by its CRC-32 under ZXFM_CORPUS) sent, the disk
       sent again (an AMX mouse's map in use): the Pentagon on the owner's ROMs, its Beta 128 booting the disk, the border red */
    const crcT = []; for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; crcT[n] = c >>> 0; }
    const crc32 = b => { let c = 0xFFFFFFFF; for (const v of b) c = crcT[(c ^ v) & 0xFF] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
    const findRom = dir => { for (const e of fs.readdirSync(dir, { withFileTypes: true }).sort((a, b) => a.name < b.name ? -1 : 1)) {
        const p = dir + "/" + e.name;
        if (e.isDirectory()) { const r = findRom(p); if (r) return r; }
        else if (/\.rom$/i.test(e.name) && fs.statSync(p).size === 16384 && crc32(fs.readFileSync(p)) === 0xBA310874) return p;
    } return ""; };
    const tr = process.env.ZXFM_CORPUS && fs.existsSync(process.env.ZXFM_CORPUS) ? findRom(process.env.ZXFM_CORPUS) : "";
    const trd = outDir + "/zxfm-boot.trd";
    if (fs.existsSync(trd)) {
        for (let i = 0; i < 40; i++) {   /* (the disks out of the library: room) */
            answers.length = 0; sysex(0x23, [i & 0x7F, i >> 7]); render(256);
            const a = answers.find(b => b[5] === 0x23);
            if (!a || !a[8]) break;
            if (a[8] === 4) { answers.length = 0; sysex(0x24, [i & 0x7F, i >> 7]); render(256); i = -1; }
        }
        const img = new Uint8Array(fs.readFileSync(trd));
        upload(4, img, "ZXFM BOOT.TRD");
        seconds(8);
        const s0 = state(), b0 = fb()[5 * 240 + 120];
        console.log("a TR-DOS disk without TR-DOS's ROM: " + s0.replace(/ LCD.*/, "") + "; the border " + b0.toString(16));
        check(/^PENTAGON /.test(s0) && / DISK/.test(s0) && / ZX\/FM ROM/.test(s0) && b0 === 0xD000,
              "a TR-DOS disk without TR-DOS's ROM: the Pentagon boots it on ZX/FM's ROMs and TR-DOS (the border red)");
    }
    if (tr && fs.existsSync(trd)) {
        const img = new Uint8Array(fs.readFileSync(trd));
        upload(7, new Uint8Array(fs.readFileSync(tr)), "TRDOS.ROM");
        seconds(0.5);
        upload(5, new Uint8Array([..."MAP AMX ON\nPARENT BASE\nMOUSE AMX\nK1 MOUSE X 1\n01 MOUSE LEFT\n"].map(c => c.charCodeAt(0))), "AMX ON.ZXMAP");
        seconds(0.5);                    /* (an AMX in use: its PIO shares 5F and 7F, the Beta's while its ROM is in) */
        upload(4, img, "ZXFM BOOT.TRD");
        seconds(8);
        const s = state(), px = fb(), b = px[5 * 240 + 120];
        png(outDir + "/emu-trdos.png", px);
        console.log("a TR-DOS disk with TR-DOS's ROM: " + s.replace(/ LCD.*/, "") + "; the border " + b.toString(16));
        check(/^PENTAGON /.test(s) && / DISK/.test(s) && !/ ZX\/FM ROM/.test(s) && b === 0xD000,
              "a TR-DOS disk and TR-DOS's ROM sent: the Pentagon boots it on the owner's ROMs (its boot: the border red)");
    } else
        console.log("a TR-DOS disk: skipped (no TR-DOS 5.04 ROM under ZXFM_CORPUS)");
}
console.log(fails ? "emulator (node): " + fails + " FAILED" : "emulator (node): ok");
process.exit(fails ? 1 : 0);
