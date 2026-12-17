#!/usr/bin/env node
// Draws objects as the device shows them: same camera, light, outline and shadow as tools/pack.js bakes.
//   node tools/view.js OUT.png DIR id[:paint[:size]] ...     DIR holds objects.json. One row an object, eight headings.
//   --zoom N    enlarges whole px (1)      --night    as dark as a street away from the lamps
"use strict";
const fs = require("fs"), path = require("path");
const { writePng } = require("./png.js"), S = require("./stack.js");
const args = process.argv.slice(2), take = (n, v) => { const i = args.indexOf(n); if (i < 0) return 0; return args.splice(i, v ? 2 : 1)[v ? 1 : 0]; };
const zoom = +take("--zoom", true) || 1, night = take("--night"), [out, dir, ...ids] = args;
if (!ids.length) { console.error("usage: node tools/view.js OUT.png DIR id[:paint[:size]] ... [--zoom N] [--night]"); process.exit(2); }
const all = JSON.parse(fs.readFileSync(path.join(dir, "objects.json"), "utf8")).objects;
const rows = ids.map(a => {
  const [id, paint = 0, size = 1] = a.split(":"), def = all.find(o => o.id === id);
  if (!def) { console.error("no object " + id); process.exit(1); }
  const m = S.load(dir, def, +paint, 0, +size); return { m, pics: [0, 1, 2, 3, 4, 5, 6, 7].map(k => S.bake(m, k * Math.PI / 4)) };
});
const cell = Math.max(...rows.map(r => Math.ceil(Math.hypot(r.m.w, r.m.h) + 34))), high = rows.map(r => Math.ceil(Math.hypot(r.m.w, r.m.h) * 0.66 + r.m.n * 0.78 + 26));
const W = cell * 8, H = high.reduce((a, b) => a + b, 0), img = new Int32Array(W * H);
for (let i = 0; i < W * H; i++) { const x = i % W, y = i / W | 0, n = (Math.imul(x * 7 + y * 131 | 0, 0x9e3779b1) >>> 29); img[i] = [0x4f7f3c, 0x568743, 0x4a7839, 0x5d8f48][n & 3]; }
let top = 0;
rows.forEach((r, j) => {
  r.pics.forEach((f, k) => {
    const ox = k * cell + cell / 2 - 8 | 0, oy = top + high[j] - Math.ceil(Math.hypot(r.m.w, r.m.h) * 0.33) - 10;
    const dark = new Set(); S.cast(r.m, k * Math.PI / 4, (x, y) => dark.add((oy + Math.round(y * f.squash)) * W + ox + x));
    for (const p of dark) if (p >= 0 && p < W * H) img[p] = S.lit(img[p], 0.55);
    for (let y = 0; y < f.H; y++) for (let x = 0; x < f.W; x++) { const v = f.col[y * f.W + x], X = ox + x - f.left, Y = oy + y - f.up; if (v >= 0 && X >= 0 && X < W && Y >= 0 && Y < H) img[Y * W + X] = v | (r.m.glow.has(v) ? 1 << 24 : 0); }
  });
  top += high[j];
});
const px = Buffer.alloc(W * zoom * H * zoom * 3);
for (let y = 0; y < H * zoom; y++) for (let x = 0; x < W * zoom; x++) {
  let v = img[(y / zoom | 0) * W + (x / zoom | 0)]; const g = v >> 24; let [r, gg, b] = S.rgb(v);
  if (night && !g) { r *= 0.3; gg *= 0.36; b *= 0.52; }
  const i = (y * W * zoom + x) * 3; px[i] = r; px[i + 1] = gg; px[i + 2] = b;
}
writePng(out, W * zoom, H * zoom, px);
console.log(`${out}: ${W * zoom} x ${H * zoom}`);
