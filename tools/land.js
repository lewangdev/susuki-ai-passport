// The ground of a level as one picture, seen by the same tilted camera as the objects: hills, roads, banks and grass,
// lit by the sun, with the shadows of everything that stands still. Used by pack.js.
//
// World px here are screen px before the ground is squashed: 64 to a cell, two to an engine unit.
"use strict";
const S = require("./stack.js");
const CELL = 64;
const hash = (x, y, s) => { let h = Math.imul(x, 374761393) + Math.imul(y, 668265263) + Math.imul(s, 1274126177) | 0; h = Math.imul(h ^ h >>> 13, 1274126177); return ((h ^ h >>> 16) >>> 0) / 4294967296; };
const ease = v => v * v * (3 - 2 * v);
// A level of repeated strips: every pattern comes round again after `wrap` px from north to south, so strips fit in any order.
let wrap = 0, phase = 0;
const round = y => wrap ? ((y - phase) % wrap + wrap) % wrap : y;
function noise(x, y, cell, seed) {
  if (wrap) {
    const n = Math.max(1, Math.round(wrap / cell)), gx = x / cell, gy = round(y) / wrap * n, x0 = Math.floor(gx), y0 = Math.floor(gy), y1 = (y0 + 1) % n, a = ease(gx - x0), b = ease(gy - y0);
    return (hash(x0, y0, seed) * (1 - a) + hash(x0 + 1, y0, seed) * a) * (1 - b) + (hash(x0, y1, seed) * (1 - a) + hash(x0 + 1, y1, seed) * a) * b;
  }
  const gx = x / cell, gy = y / cell, x0 = Math.floor(gx), y0 = Math.floor(gy), a = ease(gx - x0), b = ease(gy - y0);
  return (hash(x0, y0, seed) * (1 - a) + hash(x0 + 1, y0, seed) * a) * (1 - b) + (hash(x0, y0 + 1, seed) * (1 - a) + hash(x0 + 1, y0 + 1, seed) * a) * b;
}
const hex = s => parseInt(s.slice(1), 16);
const mix = (a, b, t) => { const p = S.rgb(a), q = S.rgb(b); return S.join(p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t, p[2] + (q[2] - p[2]) * t); };
const pick = (list, v) => list[Math.max(0, Math.min(list.length - 1, Math.floor(v * list.length)))];

// Distance in px to the nearest place where mask is 1 (a 3-4 chamfer, good to a few per cent).
function distance(mask, W, H) {
  const d = new Float32Array(W * H), far = 1e6, D = 1.36;
  for (let i = 0; i < W * H; i++) d[i] = mask[i] ? 0 : far;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const i = y * W + x; let v = d[i]; if (!v) continue;
    if (x) v = Math.min(v, d[i - 1] + 0.96); if (y) { v = Math.min(v, d[i - W] + 0.96); if (x) v = Math.min(v, d[i - W - 1] + D); if (x < W - 1) v = Math.min(v, d[i - W + 1] + D); } d[i] = v; }
  for (let y = H - 1; y >= 0; y--) for (let x = W - 1; x >= 0; x--) { const i = y * W + x; let v = d[i]; if (!v) continue;
    if (x < W - 1) v = Math.min(v, d[i + 1] + 0.96); if (y < H - 1) { v = Math.min(v, d[i + W] + 0.96); if (x < W - 1) v = Math.min(v, d[i + W + 1] + D); if (x) v = Math.min(v, d[i + W - 1] + D); } d[i] = v; }
  return d;
}

