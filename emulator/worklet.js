/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* The emulator's audio worklet: the firmware (zxfm.wasm: fw/app/zxfm.c on emulator/plat_web.c) runs here. Each render
 * quantum asks it for audio, and making the audio runs the device's time (app_audio every 256 frames, app_poll every
 * millisecond: plat_web.c). Between quanta the page's input goes in; up to 60 times a second the screen's changed rows
 * and the LEDs go out, and the SysEx the firmware sends at once.
 *
 * A page opened from file:// can load a worklet only from a data: URL, so this file is a classic script that gives
 * the page the worklet's source (ZXFM.emuWorkletSource): the text of the function below, run in the worklet's scope.
 *
 * The library (the FM-1's user area, plat_web.c's flash) lasts as long as the page keeps it: the image the page kept
 * comes with "load", written in before the firmware starts; a changed image goes out a second after its last change.
 *
 * Messages in:  {t: "load", wasm, flash}  {t: "btn", id, down}  {t: "note", id, down}  {t: "knob", id, step}
 *               {t: "sysex", bytes}                 a message F0 ... F7 for the firmware
 * Messages out: {t: "ready"}  {t: "frame", y0, y1, px}  {t: "leds", leds}  {t: "sysex", bytes}  {t: "fault", text}
 *               {t: "flash", image}                 the library's image, changed */
window.ZXFM = window.ZXFM || {};

ZXFM.emuWorklet = function () {
    "use strict";
    const RATE = 44100;                                   /* the FM-1's */
    const QUANTUM = 128;

    class Emulator extends AudioWorkletProcessor {
        constructor() {
            super();
            this.ex = null;
            this.step = RATE / sampleRate;                /* device frames an output frame */
            this.ring = new Float32Array(4096 * 2);       /* device frames, for resampling */
            this.written = 0;
            this.pos = 0;
            this.sentAt = -1;
            this.leds = null;
            this.pending = [];                            /* SysEx the firmware's queue had no room for yet */
            this.port.onmessage = e => this.onMessage(e.data);
        }

        fault(err) {
            this.ex = null;
            this.port.postMessage({ t: "fault", text: String(err) });
        }

        async onMessage(m) {
            if (m.t === "load") {
                try {
                    const { instance } = await WebAssembly.instantiate(m.wasm, {});
                    const ex = instance.exports;
                    if (m.flash && m.flash.byteLength === ex.web_flash_len())   /* (the library as the page kept it) */
                        new Uint8Array(ex.memory.buffer, ex.web_flash(), m.flash.byteLength).set(new Uint8Array(m.flash));
                    this.ex = ex;
                    this.ex.web_init();
                    this.flashGen = ex.web_flash_gen();
                    this.flashAt = 0;
                    this.port.postMessage({ t: "ready" });
                } catch (err) {
                    this.fault(err);
                }
                return;
            }
            const ex = this.ex;
            if (!ex) return;
            try {
                if (m.t === "btn") ex.web_button(m.id, m.down ? 1 : 0);
                else if (m.t === "note") ex.web_note(m.id, m.down ? 1 : 0);
                else if (m.t === "knob") ex.web_knob(m.id, m.step);
                else if (m.t === "sysex") { this.pending.push(m.bytes); this.flushSysex(); }
            } catch (err) {
                this.fault(err);
            }
        }

        flushSysex() {                                    /* the page's messages into the firmware's queue, in order */
            const ex = this.ex;
            while (this.pending.length) {
                const b = this.pending[0];
                if (b.length > 2048) { this.pending.shift(); continue; }
                new Uint8Array(ex.memory.buffer, ex.web_sysex_stage(), b.length).set(b);
                if (ex.web_sysex_push(b.length) < 0) return;   /* full: again after more of the device's time */
                this.pending.shift();
            }
        }

        pull() {                                          /* the device's next quantum, into the ring */
            const ex = this.ex;
            ex.web_render(QUANTUM);
            const s = new Int16Array(ex.memory.buffer, ex.web_out(), QUANTUM * 2);
            for (let k = 0; k < QUANTUM; k++) {
                const i = ((this.written + k) % 4096) * 2;
                this.ring[i] = s[2 * k] / 32768;
                this.ring[i + 1] = s[2 * k + 1] / 32768;
            }
            this.written += QUANTUM;
        }

        process(inputs, outputs) {
            const out = outputs[0], L = out[0], R = out[1] || out[0];
            if (!this.ex) return true;
            try {
                if (this.pending.length) this.flushSysex();
                const n = L.length, ring = this.ring;
                for (let k = 0; k < n; k++) {             /* linear between the device's frames (44.1 kHz: as they are) */
                    const i = Math.floor(this.pos), f = this.pos - i;
                    while (this.written < i + 2) this.pull();
                    const a = (i % 4096) * 2, b = ((i + 1) % 4096) * 2;
                    L[k] = ring[a] + (ring[b] - ring[a]) * f;
                    R[k] = ring[a + 1] + (ring[b + 1] - ring[a + 1]) * f;
                    this.pos += this.step;
                }
                this.output();
            } catch (err) {
                this.fault(err);
            }
            return true;
        }

        output() {                                        /* the firmware's screen, LEDs and SysEx to the page */
            const ex = this.ex, mem = ex.memory.buffer;
            const sx = ex.web_sysex_out_len();
            if (sx) {
                const all = new Uint8Array(mem, ex.web_sysex_out(), sx).slice();
                ex.web_sysex_out_clear();
                let s = 0;
                for (let i = 0; i < all.length; i++)
                    if (all[i] === 0xF7) { this.port.postMessage({ t: "sysex", bytes: all.slice(s, i + 1) }); s = i + 1; }
            }
            if (currentTime - this.sentAt < 1 / 60) return;
            this.sentAt = currentTime;
            const d = ex.web_fb_dirty();
            if (d) {
                const y0 = d >>> 16, y1 = d & 0xFFFF;
                const px = new Uint16Array(mem, ex.web_fb() + y0 * 480, (y1 - y0) * 240).slice().buffer;
                this.port.postMessage({ t: "frame", y0, y1, px }, [px]);
            }
            const gen = ex.web_flash_gen();         /* (the library changed: out once it has rested a second) */
            if (gen !== this.flashGen) { this.flashGen = gen; this.flashAt = currentTime; }
            if (this.flashAt && currentTime - this.flashAt > 1) {
                this.flashAt = 0;
                const image = new Uint8Array(ex.memory.buffer, ex.web_flash(), ex.web_flash_len()).slice().buffer;
                this.port.postMessage({ t: "flash", image }, [image]);
            }
            const leds = new Uint8Array(mem, ex.web_leds(), 42);
            if (!this.leds || leds.some((v, i) => v !== this.leds[i])) {
                this.leds = leds.slice();
                this.port.postMessage({ t: "leds", leds: this.leds.slice() });
            }
        }
    }

    registerProcessor("zxfm-emulator", Emulator);
};

ZXFM.emuWorkletSource = "(" + ZXFM.emuWorklet.toString() + ")();\n";
