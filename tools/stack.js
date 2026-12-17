// Sprite stacks: loading slice sheets, and drawing a stack the way the device shows it.
// Shared by pack.js and view.js. Needs only Node.
//
// Screen axes: x right, y toward the viewer, z up. The camera looks down at `tilt` degrees: the ground is squashed by
// sin(tilt) and a px of height is cos(tilt) px on the screen. The sun stays at the upper left whichever way things turn.
"use strict";
const fs = require("fs"), path = require("path");
const { readPng } = require("./png.js");

const SUN = [-0.56, -0.28, 0.78], TILT = 40;
const rgb = c => [c >> 16 & 255, c >> 8 & 255, c & 255];
const join = (r, g, b) => Math.max(0, Math.min(255, Math.round(r))) << 16 | Math.max(0, Math.min(255, Math.round(g))) << 8 | Math.max(0, Math.min(255, Math.round(b)));
const scale = (c, k) => { const [r, g, b] = rgb(c); return join(r * k, g * k, b * k); };
// Light is warm and shade is blue, so a turned face changes colour and not only brightness.
const lit = (c, k) => { const [r, g, b] = rgb(c), d = k - 1; return k >= 1 ? join(r * (1 + d * 1.1) + d * 14, g * (1 + d) + d * 10, b * (1 + d * 0.7)) : join(r * (1 + d * 1.08), g * (1 + d), b * (1 + d * 0.78)); };

// A stack as one block of voxels: colour or -1. `size` 2 doubles every voxel, for art drawn at half size.
function load(dir, def, paint, frame = 0, size = 1) {
  const png = readPng(path.join(dir, def.paints[paint].frames[frame % def.paints[paint].frames.length]));
  if (png.w !== def.w * def.count || png.h !== def.h) throw new Error(def.id + ": the sheet has the wrong size");
  const w = def.w * size, h = def.h * size, n = def.count * size, vox = new Int32Array(w * h * n).fill(-1);
  for (let z = 0; z < n; z++) for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const i = ((y / size | 0) * png.w + (z / size | 0) * def.w + (x / size | 0)) * 4;
    if (png.px[i + 3]) vox[(z * h + y) * w + x] = png.px[i] << 16 | png.px[i + 1] << 8 | png.px[i + 2];
  }
  return surface({ w, h, n, vox, glow: new Set(def.paints[paint].emissive.map(e => join(...e))) });
}

// For every voxel that can be seen: which way its surface faces, and how open the space above and around it is.
function surface(m) {
  const { w, h, n, vox } = m, N = w * h * n, at = (x, y, z) => x >= 0 && y >= 0 && z >= 0 && x < w && y < h && z < n && vox[(z * h + y) * w + x] >= 0;
  m.nx = new Int8Array(N); m.ny = new Int8Array(N); m.nz = new Int8Array(N); m.open = new Uint8Array(N); m.skin = new Uint8Array(N);
  for (let z = 0; z < n; z++) for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const i = (z * h + y) * w + x;
    if (vox[i] < 0 || (at(x - 1, y, z) && at(x + 1, y, z) && at(x, y - 1, z) && at(x, y + 1, z) && at(x, y, z + 1))) continue;
    let a = 0, b = 0, c = 0, shut = 0;
    for (let k = -2; k <= 2; k++) for (let j = -2; j <= 2; j++) for (let l = -2; l <= 2; l++) if (at(x + l, y + j, z + k)) { a -= l; b -= j; c -= k; }
    // Under an eave or between leaves it is darker: look outward for what stands over it.
    for (let k = 1; k <= 3; k++) for (const [l, j] of [[0, 0], [k, 0], [-k, 0], [0, k], [0, -k]]) if (at(x + l * 2, y + j * 2, z + k * 3)) shut++;
    const len = Math.hypot(a, b, c);
    if (len < 4) { a = b = 0; c = 1; } else { a /= len; b /= len; c /= len; }
    m.nx[i] = Math.round(a * 100); m.ny[i] = Math.round(b * 100); m.nz[i] = Math.round(c * 100);
    m.open[i] = Math.max(0, 15 - shut); m.skin[i] = 1;
  }
  return m;
}

const brightness = (nx, ny, nz, open) => { const d = nx * SUN[0] + ny * SUN[1] + nz * SUN[2]; return (0.60 + 0.62 * Math.max(0, d) + 0.10 * Math.max(0, nz)) * (0.72 + 0.28 * open / 15); };

