// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Vasily Kazantsev
//
// zxzip.js: a .zip's tapes and snapshots, for ZX/FM's pages (the install page, the emulator), as globalThis.zxUnzip:
// a classic script (pages opened from the disk: Chrome refuses modules there); node's tests import it the same way.
//   zxUnzip(bytes) -> [{ name, data }]: its .tap .tzx .sna .z80 .dsk .trd .scl .zxmap (stored or deflated; others, folders' names, skipped),
//                     the central directory read from its end, deflate through DecompressionStream("deflate-raw")
(function () {
  const KIND = /\.(tap|tzx|sna|z80|dsk|trd|scl|zxmap)$/i, MAX = 315136;
  async function zxUnzip(bytes) {
    const u16 = (o) => bytes[o] | bytes[o + 1] << 8;
    const u32 = (o) => (bytes[o] | bytes[o + 1] << 8 | bytes[o + 2] << 16 | bytes[o + 3] << 24) >>> 0;
    let e = bytes.length - 22;
    while (e >= 0 && u32(e) !== 0x06054B50) e--;
    if (e < 0) throw new Error("NOT A ZIP");
    const n = u16(e + 10), out = [];
    let c = u32(e + 16);
    for (let k = 0; k < n && c + 46 <= bytes.length && u32(c) === 0x02014B50; k++) {
      const method = u16(c + 10), csize = u32(c + 20), size = u32(c + 24), nl = u16(c + 28), xl = u16(c + 30), cl = u16(c + 32);
      const local = u32(c + 42);
      const name = new TextDecoder().decode(bytes.subarray(c + 46, c + 46 + nl)).split("/").pop();
      c += 46 + nl + xl + cl;
      if (!name || !KIND.test(name) || size > MAX || u32(local) !== 0x04034B50) continue;
      const at = local + 30 + u16(local + 26) + u16(local + 28), raw = bytes.subarray(at, at + csize);
      let data = null;
      if (method === 0) data = raw.slice();
      else if (method === 8 && typeof DecompressionStream !== "undefined") {
        const s = new Blob([raw]).stream().pipeThrough(new DecompressionStream("deflate-raw"));
        data = new Uint8Array(await new Response(s).arrayBuffer());
      }
      if (data && data.length === size) out.push({ name, data });
    }
    return out;
  }
  globalThis.zxUnzip = zxUnzip;
})();
