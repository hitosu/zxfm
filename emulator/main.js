/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* ZX/FM emulator: the page. The virtual FM-1 (../panel/), and behind it ZX/FM's firmware compiled to WebAssembly, run
 * by the audio worklet (worklet.js): the screen, the LEDs and the sound are the firmware's. The first click or key
 * switches it on (browsers allow sound only after one, and the sound runs the device's time).
 *
 * The page talks to the firmware as a computer does over USB (specs/debug.md): tapes and snapshots go in as uploads,
 * the computer's keyboard as the Spectrum's keys, AUTOLOAD, RESET and the machine as their commands. A real FM-1 is
 * worked from the INTERFACE page (interface/).
 * The firmware: window.ZXFM_WASM (the one-file page carries it), else ../build/emulator/zxfm.wasm.js.
 * In the browser's console: window.fm1 (the panel), window.emu. */
(function () {
    "use strict";
    const $ = id => document.getElementById(id);
    const dev = PTFM.createDevice($("fm1"));
    window.fm1 = dev;
    const status = (t, warn) => { $("state").textContent = t; $("state").classList.toggle("warn", !!warn); };

    /* ------------------------------------------------------------------ the screen --- */
    const img = new ImageData(240, 240);
    for (let i = 3; i < img.data.length; i += 4) img.data[i] = 255;
    const C5 = [], C6 = [];
    for (let i = 0; i < 64; i++) {
        C6[i] = Math.floor(i * 255 / 63);
        if (i < 32) C5[i] = Math.floor(i * 255 / 31);
    }
    let due = false;
    function rows(y0, buf) {
        const px = new Uint16Array(buf);
        for (let i = 0, o = y0 * 240 * 4; i < px.length; i++, o += 4) {
            const c = px[i];
            img.data[o] = C5[c >> 11];
            img.data[o + 1] = C6[c >> 5 & 63];
            img.data[o + 2] = C5[c & 31];
        }
        if (!due) {
            due = true;
            requestAnimationFrame(() => { due = false; dev.glass.putImageData(img, 0, 0); dev.present(); });
        }
    }

    /* ---------------------------------------------------------------- the firmware --- */
    const emu = { on: false, ctx: null, node: null, queue: [], fw: null, waiting: null };
    window.emu = emu;
    const b64 = s => {
        const bin = atob(s), u = new Uint8Array(bin.length);
        for (let i = 0; i < bin.length; i++) u[i] = bin.charCodeAt(i);
        return u;
    };
    function loadScript(src) {
        return new Promise(resolve => {
            const s = document.createElement("script");
            s.src = src;
            s.onload = () => resolve(true);
            s.onerror = () => { s.remove(); resolve(false); };
            document.head.appendChild(s);
        });
    }
    const found = (async () => {
        if (!window.ZXFM_WASM) await loadScript("../build/emulator/zxfm.wasm.js");
        if (window.ZXFM_WASM) emu.fw = b64(window.ZXFM_WASM.wasm);
        else status("NO FIRMWARE: emulator/build.py makes it", true);
    })();

    function send(m, transfer) {
        if (emu.node && emu.on) emu.node.port.postMessage(m, transfer || []);
        else emu.queue.push(m);                      /* (until it is switched on) */
    }
    /* the library kept by the browser (IndexedDB, this page's own): its image, as the firmware's flash holds it */
    function idb() {
        return new Promise((ok, no) => {
            const r = indexedDB.open("zxfm-emulator", 1);
            r.onupgradeneeded = () => r.result.createObjectStore("kept");
            r.onsuccess = () => ok(r.result);
            r.onerror = () => no(r.error);
        });
    }
    async function keptFlash() {
        try {
            const db = await idb();
            return await new Promise(ok => {
                const q = db.transaction("kept").objectStore("kept").get("flash");
                q.onsuccess = () => ok(q.result instanceof ArrayBuffer ? q.result : null);
                q.onerror = () => ok(null);
            });
        } catch (_) { return null; }
    }
    async function keepFlash(image) {
        try {
            const db = await idb();
            db.transaction("kept", "readwrite").objectStore("kept").put(image, "flash");
        } catch (_) { /* (not kept: a private window, storage off) */ }
    }
    function onWorklet(m) {
        if (m.t === "frame") rows(m.y0, m.px);
        else if (m.t === "flash") keepFlash(m.image);
        else if (m.t === "leds") m.leds.forEach((v, id) => dev.led(id, v / 255));
        else if (m.t === "sysex") onSysex(m.bytes);
        else if (m.t === "ready") {
            emu.on = true;
            status("ON");
            emu.queue.splice(0).forEach(q => emu.node.port.postMessage(q));
        } else if (m.t === "fault") {
            emu.on = false;
            status("THE FIRMWARE STOPPED: " + m.text, true);
        }
    }

    let starting = null;
    function powerOn() {
        if (starting) return starting;
        starting = (async () => {
            await found;
            if (!emu.fw) return;
            let ctx;
            try { ctx = new AudioContext({ sampleRate: 44100, latencyHint: "interactive" }); }
            catch (_) { ctx = new AudioContext({ latencyHint: "interactive" }); }
            const src = ZXFM.emuWorkletSource;
            let err = null;
            for (const url of ["data:text/javascript;charset=utf-8," + encodeURIComponent(src),
                               () => URL.createObjectURL(new Blob([src], { type: "text/javascript" }))]) {
                try {
                    await ctx.audioWorklet.addModule(typeof url === "function" ? url() : url);
                    err = null;
                    break;
                } catch (e) { err = e; }
            }
            if (err) throw err;
            const node = new AudioWorkletNode(ctx, "zxfm-emulator", { numberOfInputs: 0, outputChannelCount: [2] });
            node.connect(ctx.destination);
            node.port.onmessage = e => onWorklet(e.data);
            emu.ctx = ctx;
            emu.node = node;
            const wasm = emu.fw.slice().buffer, flash = await keptFlash();
            node.port.postMessage({ t: "load", wasm, flash }, flash ? [wasm, flash] : [wasm]);
            if (ctx.state !== "running") ctx.resume().catch(() => {});
        })();
        starting.catch(e => { starting = null; status("COULD NOT SWITCH ON: " + e, true); });
        return starting;
    }
    function gesture() {
        if (emu.ctx && emu.ctx.state === "suspended") emu.ctx.resume().catch(() => {});
        powerOn();
    }
    window.addEventListener("pointerup", gesture, { capture: true });
    window.addEventListener("pointerdown", ev => { if (ev.pointerType === "mouse") gesture(); }, { capture: true });
    window.addEventListener("click", gesture, { capture: true });
    window.addEventListener("keydown", gesture, { capture: true });

    /* the panel's input to the firmware */
    dev.on("button", ev => send({ t: "btn", id: ev.id, down: ev.down }));
    dev.on("note", ev => send({ t: "note", id: ev.note, down: ev.down }));
    dev.on("encoder", ev => send({ t: "knob", id: ev.id, step: ev.step }));

    /* -------------------------------------------------------------------- SysEx --- */
    const HEAD = [0xF0, 0x7D, 0x50, 0x54, 0x5A];
    const sx = (cmd, body) => send({ t: "sysex", bytes: new Uint8Array([...HEAD, cmd, ...(body || []), 0xF7]) });
    const pageWait = {};                             /* this page's machine: a command's answer awaited */
    function pageAsk(cmd, body) {
        return new Promise(resolve => { pageWait[cmd] = resolve; sx(cmd, body); setTimeout(() => {
            if (pageWait[cmd] === resolve) { delete pageWait[cmd]; resolve(null); } }, 3000); });
    }
    function unpack7(a, from, to) {                  /* (the firmware's pack7 undone) */
        const out = [];
        let acc = 0, nb = 0;
        for (let i = from; i < to; i++) {
            acc |= (a[i] & 0x7F) << nb;
            nb += 7;
            if (nb >= 8) { out.push(acc & 0xFF); acc >>>= 8; nb -= 8; }
        }
        return out;
    }
    /* a library's files (SysEx 23: each, the newest first, then the room), through ask (this page's or the FM-1's),
     * listed in el, each with DELETE (SysEx 24, then the list again) */
    async function showFiles(askFn, el, title, say) {
        const files = [];
        let room = [0, 0];
        for (let i = 0; i < 120; i++) {
            const a = await askFn(0x23, [i & 0x7F, i >> 7]);
            if (!a) { say("THE LIBRARY DID NOT ANSWER", true); return; }
            if (a[8] === 0) { room = [a[9] | a[10] << 7, a[11] | a[12] << 7]; break; }
            files.push({ i, kind: a[8], size: a[9] | a[10] << 7 | a[11] << 14, name: String.fromCharCode(...a.slice(12, a.length - 1)) });
        }
        const head = document.createElement("p");
        head.textContent = title + ": " + files.length + " FILES, " + room[0] + " KB FREE (" + room[1] + " KB THE MOST FOR ONE)";
        el.replaceChildren(head);
        for (const f of files) {
            const row = document.createElement("div"), del = document.createElement("button");
            row.className = "file";
            row.append(Object.assign(document.createElement("span"), { textContent: f.name }),
                       Object.assign(document.createElement("span"), { textContent: (({ 1: "TAPE ", 2: "SNAPSHOT ", 4: "DISK ", 5: "MAP ", 7: "ROM ", 8: "PRINTOUT " })[f.kind] || "FILE ") + f.size.toLocaleString("en") + " B" }));
            const get = document.createElement("button");
            get.textContent = "GET";
            get.addEventListener("click", async () => {   /* (SysEx 26: the file's bytes, piece by piece, saved here) */
                const all = [];
                for (let k = 0; k < 1000; k++) {
                    const r = await askFn(0x26, [f.i & 0x7F, f.i >> 7, k & 0x7F, k >> 7]);
                    if (!r || r.length < 9) { say("GET: NO ANSWER: " + f.name, true); return; }
                    all.push(...unpack7(r, 9, r.length - 1));
                    if (!r[8]) break;
                }
                if (all.length !== f.size) { say("GET: CUT SHORT: " + f.name, true); return; }
                if (f.kind === 8) download(zxPrnPng(new Uint8Array(all)), f.name.replace(/\.prn$/i, "") + ".png");   /* (a printout: as a picture) */
                else download(new Uint8Array(all), f.name);
                say("GOT: " + f.name);
            });
            row.append(get);
            del.textContent = "DELETE";
            del.addEventListener("click", async () => {
                const r = await askFn(0x24, [f.i & 0x7F, f.i >> 7, ...nameBytes(f.name)]);   /* (by its name: the list may have moved) */
                say(r && !r[6] ? "DELETED: " + f.name : "NOT DELETED: " + f.name, !(r && !r[6]));
                showFiles(askFn, el, title, say);
            });
            row.append(del);
            el.append(row);
        }
        el.hidden = false;
    }
    /* a .z80 of a machine, piece by piece (SysEx 32), through ask (this page's or the FM-1's) */
    async function readSnapshot(askFn) {
        const all = [];
        for (let i = 0; i < 400; i++) {
            const r = await askFn(i);
            if (!r || r.length < 10) return null;
            all.push(...unpack7(r, 9, r.length - 1));
            if (!r[8]) {                         /* (whole: the header and its 3 or 8 pages; a read left off is not) */
                const s = new Uint8Array(all);
                const hl = s.length > 34 ? 32 + (s[30] | s[31] << 8) : 0;   /* (its header: 86, a +3's 87) */
                return hl && s.length === hl + (s[34] === 0 ? 3 : 8) * 16387 ? s : null;
            }
        }
        return null;
    }
    function download(bytes, name) {
        const a = document.createElement("a");
        a.href = URL.createObjectURL(new Blob([bytes], { type: "application/octet-stream" }));
        a.download = name;
        document.body.appendChild(a);
        a.click();
        setTimeout(() => { URL.revokeObjectURL(a.href); a.remove(); }, 1000);
    }
    const z80Name = s => "zxfm-" + ({ 0: "48k", 4: "128k", 7: "plus3", 9: "pentagon", 12: "plus2" }[s[34]] || "zx") + "-" + new Date().toISOString().slice(0, 19).replace(/[-:T]/g, "") + ".z80";
    function onSysex(b) {
        if (b.length < 7 || b[4] !== 0x5A) return;
        if (pageWait[b[5]]) { const w = pageWait[b[5]]; delete pageWait[b[5]]; w(b); return; }
        const body = b.slice(6, b.length - 1);
        if (b[5] === 0x01) $("machine-state").textContent = String.fromCharCode(...body);
        else if (b[5] === 0x20 && upKind && body[0]) {   /* (this page's own upload refused) */
            status(body[0] === 2 ? "NO ROOM IN THE LIBRARY: DELETE A FILE (GLO, DELETE THE FILE)" : "REFUSED", true);
            upKind = 0;
        } else if (b[5] === 0x22 && upKind) {          /* (the answer to this page's own upload) */
            const why = upKind === 1 && body[0] === 3 ? "NOT A TAPE ZX/FM READS" : body[0] === 5 ? "THE FLASH FAILED" :
                ["LOADED", "CUT SHORT", "ANOTHER MACHINE'S", "NOT A SNAPSHOT"][body[0]] || "NOT ALL OF IT CAME";
            status(upKind === 1 ? (body[0] ? "THE TAPE: " + why : "THE TAPE IS IN") : "THE SNAPSHOT: " + why, !!body[0]);
            if (upKind === 1 && !body[0] && autoAfter) sx(0x13);
            upKind = 0;
        }
    }
    setInterval(() => { if (emu.on) sx(0x01); }, 1000);

    /* ------------------------------------------------------ tapes and snapshots --- */
    function pack7(bytes) {                          /* 8 bits into 7, low bits first (the firmware's unpack7) */
        const out = [];
        let acc = 0, nb = 0;
        for (const v of bytes) {
            acc |= v << nb;
            nb += 8;
            while (nb >= 7) { out.push(acc & 0x7F); acc >>>= 7; nb -= 7; }
        }
        if (nb) out.push(acc & 0x7F);
        return out;
    }
    let upKind = 0, autoAfter = false;
    const UP_MAX = 315136;                           /* (a file's most in the library: its larger region, 307 KB) */
    const nameBytes = s => [...(s || "")].slice(0, 96).map(c => { const v = c.charCodeAt(0); return v >= 32 && v < 127 ? v : 95; });   /* (the FM-1 fits a longer one into 32: its start, ~, its end) */
    function upload(kind, data, name) {
        if (data.length > UP_MAX) { status("TOO LONG: 307 KB AT MOST", true); return; }
        upKind = kind;
        const n = data.length;
        sx(0x20, [kind, n & 0x7F, (n >> 7) & 0x7F, (n >> 14) & 0x7F, ...nameBytes(name)]);
        for (let seq = 0, at = 0; at < n; seq++, at += 448)
            sx(0x21, [seq & 0x7F, seq >> 7, ...pack7(data.subarray(at, Math.min(n, at + 448)))]);
        sx(0x22);
    }
    /* a file as what the firmware takes: {kind 1 a tape, 2 a snapshot, data}, or null (said why) */
    async function readFiles(file, say) {        /* a file's tapes and snapshots: itself, or a .zip's (zxzip.js) */
        const d = new Uint8Array(await file.arrayBuffer()), name = file.name.toLowerCase();
        const kind = n => /\.(tap|tzx)$/i.test(n) ? 1 : /\.(sna|z80)$/i.test(n) ? 2 : /\.(dsk|trd|scl)$/i.test(n) ? 4 :
                          /\.zxmap$/i.test(n) ? 5 : /\.rom$/i.test(n) ? 7 : 0;   /* (the firmware reads them all; 7 the
                                                         * owner's ROMs) */
        if (name.endsWith(".zip")) {
            let inside = [];
            try { inside = await zxUnzip(d); } catch (e) { say(file.name + ": " + e.message, true); return []; }
            if (!inside.length) say(file.name + ": NO TAPE OR SNAPSHOT IN IT", true);
            return inside.map(f => ({ kind: kind(f.name), data: f.data, name: f.name }));
        }
        if (kind(name)) return [{ kind: kind(name), data: d, name: file.name }];
        say("A .TAP, .TZX, .SNA, .Z80, .DSK, .TRD, .SCL OR .ZXMAP (OR A .ZIP OF THEM)", true);
        return [];
    }
    async function readFile(file, say) { return (await readFiles(file, say))[0] || null; }   /* (a .zip's first) */
    async function open(file) {
        const f = await readFile(file, status);
        if (!f) return;
        await powerOn();
        autoAfter = f.kind === 1;
        upload(f.kind, f.data, f.name);
    }
    $("open").addEventListener("click", () => $("file").click());
    $("file").addEventListener("change", () => { if ($("file").files[0]) open($("file").files[0]); $("file").value = ""; });
    window.addEventListener("dragover", ev => ev.preventDefault());
    window.addEventListener("drop", ev => { ev.preventDefault(); const f = ev.dataTransfer.files[0]; if (f) open(f); });
    $("autoload").addEventListener("click", () => sx(0x13));
    $("save").addEventListener("click", async () => {
        if (!emu.on) { status("SWITCH IT ON FIRST", true); return; }
        status("SAVING");
        const s = await readSnapshot(i => pageAsk(0x32, [i & 0x7F, i >> 7]));
        if (!s) { status("THE SNAPSHOT DID NOT COME", true); return; }
        download(s, z80Name(s));
        status("SAVED: " + s.length + " BYTES (.Z80)");
    });
    $("reset").addEventListener("click", () => sx(0x12));
    /* the files: a side panel on the right, this page's library or the FM-1's (FILES again or CLOSE: shut) */
    function sideOpen(which) {
        $("side").hidden = false;
        $("side-title").textContent = "FILES";
        $("files-list").hidden = which !== "files-list";
    }
    const sideShown = which => !$("side").hidden && !$(which).hidden;
    $("side-close").addEventListener("click", () => { $("side").hidden = true; });
    $("files").addEventListener("click", () => {
        if (sideShown("files-list")) { $("side").hidden = true; return; }
        if (!emu.on) { status("SWITCH IT ON FIRST", true); return; }
        sideOpen("files-list");
        showFiles(pageAsk, $("files-list"), "THIS PAGE'S LIBRARY", status);
    });
    $("m48").addEventListener("click", () => sx(0x14, [0]));
    $("m128").addEventListener("click", () => sx(0x14, [1]));

    /* -------------------------------------------- the computer's keyboard: the Spectrum's --- */
    const ZK = {};
    ["CAPS", "Z", "X", "C", "V", "A", "S", "D", "F", "G", "Q", "W", "E", "R", "T", "1", "2", "3", "4", "5",
     "0", "9", "8", "7", "6", "P", "O", "I", "U", "Y", "ENTER", "L", "K", "J", "H", "SPACE", "SYM", "M", "N", "B"]
        .forEach((k, i) => { ZK[k] = i; });
    const MAP = { Enter: ["ENTER"], NumpadEnter: ["ENTER"], Space: ["SPACE"], ShiftLeft: ["CAPS"], ShiftRight: ["CAPS"],
                  ControlLeft: ["SYM"], ControlRight: ["SYM"], AltLeft: ["SYM"], AltRight: ["SYM"],
                  Backspace: ["CAPS", "0"], Escape: ["CAPS", "SPACE"], ArrowLeft: ["CAPS", "5"], ArrowDown: ["CAPS", "6"],
                  ArrowUp: ["CAPS", "7"], ArrowRight: ["CAPS", "8"], Comma: ["SYM", "N"], Period: ["SYM", "M"],
                  Slash: ["SYM", "V"], Semicolon: ["SYM", "O"], Quote: ["SYM", "P"], Minus: ["SYM", "J"],
                  Equal: ["SYM", "L"] };
    for (const c of "ABCDEFGHIJKLMNOPQRSTUVWXYZ") MAP["Key" + c] = [c];
    for (const c of "0123456789") { MAP["Digit" + c] = [c]; MAP["Numpad" + c] = [c]; }
    const held = new Array(40).fill(0), down = new Map();
    function key(k, on) {
        const z = ZK[k];
        held[z] += on ? 1 : -1;
        if (on ? held[z] === 1 : held[z] === 0) {
            sx(0x11, [z, on ? 0 : 1]);
        }
    }
    /* ------------------------------------------------- a joystick: a gamepad, or the arrows --- */
    /* Kempston's bits (SysEx 19): the firmware makes them the joystick chosen in its menu */
    const JOYK = { ArrowRight: 1, ArrowLeft: 2, ArrowDown: 4, ArrowUp: 8, ControlLeft: 16, ControlRight: 16, Tab: 16 };
    const joyHeld = new Set();                   /* (the keys held as the joystick: CTRL and TAB both fire) */
    let arrowsJoy = false, joyKeys = 0, joyPad = 0, joySent = 0;
    function joyFromKeys() {
        joyKeys = 0;
        for (const c of joyHeld) joyKeys |= JOYK[c];
        joySend();
    }
    function joySend() {
        const d = joyKeys | joyPad;
        if (d === joySent) return;
        joySent = d;
        sx(0x19, [d]);
    }
    $("arrows").addEventListener("click", () => {
        arrowsJoy = !arrowsJoy;
        $("arrows").setAttribute("aria-pressed", String(arrowsJoy));
        $("arrows").textContent = arrowsJoy ? "ARROWS: JOYSTICK" : "ARROWS: CURSOR";
        joyHeld.clear();
        joyFromKeys();
    });
    (function pads() {                           /* the standard mapping: the d-pad (12-15) or the left stick, 0-3 fire */
        const gps = navigator.getGamepads ? navigator.getGamepads() : [];
        let d = 0;
        for (const g of gps) {
            if (!g || !g.connected) continue;
            const b = i => g.buttons[i] && g.buttons[i].pressed, x = g.axes[0] || 0, y = g.axes[1] || 0;
            if (b(15) || x > 0.5) d |= 1;
            if (b(14) || x < -0.5) d |= 2;
            if (b(13) || y > 0.5) d |= 4;
            if (b(12) || y < -0.5) d |= 8;
            if (b(0) || b(1) || b(2) || b(3)) d |= 16;
        }
        joyPad = d;
        joySend();
        requestAnimationFrame(pads);
    })();

    window.addEventListener("keydown", ev => {
        if (arrowsJoy && JOYK[ev.code]) {
            ev.preventDefault();
            joyHeld.add(ev.code);
            joyFromKeys();
            return;
        }
        const keys = MAP[ev.code];
        if (!keys || ev.metaKey) return;
        ev.preventDefault();
        if (down.has(ev.code)) return;               /* (the key's repeat) */
        down.set(ev.code, keys);
        keys.forEach(k => key(k, true));
    });
    window.addEventListener("keyup", ev => {
        if (joyHeld.has(ev.code)) {
            ev.preventDefault();
            joyHeld.delete(ev.code);
            joyFromKeys();
            return;
        }
        const keys = down.get(ev.code);
        if (!keys) return;
        ev.preventDefault();
        down.delete(ev.code);
        keys.forEach(k => key(k, false));
    });
    window.addEventListener("blur", () => {          /* (keys let go when the page loses the focus) */
        joyHeld.clear();
        joyFromKeys();
        for (const keys of down.values()) keys.forEach(k => key(k, false));
        down.clear();
    });
})();