// One view: colours (24 bit, -1 where there is nothing), heights in px above the ground, and the ground shadow.
// `turn` is clockwise in radians. 0 shows the sheet as it was drawn: its bottom edge, the front, toward the viewer.
function bake(m, turn, o = {}) {
  const tilt = (o.tilt || TILT) * Math.PI / 180, squash = Math.sin(tilt), rise = Math.cos(tilt), { w, h, n, vox } = m;
  const reach = Math.ceil(Math.hypot(w, h) / 2) + 2, L = reach + 3, up = Math.ceil(reach * squash + n * rise) + 3, down = Math.ceil(reach * squash) + 3;
  const W = L * 2, H = up + down, col = new Int32Array(W * H).fill(-1), alt = new Uint8Array(W * H);
  const c = Math.cos(turn), s = Math.sin(turn), lean = o.lean || 0;
  const sun = [SUN[0] * c + SUN[1] * s, -SUN[0] * s + SUN[1] * c];      // the sun as the model sees it
  const x2 = new Float64Array(W);
  for (let z = 0; z < n; z++) {
    const bend = Math.round(lean * (z / n) ** 1.6), oy = up - Math.round(z * rise);
    for (let y = Math.max(0, oy - Math.ceil(reach * squash)); y <= Math.min(H - 1, oy + Math.ceil(reach * squash)); y++) {
      const ey = (y + 0.5 - oy) / squash;
      for (let x = 3; x < W - 3; x++) {
        const ex = x + 0.5 - L - bend, ix = Math.floor(ex * c + ey * s + w / 2), iy = Math.floor(-ex * s + ey * c + h / 2);
        if (ix < 0 || iy < 0 || ix >= w || iy >= h) continue;
        const i = (z * h + iy) * w + ix, v = vox[i];
        if (v < 0) continue;
        const p = y * W + x;
        alt[p] = Math.min(250, z);
        if (m.glow.has(v)) { col[p] = v; continue; }
        const d = (m.nx[i] * sun[0] + m.ny[i] * sun[1] + m.nz[i] * SUN[2]) / 100;
        col[p] = lit(v, (0.60 + 0.62 * Math.max(0, d) + 0.10 * Math.max(0, m.nz[i] / 100)) * (0.72 + 0.28 * m.open[i] / 15));
      }
    }
  }
  // A dark line round the whole thing, and a thin shade where one part stands in front of another.
  const out = col.slice(), z2 = alt.slice();
  for (let y = 1; y < H - 1; y++) for (let x = 1; x < W - 1; x++) {
    const i = y * W + x;
    if (col[i] >= 0) {
      if (o.outline === false || m.glow.has(col[i])) continue;
      let near = 0; for (const k of [i - 1, i + 1, i - W]) if (col[k] >= 0 && alt[k] > alt[i] + 7) near = 1;
      if (near) out[i] = scale(col[i], 0.66);
    } else if (o.outline !== false) {
      let low = 999, from = -1; for (const k of [i - 1, i + 1, i - W, i + W]) if (col[k] >= 0 && alt[k] < low) { low = alt[k]; from = col[k]; }
      if (from >= 0) { out[i] = m.glow.has(from) ? scale(from, 0.45) : scale(from, 0.34); z2[i] = low; }
    }
  }
  return { W, H, left: L, up, col: out, alt: z2, squash, rise };
}

// Where the sun does not reach the ground: calls put(x, y) in ground px (not squashed) from the middle of the object.
function cast(m, turn, put) {
  const c = Math.cos(turn), s = Math.sin(turn), seen = new Set();
  for (let z = 0; z < m.n; z++) for (let y = 0; y < m.h; y++) for (let x = 0; x < m.w; x++) {
    if (!m.skin[(z * m.h + y) * m.w + x]) continue;
    const a = x + 0.5 - m.w / 2, b = y + 0.5 - m.h / 2, gx = Math.round(a * c - b * s - z * SUN[0] / SUN[2]), gy = Math.round(a * s + b * c - z * SUN[1] / SUN[2]), key = (gy + 999) * 4096 + gx + 999;
    if (!seen.has(key)) { seen.add(key); put(gx, gy, z); }
  }
}

// Where objects are looked for, in this order: the game's own assets/, the shared ones, then those of the other games.
function artDirs(root, game) {
  const all = path.join(root, "games"), own = game && path.resolve(game);
  const others = fs.existsSync(all) ? fs.readdirSync(all).sort().map(n => path.join(all, n)).filter(d => d !== own) : [];
  return [...(own ? [own] : []), root, ...others].map(d => path.join(d, "assets")).filter(d => fs.existsSync(path.join(d, "objects.json")))
    .map(dir => ({ dir, json: JSON.parse(fs.readFileSync(path.join(dir, "objects.json"), "utf8")) }));
}

module.exports = { artDirs, load, surface, bake, cast, lit, scale, rgb, join, brightness, SUN, TILT };
