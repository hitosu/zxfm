// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Vasily Kazantsev
//
// zxprn.js: a printout of ZX/FM's ZX Printer (the library's kind 8, specs/printer.md: 32 bytes a row, the first row
// first, the leftmost dot bit 7, 1 a black dot) as a PNG: 256 pixels wide, a pixel a dot, black on white (1-bit
// greyscale; the rows in stored deflate blocks, nothing compressed). A classic script: the install page and the
// emulator page take it as it is.
const ZX_PRN_CRC = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1;
    t[n] = c >>> 0;
  }
  return t;
})();
function zxPrnPng(prn) {
  const rows = Math.max(1, Math.floor(prn.length / 32)), raw = new Uint8Array(rows * 33);
  for (let y = 0; y < rows; y++)                    // (each row its filter byte, 0, then its dots: PNG's 1 is white)
    for (let x = 0; x < 32; x++) raw[y * 33 + 1 + x] = ~(prn[y * 32 + x] || 0) & 0xFF;
  const blocks = Math.ceil(raw.length / 65535), z = new Uint8Array(2 + raw.length + blocks * 5 + 4);
  let o = 0, a = 1, b = 0;
  z[o++] = 0x78; z[o++] = 0x01;
  for (let k = 0; k < blocks; k++) {
    const s = k * 65535, n = Math.min(65535, raw.length - s);
    z[o++] = k === blocks - 1 ? 1 : 0; z[o++] = n & 0xFF; z[o++] = n >> 8; z[o++] = ~n & 0xFF; z[o++] = (~n >> 8) & 0xFF;
    z.set(raw.subarray(s, s + n), o); o += n;
  }
  for (const v of raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
  z[o++] = b >> 8; z[o++] = b & 0xFF; z[o++] = a >> 8; z[o++] = a & 0xFF;
  const chunk = (type, data) => {
    const c = new Uint8Array(12 + data.length), dv = new DataView(c.buffer);
    dv.setUint32(0, data.length);
    for (let i = 0; i < 4; i++) c[4 + i] = type.charCodeAt(i);
    c.set(data, 8);
    let crc = 0xFFFFFFFF;
    for (let i = 4; i < 8 + data.length; i++) crc = ZX_PRN_CRC[(crc ^ c[i]) & 0xFF] ^ (crc >>> 8);
    dv.setUint32(8 + data.length, (crc ^ 0xFFFFFFFF) >>> 0);
    return c;
  };
  const ihdr = new Uint8Array(13), hv = new DataView(ihdr.buffer);
  hv.setUint32(0, 256); hv.setUint32(4, rows); ihdr[8] = 1; ihdr[9] = 0;   // (1 bit, greyscale)
  const parts = [Uint8Array.of(0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A), chunk("IHDR", ihdr), chunk("IDAT", z),
                 chunk("IEND", new Uint8Array(0))];
  const png = new Uint8Array(parts.reduce((s, p) => s + p.length, 0));
  let at = 0;
  for (const p of parts) { png.set(p, at); at += p.length; }
  return png;
}
