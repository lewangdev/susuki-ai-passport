// Reads and writes 8-bit PNG pictures. Needs only Node.
"use strict";
const fs = require("fs"), zlib = require("zlib");
function fail(msg) { console.error("png: " + msg); process.exit(1); }
function readPng(file) {
  const b = fs.readFileSync(file);
  let p = 8, w = 0, h = 0, n4 = 4; const idat = [];
  while (p < b.length) {
    const n = b.readUInt32BE(p), type = b.toString("ascii", p + 4, p + 8), d = b.subarray(p + 8, p + 8 + n);
    if (type === "IHDR") {
      w = d.readUInt32BE(0); h = d.readUInt32BE(4);
      if (d[8] !== 8 || (d[9] !== 6 && d[9] !== 2) || d[12]) fail(file + ": expected an 8-bit RGB or RGBA picture without interlace");
      n4 = d[9] === 6 ? 4 : 3;
    } else if (type === "IDAT") idat.push(d);
    p += n + 12;
  }
  const raw = zlib.inflateSync(Buffer.concat(idat)), out = Buffer.alloc(w * h * n4), s = w * n4;
  for (let y = 0; y < h; y++) {
    const f = raw[y * (s + 1)];
    for (let x = 0; x < s; x++) {
      const a = x >= n4 ? out[y * s + x - n4] : 0, u = y ? out[(y - 1) * s + x] : 0, c = x >= n4 && y ? out[(y - 1) * s + x - n4] : 0;
      let q = 0;
      if (f === 1) q = a; else if (f === 2) q = u; else if (f === 3) q = (a + u) >> 1;
      else if (f === 4) { const e = a + u - c, pa = Math.abs(e - a), pb = Math.abs(e - u), pc = Math.abs(e - c); q = pa <= pb && pa <= pc ? a : pb <= pc ? u : c; }
      out[y * s + x] = raw[y * (s + 1) + 1 + x] + q;
    }
  }
  if (n4 === 4) return { w, h, px: out };
  const wide = Buffer.alloc(w * h * 4, 255);
  for (let i = 0; i < w * h; i++) out.copy(wide, i * 4, i * 3, i * 3 + 3);
  return { w, h, px: wide };
}
function writePng(file, w, h, rgb) {
  const table = new Int32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c; });
  const crc = b => { let c = -1; for (const v of b) c = table[(c ^ v) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
  const chunk = (t, d) => { const b = Buffer.alloc(d.length + 12); b.writeUInt32BE(d.length, 0); b.write(t, 4); d.copy(b, 8); b.writeUInt32BE(crc(b.subarray(4, d.length + 8)), d.length + 8); return b; };
  const head = Buffer.alloc(13); head.writeUInt32BE(w, 0); head.writeUInt32BE(h, 4); head[8] = 8; head[9] = 2;
  const raw = Buffer.alloc((w * 3 + 1) * h);
  for (let y = 0; y < h; y++) rgb.copy(raw, y * (w * 3 + 1) + 1, y * w * 3, (y + 1) * w * 3);
  fs.writeFileSync(file, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", head), chunk("IDAT", zlib.deflateSync(raw)), chunk("IEND", Buffer.alloc(0))]));
}
module.exports = { readPng, writePng };