// level: { w, h, tile(x, y) -> name, hill(x, y) -> px, tiles }. things: [{ m, turn, x, y, outline }] in world px.
// ramps: name -> first palette index of 16 tones. Returns colours as numbers: below 0x1000000 a colour, above it a
// palette index, so grass keeps its tone for the blades the engine draws on it.
// level.wrap and level.phase: for strips, see above. level.level: the height, in px, of the land where strips meet; `from` in
// the result is then the row of the picture where the strip begins, a multiple of 8.
function draw(level, things, ramps, squash, rise) {
  wrap = level.wrap || 0; phase = level.phase || 0;
  const { w, h, tiles } = level, W = w * CELL, H = h * CELL, names = Object.keys(tiles);
  // ---- heights: flat in the middle of cells that are level with their neighbours, smooth slopes between
  const alt = new Float32Array(W * H);
  const at = (x, y) => level.hill(Math.max(0, Math.min(w - 1, x)), Math.max(0, Math.min(h - 1, y)));
  // steep: how many times shorter than a cell the slope between two heights is. 1 makes hills, 4 quays and ledges.
  const steep = level.steep || 1, slope = v => ease(steep === 1 ? v : Math.max(0, Math.min(1, (v - 0.5) * steep + 0.5)));
  for (let y = 0; y < H; y++) { const gy = (y + 0.5) / CELL - 0.5, y0 = Math.floor(gy), b = slope(gy - y0); for (let x = 0; x < W; x++) {
    const gx = (x + 0.5) / CELL - 0.5, x0 = Math.floor(gx), a = slope(gx - x0);
    alt[y * W + x] = (at(x0, y0) * (1 - a) + at(x0 + 1, y0) * a) * (1 - b) + (at(x0, y0 + 1) * (1 - a) + at(x0 + 1, y0 + 1) * a) * b; } }
  // ---- what each px is made of. Corners are rounded, and soft materials have ragged edges
  const kind = new Uint8Array(W * H), edge = new Float32Array(W * H).fill(99), over = new Float32Array(W * H).fill(99);
  const base = Math.max(0, level.base ? names.indexOf(level.base) : names.findIndex(n => tiles[n].base)); kind.fill(base);
  const order = names.map((n, i) => i).filter(i => i !== base).sort((a, b) => (tiles[names[a]].layer || 0) - (tiles[names[b]].layer || 0));
  for (const k of order) {
    const t = tiles[names[k]], join = new Set([names[k], ...(t.joins || [])]), mask = new Uint8Array(W * H); let any = false;
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) if (join.has(level.tile(x, y))) { any = any || level.tile(x, y) === names[k]; for (let v = 0; v < CELL; v++) mask.fill(1, (y * CELL + v) * W + x * CELL, (y * CELL + v) * W + (x + 1) * CELL); }
    if (!any) continue;
    const r = t.round === undefined ? 18 : t.round, inv = new Uint8Array(W * H);
    // Inner corners get the radius, by shrinking and growing what is outside.
    let d = distance(mask, W, H); for (let i = 0; i < W * H; i++) inv[i] = d[i] > r ? 1 : 0;
    d = distance(inv, W, H); for (let i = 0; i < W * H; i++) mask[i] = d[i] > r ? 1 : 0;
    // ... and outer ones the same way round.
    for (let i = 0; i < W * H; i++) inv[i] = mask[i] ^ 1;
    let e = distance(inv, W, H); const core = new Uint8Array(W * H); for (let i = 0; i < W * H; i++) core[i] = e[i] > r ? 1 : 0;
    d = distance(core, W, H); const inset = t.inset || 0, wob = t.wobble || 0;
    for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const i = y * W + x, s = r - inset - d[i] + (wob ? (noise(x, y, 15, 5) + noise(x, y, 6, 6) * 0.5 - 0.75) * wob : 0); if (s > 0) { kind[i] = k; edge[i] = s; over[i] = 99; } else if (-s < over[i]) over[i] = -s; }
    // edge is only known up to the radius of the corners. Strips have sharp corners and want to know more.
    if (wrap) { const not = new Uint8Array(W * H); for (let i = 0; i < W * H; i++) not[i] = kind[i] === k ? 0 : 1; d = distance(not, W, H); for (let i = 0; i < W * H; i++) if (!not[i]) edge[i] = d[i]; }
  }
  // ---- shadows
  const shade = new Uint8Array(W * H);
  for (const t of things) S.cast(t.m, t.turn, (x, y, z) => { const X = Math.round(t.x) + x, Y = Math.round(t.y) + y; if (X >= 0 && Y >= 0 && X < W && Y < H) shade[Y * W + X] = 1; });
  for (let y = 1; y < H - 1; y++) for (let x = 1; x < W - 1; x++) { const i = y * W + x; if (!shade[i] && (shade[i - 1] & 1) + (shade[i + 1] & 1) + (shade[i - W] & 1) + (shade[i + W] & 1) >= 3) shade[i] = 2; }
  // ---- colours
  const col = new Int32Array(W * H), roadMid = new Map();
  const lane = (x, y, name) => {        // roads two cells wide have a broken line along the middle
    const cx = x / CELL | 0, cy = y / CELL | 0, key = cy * w + cx;
    if (!roadMid.has(key)) { const is = (i, j) => { const X = cx + i, Y = cy + j; return X >= 0 && Y >= 0 && X < w && Y < h && level.tile(X, Y) === name; };
      const tall = is(0, -1) && is(0, 1), wide = is(-1, 0) && is(1, 0);
      roadMid.set(key, tall && !is(-1, 0) && is(1, 0) && !is(2, 0) ? 1 : tall && !is(1, 0) && is(-1, 0) && !is(-2, 0) ? 2 : wide && !is(0, -1) && is(0, 1) && !is(0, 2) ? 3 : wide && !is(0, 1) && is(0, -1) && !is(0, -2) ? 4 : 0); }
    const l = roadMid.get(key), u = x % CELL, v = y % CELL, across = [99, CELL - 1 - u, u, CELL - 1 - v, v][l], along = l < 3 ? v : u;
    return l && across < 2 && along >= 14 && along < 50;
  };
  const ink = (ramp, tone) => 0x1000000 + ramp + Math.max(0, Math.min(15, Math.round(tone)));
  const L = S.SUN, flat = L[2];
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const i = y * W + x, t = tiles[names[kind[i]]], e = edge[i], yy = round(y);
    const gx = (alt[y * W + Math.min(W - 1, x + 3)] - alt[y * W + Math.max(0, x - 3)]) / 6, gy = (alt[Math.min(H - 1, y + 3) * W + x] - alt[Math.max(0, y - 3) * W + x]) / 6;
    const sun = (-gx * L[0] - gy * L[1] + L[2]) / Math.hypot(gx, gy, 1) / flat;      // 1 on level ground
    let k = Math.max(0.6, Math.min(1.35, 1 + (sun - 1) * 1.5)); const dark = shade[i];
    const big = noise(x, y, 90, 1) * 0.6 + noise(x, y, 37, 2) * 0.4, mid = noise(x, y, 11, 3), fine = hash(x, yy, 4);
    if (t.style === "grass") {
      // Clumps three to six px wide, each with its own tone, so the meadow has a grain and does not look like static.
      const lean = Math.floor(yy * squash / 3 + noise(x, y, 20, 9) * 5), clump = hash(Math.floor((x + lean * 2) / 4), lean, 11), blade = hash(x, Math.floor(yy * squash / 4), 12);
      let tone = 5.2 + (big - 0.5) * 9 + (mid - 0.5) * 4 + (clump - 0.5) * 3.6 + (blade > 0.86 ? 2 : blade < 0.12 ? -2 : 0) + (k - 1) * 13;
      if (over[i] < 5) tone -= (5 - over[i]) * 0.7;
      if (dark) tone -= 5.5;
      col[i] = ink(ramps[t.ramp || "GREEN"], tone);
      if (t.flowers && !dark) { const c = hash(x >> 1, Math.floor(yy * squash) >> 1, 21); if (c < 0.006 * noise(x, y, 50, 22) * t.flowers) col[i] = hex(pick(["#fff2d8", "#ffd35a", "#ff9fb8", "#c7a4ff"], hash(x >> 1, Math.floor(yy * squash) >> 1, 23))); }
      continue;
    }
    let c;
    if (t.style === "road") {
      c = pick(t.colors.map(hex), 0.5 + (big - 0.5) * 0.9 + (mid - 0.5) * 0.5 + (fine - 0.5) * 0.55);
      const crack = Math.abs(noise(x, y, 46, 31) - 0.5); if (crack < 0.007 && noise(x, y, 80, 32) > 0.55) c = S.scale(c, 0.72);
      if (t.lane && lane(x, y, names[kind[i]]) && fine > 0.08) c = mix(hex(t.lane), c, 0.12 + 0.3 * mid);
      if (t.curb) {     // a stone edge that stands up from the road
        const joint = (Math.floor((x + yy) / 13) & 1) ? 1 : 0.94;
        if (e < 5) c = S.scale(hex(t.curb), (e < 1.5 ? 1.12 : 0.98) * joint); else if (e < 7) c = S.scale(c, 0.62); else if (e < 13) c = mix(c, hex(t.dust || t.curb), 0.16 * (13 - e) / 6);
      }
    } else if (t.style === "paving") {
      // Irregular flagstones: the nearest of some scattered points, with a joint where two are equally near.
      const g = 19, rows = wrap ? Math.round(wrap / g) : 0, v = rows ? wrap / rows : g, X = Math.floor(x / g), Y = Math.floor(yy / v); let a = 1e9, b = 1e9, id = 0;
      for (let j = -1; j <= 1; j++) for (let l = -1; l <= 1; l++) { const R = rows ? (Y + j + rows) % rows : Y + j, px = (X + l + 0.15 + 0.7 * hash(X + l, R, 41)) * g, py = (Y + j + 0.15 + 0.7 * hash(X + l, R, 42)) * v, d = Math.hypot(px - x, py - yy); if (d < a) { b = a; a = d; id = hash(X + l, R, 43); } else if (d < b) b = d; }
      c = S.scale(pick(t.colors.map(hex), id), 0.95 + 0.1 * mid + 0.06 * fine); if (b - a < 1.7) c = S.scale(c, 0.6); else if (b - a < 3) c = S.scale(c, 1.1);
      if (e < 4) c = S.scale(hex(t.colors[0]), 0.78 + 0.3 * fine);
    } else if (t.style === "water") {
      const deep = Math.min(1, e / 34); c = mix(hex(t.colors[t.colors.length - 1]), hex(t.colors[0]), deep * 0.85 + (big - 0.5) * 0.35 + (mid - 0.5) * 0.12);
      if (e < 12 && e < 7 + 5 * mid) { const g = 9, X = Math.floor(x / g), Y = Math.floor(yy / g), d = Math.hypot(x - (X + 0.5) * g - (hash(X, Y, 51) - 0.5) * 4, (yy - (Y + 0.5) * g) - (hash(X, Y, 52) - 0.5) * 4); c = d < 4.4 ? S.scale(pick(["#7d8a80", "#8f9a8c", "#6b7a74", "#97a37c"].map(hex), hash(X, Y, 53)), 1.22 - (d + (yy - (Y + 0.5) * g) * 0.7) * 0.08) : S.scale(c, 0.7); }
      else if (e < 14) c = mix(c, 0xdff6ee, 0.35);
      k = 1;
    } else if (t.style === "planks") {
      // Boards from side to side, each of its own wood, with a dark gap, a worn edge and nails over the beams.
      const row = Math.floor(yy / 16), v = yy - row * 16, off = Math.floor(hash(row, 1, 71) * 90), n = Math.floor((x + off) / 108), u = (x + off) % 108, id = hash(n, row, 72);
      c = S.scale(pick(t.colors.map(hex), id), 0.94 + 0.1 * noise(x, y * 5, 23, 73) + 0.07 * (hash(x >> 3, yy, 74) - 0.5));
      if (v < 2 || u < 2) c = S.scale(c, 0.42); else if (v < 4) c = S.scale(c, 1.14); else if (v > 13) c = S.scale(c, 0.84);
      if (id > 0.93) c = S.scale(c, 0.74);
      const b = x % 32; if ((b === 15 || b === 16) && (v === 6 || v === 7 || v === 11 || v === 12)) c = S.scale(c, 0.5);
    } else if (t.style === "plates") {
      // Steel sheets with seams, rivets along them, a raised tread and rust that creeps out of the corners.
      const g = 64, X = Math.floor(x / g), Y = Math.floor(yy / g), u = x % g, v = yy - Y * g, id = hash(X, Y, 75), near = Math.min(u, v, g - 1 - u, g - 1 - v);
      c = S.scale(pick(t.colors.map(hex), id * 0.7 + big * 0.3), 0.96 + 0.08 * mid);
      const a = (u >> 2) + (v >> 2), tread = t.tread !== false && near > 9 && ((u >> 2) & 1) === ((v >> 2) & 1) && ((a >> 1) & 1) === ((u >> 2) & 1);
      if (tread) c = S.scale(c, 1.1);
      const rust = noise(x, y, 27, 76) + noise(x, y, 8, 77) * 0.35 + (near < 8 ? 0.16 : 0); if (t.rust && rust > 1.02) c = mix(c, hex(t.rust), Math.min(0.75, (rust - 1.02) * 5));
      if (near < 1) c = S.scale(c, 0.46); else if (u === 1 || v === 1) c = S.scale(c, 1.25);
      const p = (x - 6) % 13, q = (yy - 6) % 13; if (near >= 4 && near < 7 && ((u > 3 && u < 60 && (v < 8 || v > 55) && p < 3) || ((u < 8 || u > 55) && q >= 0 && q < 3))) c = S.scale(c, p === 2 || q === 2 ? 0.66 : 1.3);
      if (t.stripe && e < 12) c = Math.floor((x + yy) / 10) & 1 ? hex(t.stripe) : 0x23262c;
    } else if (t.style === "rails") {
      // A track from side to side: gravel, sleepers, two rails that shine on top.
      const v = yy % CELL, s = x % 18, stone = hash(x >> 1, yy >> 1, 78);
      c = S.scale(pick(t.colors.map(hex), stone), 0.86 + 0.3 * hash(x >> 1, (yy >> 1) + 1, 79));
      if (v > 9 && v < 55 && s < 9) c = S.scale(hex(t.wood || "#5d4030"), (s === 0 ? 1.2 : s === 8 ? 0.7 : 0.92) + 0.14 * noise(x * 3, y, 9, 80));
      for (const r of [19, 43]) if (v >= r && v < r + 5) c = v === r ? 0xc9d4d8 : v === r + 1 ? 0x8d9aa2 : v < r + 4 ? 0x59636c : 0x2a2d33;
    } else if (t.style === "belt") {
      // A conveyor: ribs, and arrows that say which way it carries.
      const v = yy % CELL, u = ((t.left ? x : W - 1 - x) % 32 + 32) % 32, arrow = Math.abs(v - 32);
      c = S.scale(hex(t.colors[0]), x % 8 < 1 ? 0.6 : x % 8 < 2 ? 1.22 : 1);
      if (arrow < 14 && u >= arrow * 0.8 + 4 && u < arrow * 0.8 + 11) c = hex(t.colors[1]);
      if (v < 7 || v > 56) c = v === 6 || v === 57 ? 0x15181e : (Math.floor((x + (v < 7 ? v : 63 - v)) / 8) & 1 ? hex(t.colors[1]) : 0x2a2e36);
    } else if (t.style === "lava") {
      // Crusts that drift on something brighter than day: the bright part glows, whatever the light is.
      const crack = Math.abs(noise(x, y, 30, 81) - 0.5) + Math.abs(noise(x, y, 13, 82) - 0.5) * 0.5; const g = t.glow;
      if (crack < 0.07 || e < 3) { col[i] = 0x2000000 + hex(g[0]); continue; } if (crack < 0.12 || e < 6) { col[i] = 0x2000000 + hex(g[1]); continue; } if (crack < 0.17) { col[i] = 0x2000000 + hex(g[2]); continue; }
      c = S.scale(pick(t.colors.map(hex), mid), 0.9 + 0.2 * fine); k = 1;
    } else c = pick(t.colors.map(hex), 0.5 + (big - 0.5) + (mid - 0.5) * 0.7 + (fine - 0.5) * 0.5);
    col[i] = S.lit(c, dark ? Math.min(k, 1) * 0.56 : k);
  }
  // ---- the view: column by column from the back, so a rise in front covers what is behind it
  let top = Math.ceil(alt.reduce((a, b) => Math.max(a, b), 0) * rise), from = 0;
  if (wrap) { const flush = Math.ceil(level.level * rise); while ((Math.floor(phase * squash) - flush + top) % 8) top++; from = Math.floor(phase * squash) - flush + top; }
  const VH = Math.ceil((H * squash + top) / 8) * 8;
  const view = new Int32Array(W * VH), high = new Uint8Array(W * VH), mat = new Uint8Array(W / 8 * VH / 8), kindOut = new Uint8Array(W * VH), shadeOut = new Uint8Array(W * VH);
  for (let x = 0; x < W; x++) {
    let was = -1, first = -1;
    for (let y = 0; y < H; y++) {
      const i = y * W + x, sy = Math.min(VH - 1, Math.max(0, Math.floor(y * squash - alt[i] * rise) + top));
      if (first < 0) { first = sy; was = sy - 1; }
      for (let s = sy > was ? was + 1 : sy; s <= sy; s++) { view[s * W + x] = col[i]; high[s * W + x] = Math.round(alt[i]); kindOut[s * W + x] = kind[i]; shadeOut[s * W + x] = shade[i] ? 1 : 0; }
      was = sy;
    }
    // Past the edge of the land the picture goes on as in a mirror.
    const copy = (s, from) => { view[s * W + x] = view[from * W + x]; high[s * W + x] = high[from * W + x]; kindOut[s * W + x] = kindOut[from * W + x]; shadeOut[s * W + x] = shadeOut[from * W + x]; };
    for (let s = was + 1; s < VH; s++) copy(s, Math.max(0, 2 * was - s + 1));
    for (let s = first - 1; s >= 0; s--) copy(s, Math.min(VH - 1, 2 * first - s - 1));
  }
  // One byte for 8 x 8 px of the view tells the engine what lives there: 0 nothing, 1..3 grass by length, 4 water. 128 is added in the shade.
  for (let j = 0; j < VH / 8; j++) for (let l = 0; l < W / 8; l++) {
    let g = 0, wet = 0, long = 0, dim = 0; for (let v = 0; v < 8; v++) for (let u = 0; u < 8; u++) { const t = tiles[names[kindOut[(j * 8 + v) * W + l * 8 + u]]]; if (t.style === "grass") { g++; long = t.long || 1; } if (t.style === "water") wet++; dim += shadeOut[(j * 8 + v) * W + l * 8 + u]; }
    const bare = noise(l * 8, wrap ? (j * 8 - from) / squash + phase : j * 12, 70, 61);
    mat[j * (W / 8) + l] = wet > 60 ? 4 : g > 34 ? (bare < 0.3 ? 1 : Math.min(3, long + (bare > 0.62 ? 1 : 0))) : 0;
    if (dim > 32) mat[j * (W / 8) + l] |= 128;
  }
  const low = Buffer.alloc((W / 4) * (VH / 4)); for (let j = 0; j < VH / 4; j++) for (let l = 0; l < W / 4; l++) low[j * W / 4 + l] = high[(j * 4 + 2) * W + l * 4 + 2];
  const heights = Buffer.alloc((w * 4 + 1) * (h * 4 + 1)); for (let j = 0; j <= h * 4; j++) for (let l = 0; l <= w * 4; l++) heights[j * (w * 4 + 1) + l] = Math.round(alt[Math.min(H - 1, j * 16) * W + Math.min(W - 1, l * 16)] * 2);
  return { W, H: VH, top, from, view, low, mat, heights, altAt: (x, y) => alt[Math.max(0, Math.min(H - 1, Math.round(y))) * W + Math.max(0, Math.min(W - 1, Math.round(x)))] };
}
module.exports = { draw, hash, hex, CELL };
