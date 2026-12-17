#!/usr/bin/env node
// Turns a game's art.json and level files into the one pack the engine reads, and a header with the names in it.
//
//   node tools/pack.js games/NAME [--out build/NAME] [--sheet]
//
// Writes into the out folder:
//   pack.bin   palette, objects, the ground of every level as one picture, and the letters the game uses
//   pack.h     OBJ_*, LEVEL_*, MARK_* and COLOR_* for the game's C code
//   sheet.png  with --sheet: every object at eight headings, to look at
//   map-NAME.png  with --sheet: the ground of each level
//
// The device has no GPU and no FPU. What never moves is therefore drawn here, with its light and shadow (stack.js,
// land.js), and stored with the height of every pixel. What moves ("live" in art.json) is stored as its skin, voxel
// by voxel with the way each one faces, and the engine turns, tips and lights it for every picture.
// docs/art.md describes art.json. Needs only Node (no packages).
"use strict";
const fs = require("fs"), path = require("path"), zlib = require("zlib"), crypto = require("crypto");
const S = require("./stack.js"), Land = require("./land.js"), { writePng } = require("./png.js");

const ROOT = path.join(__dirname, "..");
const VERSION = 3, MAX_BYTES = 5.5 * 1024 * 1024;
const ART_FIRST = 1, GLOW_FIRST = 208, UI_FIRST = 240;
const LEVELS = 12, LEVEL_0 = 0.40, LEVEL_STEP = 0.085;      // the tones a live voxel can take: su_live.c has the same
// The order is SU_INK and so on in engine/include/susuki.h.
const UI = ["#000000", "#10121c", "#2b3044", "#59607a", "#9aa3b8", "#f4f1e6", "#ffcf5c", "#f08a3c",
  "#e2483d", "#ff8fa3", "#7ee081", "#2f8f5b", "#6fd3ff", "#3467c9", "#a86bd8", "#8a5a3b"];

function fail(msg) { console.error("pack: " + msg); process.exit(1); }

// ---- colour ----------------------------------------------------------------------------------------------------
const hex = s => { const m = /^#([0-9a-f]{6})$/i.exec(s || ""); if (!m) fail("not a colour: " + s); return parseInt(m[1], 16); };
const { rgb, join, lit } = S;
const to565 = c => (c >> 19 & 31) << 11 | (c >> 10 & 63) << 5 | (c >> 3 & 31);
const apart = (a, b) => { const p = rgb(a), q = rgb(b); return 3 * (p[0] - q[0]) ** 2 + 5 * (p[1] - q[1]) ** 2 + 2 * (p[2] - q[2]) ** 2; };
const blend = (list, n) => Array.from({ length: n }, (_, i) => { const at = i / (n - 1) * (list.length - 1), k = Math.min(list.length - 2, Math.floor(at)), t = at - k, a = rgb(list[k]), b = rgb(list[k + 1]); return join(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t); });

// Median cut over the art's colours, then a few rounds of k-means. `pinned` colours are kept exactly.
function makePalette(count, pinned, room) {
  const keep = [...new Set(pinned)];
  if (keep.length > room) fail("too many tile colours: " + keep.length);
  let list = [...count].filter(([c]) => !keep.includes(c)).map(([c, n]) => ({ c, v: rgb(c), n: Math.sqrt(n) }));
  room -= keep.length;
  if (list.length <= room) return keep.concat(list.map(e => e.c));
  let boxes = [list];
  while (boxes.length < room) {
    let best = -1, at = 0, axis = 0;
    boxes.forEach((b, i) => {
      if (b.length < 2) return;
      const total = b.reduce((s, e) => s + e.n, 0);
      for (let k = 0; k < 3; k++) {
        const mean = b.reduce((s, e) => s + e.n * e.v[k], 0) / total, spread = b.reduce((s, e) => s + e.n * (e.v[k] - mean) ** 2, 0);
        if (spread > best) { best = spread; at = i; axis = k; }
      }
    });
    if (best < 0) break;
    const b = boxes[at].sort((p, q) => p.v[axis] - q.v[axis]), half = b.reduce((s, e) => s + e.n, 0) / 2;
    let sum = 0, cut = 0;
    while (cut < b.length - 1 && sum < half) sum += b[cut++].n;
    boxes.splice(at, 1, b.slice(0, Math.max(1, cut)), b.slice(Math.max(1, cut)));
  }
  const mean = b => { const t = b.reduce((s, e) => s + e.n, 0); return join(...[0, 1, 2].map(k => b.reduce((s, e) => s + e.n * e.v[k], 0) / t)); };
  let mids = boxes.map(mean);
  for (let round = 0; round < 6; round++) {
    const sets = mids.map(() => []);
    for (const e of list) { let b = 0, d = Infinity; mids.forEach((m, i) => { const q = apart(m, e.c); if (q < d) { d = q; b = i; } }); sets[b].push(e); }
    mids = mids.map((m, i) => sets[i].length ? mean(sets[i]) : m);
  }
  return keep.concat(mids);
}

// ---- objects ---------------------------------------------------------------------------------------------------
// 32 ways a voxel can face: up, four rings of seven or eight, as signed bytes of 1/127.
const WAYS = [[0, 0, 1]];
for (const [count, z, from] of [[8, 0.85, 0], [8, 0.5, 0.5], [8, 0, 0], [7, -0.55, 0]]) for (let i = 0; i < count; i++) { const a = (i + from) / count * 2 * Math.PI, r = Math.sqrt(1 - z * z); WAYS.push([Math.cos(a) * r, Math.sin(a) * r, z]); }

// The voxels a camera above can see, as runs: x, y, z, length, then colour and facing for each. Five groups, so that
// the engine can leave out sides that face away: seen from anywhere, +x, -x, +y (front), -y. Runs of the last two go along x.
function skinOf(m, seen) {
  const { w, h, n, vox } = m, at = (x, y, z) => x >= 0 && y >= 0 && x < w && y < h && z < n && vox[(z * h + y) * w + x] >= 0, groups = [[], [], [], [], []], way = new Map();
  const group = (x, y, z) => {
    if (!at(x, y, z)) return -1;
    if (!at(x, y, z + 1)) return 0;
    const open = [!at(x + 1, y, z), !at(x - 1, y, z), !at(x, y + 1, z), !at(x, y - 1, z)], k = open.filter(Boolean).length;
    return k === 0 ? -1 : k > 1 ? 0 : 1 + open.indexOf(true);
  };
  const voxel = (x, y, z) => {
    const i = (z * h + y) * w + x, key = (m.nx[i] + 100) * 40401 + (m.ny[i] + 100) * 201 + m.nz[i] + 100;
    if (!way.has(key)) { let b = 0, d = -9; WAYS.forEach((v, k) => { const q = v[0] * m.nx[i] + v[1] * m.ny[i] + v[2] * m.nz[i]; if (q > d) { d = q; b = k; } }); way.set(key, b); }
    return [vox[i], way.get(key) | m.open[i] >> 1 << 5];
  };
  // What nobody will see is left out, except for gaps of up to three: a new run costs as much.
  const run = (g, x, y, z, dx, dy, len) => {
    if (!seen) { put(g, x, y, z, dx, dy, len); return; }
    const on = i => seen[(z * h + y + dy * i) * w + x + dx * i];
    for (let a = 0; a < len; a++) { if (!on(a)) continue; let b = a + 1, last = a; while (b < len && b - last <= 3) { if (on(b)) last = b; b++; } put(g, x + dx * a, y + dy * a, z, dx, dy, last - a + 1); a = last; }
  };
  const put = (g, x, y, z, dx, dy, len) => groups[g].push({ x, y, z, v: Array.from({ length: len }, (_, i) => voxel(x + dx * i, y + dy * i, z)) });
  for (let z = n - 1; z >= 0; z--) {      // from the top down: what is hidden then costs a look, and no drawing
    for (let x = 0; x < w; x++) for (let y = 0; y < h; y++) { const g = group(x, y, z); if (g < 0 || g > 2) continue; let e = y + 1; while (e < h && e - y < 255 && group(x, e, z) === g) e++; run(g, x, y, z, 0, 1, e - y); y = e - 1; }
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const g = group(x, y, z); if (g < 3) continue; let e = x + 1; while (e < w && e - x < 255 && group(e, y, z) === g) e++; run(g, x, y, z, 1, 0, e - x); x = e - 1; }
  }
  return { w, h, n, groups };
}

// Which voxels show at all when the thing only ever faces from..to degrees (0 is north), tipped by up to ten degrees.
function seenOf(m, [from, to], tilt) {
  const { w, h, n, vox } = m, seen = new Uint8Array(w * h * n), R = Math.ceil(Math.hypot(w, h, n)) + 2, size = 2 * R, best = new Float32Array(size * size), sq = Math.sin(tilt), up = Math.cos(tilt), list = [];
  for (let z = 0; z < n; z++) for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) if (vox[(z * h + y) * w + x] >= 0) list.push(x, y, z);
  const turns = []; for (let a = from; a < to; a += 9) turns.push(a); turns.push(to);
  for (const a of turns) for (const tip of [-10, -4, 0, 4, 10]) {
    const t = (a + 180) * Math.PI / 180, c = Math.cos(t), s = Math.sin(t), pc = Math.cos(tip * Math.PI / 180), ps = Math.sin(tip * Math.PI / 180);
    const at = new Int32Array(list.length / 3), high = new Float32Array(list.length / 3); best.fill(-1e9);
    for (let i = 0; i < at.length; i++) {
      const x = list[i * 3] - (w - 1) / 2, y = list[i * 3 + 1] - (h - 1) / 2, z = list[i * 3 + 2] - (n - 1) / 2, f = y * pc - z * ps, k = z * pc + y * ps, X = x * c - f * s, Y = x * s + f * c;
      at[i] = Math.floor(Y * sq - k * up + R) * size + Math.floor(X + R); high[i] = k; if (k > best[at[i]]) best[at[i]] = k;
    }
    for (let i = 0; i < at.length; i++) if (high[i] >= best[at[i]] - 0.8) seen[(list[i * 3 + 2] * h + list[i * 3 + 1]) * w + list[i * 3]] = 1;
  }
  return seen;
}

// One picture, cut to what is in it. Colours are 24-bit, heights are px above its own ground.
function crop(b) {
  let x0 = b.W, y0 = b.H, x1 = 0, y1 = 0;
  for (let y = 0; y < b.H; y++) for (let x = 0; x < b.W; x++) if (b.col[y * b.W + x] >= 0) { x0 = Math.min(x0, x); x1 = Math.max(x1, x + 1); y0 = Math.min(y0, y); y1 = Math.max(y1, y + 1); }
  if (!x1) return { x: 0, y: 0, w: 0, h: 0, c: [], z: [] };
  const w = x1 - x0, h = y1 - y0, f = { x: x0 - b.left, y: y0 - b.up, w, h, c: new Int32Array(w * h), z: new Uint8Array(w * h) };
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const i = (y + y0) * b.W + x + x0; f.c[y * w + x] = b.col[i]; f.z[y * w + x] = b.alt[i]; }
  return f;
}

function loadObject(name, spec, dirs, art) {
  let def, dir;
  for (const d of dirs) { def = d.json.objects.find(o => o.id === spec.id); if (def) { dir = d.dir; break; } }
  if (!def) fail(`${name}: no object "${spec.id}" in objects.json`);
  if (def.parts && def.parts.length) fail(`${name}: "${spec.id}" has moving parts; the device draws objects of one part`);
  const size = spec.size || 1, paints = spec.paints || [0], live = !!spec.live, headings = live ? 0 : spec.headings || 0, glow = new Set(), models = [];
  if (def.w * size > 255 || def.h * size > 255 || def.count * size > 200) fail(name + " is too big: at most 255 x 255 x 200 px");
  const frames = live || headings ? spec.frames || def.paints[paints[0]].frames.length : 1;
  for (const n of paints) {
    const paint = def.paints[n];
    if (!paint) fail(`${name}: "${spec.id}" has no paint ${n}`);
    for (const e of paint.emissive) glow.add(join(...e));
    for (let f = 0; f < frames; f++) { const m = S.load(dir, def, n, f, size); if (live) m.skin32 = skinOf(m, spec.faces && seenOf(m, spec.faces, (art.tilt || S.TILT) * Math.PI / 180)); models.push(m); }
  }
  // "solid" in art.json is in engine units (2 px); an object's own is in its voxels.
  let solid = spec.solid; const half = v => Math.max(1, Math.round(v * size / 2));
  if (solid === undefined) solid = Array.isArray(def.solid) ? def.solid.map(half) : typeof def.solid === "number" ? half(def.solid) : def.solid === true ? [half(def.w / 2), half(def.h / 2)] : undefined;
  const o = { name, spec, def, headings, frames, paints: paints.length, fps: frames > 1 ? Math.round(def.fps) : 0, live, top: def.count * size, solid, light: spec.light, glow, models, pics: [], made: new Map(), tilt: art.tilt || S.TILT };
  // A picture of one paint, frame and turn (256 to a circle), made when something asks for it.
  o.picture = (paint, frame, turn) => {
    const key = [paint, frame, turn].join();
    if (!o.made.has(key)) { o.made.set(key, o.pics.length); o.pics.push(crop(S.bake(models[paint * frames + frame], (turn / 256 + 0.5) * 2 * Math.PI, { tilt: o.tilt, outline: spec.outline }))); }
    return o.made.get(key);
  };
  for (let p = 0; p < paints.length; p++) for (let f = 0; f < frames; f++) for (let h = 0; h < headings; h++) o.picture(p, f, Math.round(h / headings * 256));
  return o;
}

// ---- levels ----------------------------------------------------------------------------------------------------
const hash = Land.hash;
const STRIP = 8, STRIP_PX = 320;              // a strip is eight cells from north to south: one screen
function buildLevel(name, file, art, objects, ramps) {
  const lines = fs.readFileSync(file, "utf8").replace(/\r/g, "").split("\n").filter(l => l.length && !l.startsWith("//"));
  return /^plan /.test(lines[0] || "") ? buildStrips(name, lines, art, objects, ramps) : buildPart(name, lines, art, objects, ramps, null);
}
// A long way made of few strips: "plan ABAC" says their order from the south, where one starts, to the north. Each strip
// is painted once. All begin and end with the same row, without things on it, so that any two fit together.
function buildStrips(name, lines, art, objects, ramps) {
  if (Math.abs(STRIP * Land.CELL * Math.sin((art.tilt || S.TILT) * Math.PI / 180) - STRIP_PX) > 0.01) fail(`${name}: strips need "tilt": 38.6821875 in art.json, so that eight cells are 320 px`);
  const plan = lines[0].slice(5).trim(), parts = new Map(); let now = null;
  for (const l of lines.slice(1)) { const m = /^strip (\S)$/.exec(l); if (m) parts.set(m[1], now = []); else if (now) now.push(l); else fail(`${name}: "strip X" must come after the plan`); }
  const used = [...new Set(plan)], strips = [], border = [];
  for (const k of used) {
    const p = parts.get(k); if (!p) fail(`${name}: no strip ${k}`);
    const cut = p.indexOf("heights"), rows = cut < 0 ? p : p.slice(0, cut), high = cut < 0 ? rows.map(r => "0".repeat(r.length)) : p.slice(cut + 1);
    if (rows.length !== STRIP || high.length !== STRIP) fail(`${name}: strip ${k} has ${rows.length} rows and ${high.length} of heights; it needs ${STRIP}`);
    for (const r of [rows[0] + " " + high[0], rows[STRIP - 1] + " " + high[STRIP - 1]]) if (border.push(r) && r !== border[0]) fail(`${name}: strip ${k}: the first and the last row must be ${border[0]}`);
    const wide = [rows[0], rows[0], ...rows, rows[0], rows[0]], tall = [high[0], high[0], ...high, high[0], high[0]];
    strips.push(buildPart(`${name} ${k}`, [...wide, "heights", ...tall], art, objects, ramps, { wrap: STRIP * Land.CELL, phase: 2 * Land.CELL, level: Math.max(...high[0]) * (art.hill || 12) }));
    if (strips[strips.length - 1].edge) fail(`${name}: strip ${k} has things on its first or last row`);
  }
  // Put them one after the other, from the north.
  const order = [...plan].reverse().map(k => used.indexOf(k)), w = strips[0].w, h = order.length * STRIP, N = w * STRIP, cut = (b, row, from, rows) => b.slice(from * row, (from + rows) * row);
  if (h > 128) fail(`${name}: ${order.length} strips; a level may have 16`);
  const all = { name, w, h, plan: Buffer.from(order), chars: Buffer.concat(order.map(i => cut(strips[i].chars, w, 2, STRIP))), flags: Buffer.concat(order.map(i => cut(strips[i].flags, w, 2, STRIP))), things: [], marks: [] };
  order.forEach((i, at) => { const dy = (at - 0) * STRIP * 32 - 64; for (const t of strips[i].things) all.things.push({ ...t, n: t.n - 2 * w + at * N, y: t.y + dy }); for (const m of strips[i].marks) all.marks.push({ ...m, y: m.y + dy }); });
  if (all.things.length > 4096) fail(`${name}: ${all.things.length} objects; a level may have 4096`);
  // "crop": so many px at the left and the right that the camera never shows are not stored.
  const crop = art.crop || 0; if (crop % 8 || w * Land.CELL - 2 * crop < 240) fail(`${name}: "crop" must be a multiple of 8 and leave 240 px`);
  const g = strips.map(s => s.land), F = g[0].W, W = F - 2 * crop, hw = w * 4 + 1, view = new Int32Array(used.length * W * STRIP_PX);
  g.forEach((l, i) => { for (let y = 0; y < STRIP_PX; y++) view.set(l.view.subarray((l.from + y) * F + crop, (l.from + y) * F + crop + W), (i * STRIP_PX + y) * W); });
  const part = (b, l, px) => Buffer.concat(Array.from({ length: STRIP_PX / px }, (_, y) => b.slice(((l.from / px + y) * F + crop) / px, ((l.from / px + y) * F + crop + W) / px)));
  all.land = { W, H: order.length * STRIP_PX, top: Math.ceil(strips[0].level * Math.cos((art.tilt || S.TILT) * Math.PI / 180)), view,
    low: Buffer.concat(g.map(l => part(l.low, l, 4))), mat: Buffer.concat(g.map(l => part(l.mat, l, 8))), left: crop,
    heights: Buffer.concat([...order.map(i => cut(g[i].heights, hw, 8, STRIP * 4)), cut(g[order[order.length - 1]].heights, hw, 8 + STRIP * 4, 1)]) };
  return all;
}
function buildPart(name, lines, art, objects, ramps, strip) {
  const split = lines.indexOf("heights");
  const rows = split < 0 ? lines : lines.slice(0, split), high = split < 0 ? [] : lines.slice(split + 1);
  const w = Math.max(...rows.map(r => r.length)), h = rows.length, legend = art.legend || {}, step = art.hill || 12;
  if (w < 4 || h < 8 || w > 40 || h > 48) fail(`${name}: ${w} x ${h} cells; a level is 4 x 8 to 40 x 48`);
  if (high.length && (high.length !== h || high.some(r => r.length < w || /[^0-9]/.test(r)))) fail(name + ": the heights must be as many digits as the map has cells");
  const cell = (x, y) => {
    const ch = rows[y][x] || art.outside || " ";
    if (!legend[ch]) fail(`${name}: "${ch}" at column ${x + 1}, row ${y + 1} is not in art.json's legend`);
    return legend[ch];
  };
  const spec = (x, y) => { const t = art.tiles[cell(x, y).tile]; if (!t) fail(`${name}: no tile "${cell(x, y).tile}"`); return t; };
  const chars = Buffer.alloc(w * h), flags = Buffer.alloc(w * h), things = [], marks = [];
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const here = cell(x, y), s = spec(x, y), n = y * w + x;
    chars[n] = (rows[y][x] || art.outside || " ").charCodeAt(0);
    flags[n] = s.solid ? 1 : 0;
    const add = (o, i, dx, dy, pick) => {
      const id = objects.findIndex(k => k.name === o.object);
      if (id < 0) fail(`${name}: no object "${o.object}"`);
      const r = k => hash(x * 31 + i, y * 17 + k, 91), any = v => v === undefined || v === "any", turns = objects[id].spec.turns || 4;
      things.push({ n, x: Math.round((x + dx) * 32), y: Math.round((y + dy) * 32), id, paint: any(o.paint) && (pick || o.paint === "any") ? Math.floor(r(1) * objects[id].paints) : o.paint || 0,
        turn: (o.heading === "any" || (pick && o.heading === undefined) ? Math.round((Math.floor(r(2) * turns) + 0.15) * 256 / turns) : Math.round((o.heading === undefined ? 180 : o.heading) / 360 * 256)) & 255 });
    };
    for (const o of here.object ? [here] : here.objects || []) add(o, o.dx * 9 + o.dy * 7 || 0, 0.5 + (o.dx || 0), 0.5 + (o.dy || 0), false);
    if (here.mark) marks.push({ mark: here.mark, x: x * 32 + 16, y: y * 32 + 16, turn: Math.round((here.heading || 0) / 360 * 65536) & 65535 });
    (s.scatter || []).forEach((o, k) => {
      const want = o.perTile + hash(x, y, 300 + k);
      if (!here.object && !here.objects && !here.mark) for (let i = 0; i < Math.floor(want); i++) add(o, i + 10 * k + 1, 0.2 + hash(x, y, 400 + i + 20 * k) * 0.6, 0.2 + hash(x, y, 500 + i + 20 * k) * 0.6, true);
    });
  }
  if (things.length > 4096) fail(`${name}: ${things.length} objects; a level may have 4096`);
  const tilt = (art.tilt || S.TILT) * Math.PI / 180;
  const still = things.filter(t => objects[t.id].spec.shadow !== false).map(t => ({ m: objects[t.id].models[t.paint * objects[t.id].frames], turn: (t.turn / 256 + 0.5) * 2 * Math.PI, x: t.x * 2, y: t.y * 2 }));
  const land = Land.draw({ w, h, tiles: art.tiles, ...strip, steep: art.steep, base: art.base, tile: (x, y) => cell(x, y).tile, hill: (x, y) => high.length ? +high[y][x] * step : 0 }, still, ramps, Math.sin(tilt), Math.cos(tilt));
  const edge = strip && things.some(t => t.n < 3 * w || t.n >= (2 + STRIP - 1) * w);
  for (const t of things) { t.alt = Math.round(land.altAt(t.x * 2, t.y * 2)); if (!objects[t.id].live) t.pic = objects[t.id].picture(t.paint, 0, t.turn); }
  return { name, w, h, chars, flags, things, marks, land, edge, level: strip ? strip.level : 0 };
}

// ---- letters ---------------------------------------------------------------------------------------------------
function lettersOf(dir, english) {
  const set = new Set();
  for (let c = 32; c < 127; c++) set.add(c);
  const read = d => fs.readdirSync(d, { withFileTypes: true }).forEach(e => {
    if (e.isDirectory()) read(path.join(d, e.name));
    else if (/\.[ch]$/.test(e.name)) {
      let text = fs.readFileSync(path.join(d, e.name), "utf8").replace(/\/\*[^]*?\*\/|\/\/[^\n]*/g, "");
      if (english) text = text.replace(/\bSU_T\(\s*"(?:[^"\\]|\\.)*"\s*,/g, "");      // the Chinese half of SU_T("中文", "English")
      for (const ch of text) if (ch.codePointAt(0) > 126) set.add(ch.codePointAt(0));
    }
  });
  read(dir);
  read(path.join(ROOT, "engine/src"));       // the settings page
  return set;
}
function makeFont(want) {
  const lines = zlib.gunzipSync(fs.readFileSync(path.join(ROOT, "fonts/fusion-pixel-12px-zh_hans.bdf.gz"))).toString("utf8").split("\n"), out = [];
  for (let i = 0; i < lines.length; i++) {
    if (!lines[i].startsWith("ENCODING ")) continue;
    const cp = +lines[i].slice(9);
    if (!want.has(cp)) continue;
    let adv = 12, box = [0, 0, 0, 0];
    for (; !lines[i].startsWith("BITMAP"); i++) { if (lines[i].startsWith("DWIDTH")) adv = +lines[i].split(" ")[1]; if (lines[i].startsWith("BBX")) box = lines[i].split(" ").slice(1).map(Number); }
    const rows = new Uint16Array(14);    // the baseline is under row 10
    for (let y = 0; y < box[1]; y++) {
      const s = lines[++i].trim(), at = 11 - box[3] - box[1] + y, bits = parseInt(s.padEnd(4, "0").slice(0, 4), 16) >> box[2];
      if (at >= 0 && at < 14) rows[at] = bits;
    }
    out.push({ cp, adv, rows }); want.delete(cp);
  }
  if (want.size) fail("the font has no letter for: " + [...want].map(c => String.fromCodePoint(c)).join(" "));
  return out.sort((a, b) => a.cp - b.cp);
}

// ---- the pack --------------------------------------------------------------------------------------------------
function main() {
  const args = process.argv.slice(2), game = args.find(a => !a.startsWith("-") && args[args.indexOf(a) - 1] !== "--out");
  if (!game || !fs.existsSync(path.join(game, "art.json"))) fail("usage: node tools/pack.js games/NAME [--out DIR] [--sheet]");
  const out = args.includes("--out") ? args[args.indexOf("--out") + 1] : path.join(ROOT, "build", path.basename(game));
  const art = JSON.parse(fs.readFileSync(path.join(game, "art.json"), "utf8"));
  const tilt = (art.tilt || S.TILT) * Math.PI / 180, squash = Math.sin(tilt), rise = Math.cos(tilt);
  const dirs = S.artDirs(ROOT, game);

  // Ramps are 16 tones in a row, from shade to light: the engine moves grass up and down them.
  const ramps = {}, pinned = [];
  for (const [n, list] of Object.entries(art.ramps || { GREEN: ["#173f34", "#2f6b35", "#5c9a3a", "#b6cf5a"] })) { ramps[n] = ART_FIRST + pinned.length; pinned.push(...blend(list.map(hex), 16)); }
  const rampEnd = ART_FIRST + pinned.length;
  if (rampEnd > 81) fail("at most five ramps");
  const objects = Object.entries(art.objects || {}).map(([n, s]) => loadObject(n, s, dirs, art));
  // A level is its file, or { "file", "legend", "base" }: letters and a base tile of its own.
  const levels = Object.entries(art.levels || {}).map(([n, f]) => typeof f === "string" ? buildLevel(n, path.join(game, f), art, objects, ramps) : buildLevel(n, path.join(game, f.file), { ...art, legend: { ...art.legend, ...f.legend }, base: f.base }, objects, ramps));
  const font = makeFont(lettersOf(game, process.env.SU_LANG === "en"));

  const count = new Map(), glow = [];
  for (const o of objects) for (const g of o.glow) if (!glow.includes(g)) glow.push(g);
  if (glow.length > UI_FIRST - GLOW_FIRST) fail(`${glow.length} glowing colours; the palette has room for ${UI_FIRST - GLOW_FIRST}`);
  for (const t of Object.values(art.tiles || {})) if (t.style === "lava") for (const g of t.glow) if (!glow.includes(hex(g))) glow.push(hex(g));
  const see = (c, n) => { c &= 0xfcfcfc; count.set(c, (count.get(c) || 0) + n); };
  for (const o of objects) {
    for (const f of o.pics) for (const c of f.c) if (c >= 0 && !o.glow.has(c)) see(c, 1);
    if (o.live) for (let p = 0; p < o.paints; p++) { const own = new Map(); for (const g of o.models[p * o.frames].skin32.groups) for (const r of g) for (const [c] of r.v) own.set(c, (own.get(c) || 0) + 1);
      for (const [c, n] of own) if (!o.glow.has(c)) for (let l = 2; l < LEVELS; l++) see(lit(c, LEVEL_0 + l * LEVEL_STEP), n * (o.spec.weight || 2) / 2); }
  }
  for (const l of levels) for (const c of l.land.view) if (c < 0x1000000) see(c, 0.15);
  for (const c of Object.values(art.colors || {})) pinned.push(hex(c));
  const base = makePalette(count, pinned, GLOW_FIRST - ART_FIRST), palette = new Array(256).fill(0);
  base.forEach((c, i) => palette[ART_FIRST + i] = c); glow.forEach((c, i) => palette[GLOW_FIRST + i] = c); UI.forEach((c, i) => palette[UI_FIRST + i] = hex(c));
  const memo = new Map();
  const index = c => { if (!memo.has(c)) { let b = 0, d = Infinity; base.forEach((p, i) => { const q = apart(p, c); if (q < d) { d = q; b = i; } }); memo.set(c, ART_FIRST + b); } return memo.get(c); };
  const isArt = i => i >= ART_FIRST && i < ART_FIRST + base.length, isRamp = i => i >= ART_FIRST && i < rampEnd, tone = (i, d) => { const t = (i - ART_FIRST) % 16; return i - t + Math.max(0, Math.min(15, t + d)); };
  // Every colour in shadow, then every colour at each tone of light.
  const dim = Buffer.alloc(256), remap = Buffer.alloc(256 * LEVELS);
  for (let i = 0; i < 256; i++) {
    dim[i] = isRamp(i) ? tone(i, -5) : isArt(i) ? index(lit(palette[i], 0.56)) : i;
    for (let l = 0; l < LEVELS; l++) { const k = LEVEL_0 + l * LEVEL_STEP; remap[l * 256 + i] = isArt(i) ? index(lit(palette[i], k)) : i; }
  }
  // A live voxel keeps the palette colour nearest its own, so tones are looked up from there.
  const parts = []; let size = 0;
  const put = (b, align = 4) => { const gap = (align - size % align) % align; if (gap) { parts.push(Buffer.alloc(gap)); size += gap; } const at = size; parts.push(b); size += b.length; return at; };
  const HEAD = 88; put(Buffer.alloc(HEAD));
  const pal = Buffer.alloc(512); palette.forEach((c, i) => pal.writeUInt16LE(to565(c), i * 2));
  const ways = Buffer.alloc(96); WAYS.forEach((v, i) => v.forEach((a, k) => ways.writeInt8(Math.round(a * 127), i * 3 + k)));
  const atPal = put(pal), atDim = put(dim), atRemap = put(remap), atWays = put(ways);

  const defs = Buffer.alloc(objects.length * 24), pictures = [], skins = [], seen = new Map(), cost = [];
  const store = b => { const id = crypto.createHash("sha1").update(b).digest("hex"); if (!seen.has(id)) seen.set(id, put(b, 1)); return seen.get(id); };
  objects.forEach((o, i) => {
    const before = size; o.first = o.live ? skins.length : pictures.length;
    for (const f of o.pics) {
      const body = [], at = [];
      for (let y = 0; y < f.h; y++) {
        const spans = []; let x = 0, last = 0, n = 0; if (y % 16 === 0) at.push(body.length);
        while (x < f.w) {
          while (x < f.w && f.c[y * f.w + x] < 0) x++;
          if (x >= f.w) break;
          const from = x; while (x < f.w && f.c[y * f.w + x] >= 0 && x - from < 255) x++;
          if (from - last > 255) fail(o.name + " is too wide");
          spans.push(from - last, x - from); last = x; n++;
          for (let k = from; k < x; k++) { const c = f.c[y * f.w + k]; spans.push(o.glow.has(c) ? GLOW_FIRST + glow.indexOf(c) : index(c)); } for (let k = from; k < x; k++) spans.push(f.z[y * f.w + k] + 2);
        }
        body.push(n, ...spans);
      }
      const starts = Buffer.alloc(at.length * 4); at.forEach((v, k) => starts.writeUInt32LE(v, k * 4));
      pictures.push({ x: f.x, y: f.y, w: f.w, h: f.h, at: store(Buffer.from(body)), rows: put(starts) });
    }
    if (o.live) for (const m of o.models) {
      const k = m.skin32, at = [], bytes = [];
      for (const g of k.groups) { at.push(bytes.length); for (const r of g) { bytes.push(r.x, r.y, r.z, r.v.length); for (const [c, way] of r.v) bytes.push(o.glow.has(c) ? GLOW_FIRST + glow.indexOf(c) : index(c), way); } }
      at.push(bytes.length); const body = put(Buffer.from(bytes), 1); skins.push({ w: k.w, h: k.h, n: k.n, at: at.map(v => v + body) });
    }
    cost.push([o.name + (o.live ? " (live)" : ` (${o.pics.length} pictures)`), size - before]);
    const d = i * 24, s = o.solid, round = typeof s === "number", l = o.light || {}, m = o.models[0];
    defs.writeUInt32LE(o.first, d); defs.writeUInt8(o.headings, d + 4); defs.writeUInt8(o.frames, d + 5); defs.writeUInt8(o.paints, d + 6); defs.writeUInt8(o.fps, d + 7);
    defs.writeUInt8((o.live ? 1 : 0) | ((o.spec.seeThrough !== undefined ? o.spec.seeThrough : o.top > 44) ? 2 : 0), d + 8); defs.writeUInt8(Math.min(255, o.top), d + 9); defs.writeUInt8(s ? (round ? 1 : 2) : 0, d + 10);
    defs.writeUInt8(s ? (round ? Math.round(s) : s[0]) : 0, d + 11); defs.writeUInt8(s && !round ? s[1] : 0, d + 12);
    defs.writeUInt8(l.radius || 0, d + 13); defs.writeUInt8(l.strength || (l.radius ? 200 : 0), d + 14); defs.writeUInt8(l.z || 0, d + 15);
    defs.writeUInt16LE(o.live ? Math.ceil(Math.hypot(m.w, m.h) / 2 + m.n) : Math.max(0, ...o.pics.map(f => Math.max(-f.x, f.x + f.w, -f.y, f.y + f.h))), d + 16);
    defs.writeUInt8(o.spec.sway || 0, d + 18); defs.writeUInt8(o.spec.shadow === false ? 1 : 0, d + 19);
  });
  const atDefs = put(defs), frames = Buffer.alloc(pictures.length * 16), skinned = Buffer.alloc(skins.length * 32);
  pictures.forEach((f, i) => { const d = i * 16; frames.writeInt16LE(f.x, d); frames.writeInt16LE(f.y, d + 2); frames.writeUInt16LE(f.w, d + 4); frames.writeUInt16LE(f.h, d + 6); frames.writeUInt32LE(f.at, d + 8); frames.writeUInt32LE(f.rows, d + 12); });
  skins.forEach((k, i) => { const d = i * 32; k.at.forEach((v, j) => skinned.writeUInt32LE(v, d + j * 4)); skinned.writeUInt8(k.w, d + 24); skinned.writeUInt8(k.h, d + 25); skinned.writeUInt8(k.n, d + 26); });
  const atFrames = put(frames), atSkins = put(skinned);

  const names = [...new Set(levels.flatMap(l => l.marks.map(m => m.mark)))].sort(), LH = 64;
  const heads = Buffer.alloc(levels.length * LH), objectBytes = size;
  levels.forEach((l, i) => {
    const order = l.things.sort((a, b) => a.n - b.n), th = Buffer.alloc(order.length * 8), tp = Buffer.alloc(order.length * 2), cells = Buffer.alloc((l.w * l.h + 1) * 2), g = l.land; let k = 0;
    for (let n = 0; n <= l.w * l.h; n++) { while (k < order.length && order[k].n < n) k++; cells.writeUInt16LE(k, n * 2); }
    order.forEach((t, j) => { th.writeInt16LE(t.x, j * 8); th.writeInt16LE(t.y, j * 8 + 2); th.writeUInt8(t.id, j * 8 + 4); th.writeUInt8(t.paint, j * 8 + 5); th.writeUInt8(t.turn, j * 8 + 6); th.writeUInt8(t.alt, j * 8 + 7); tp.writeUInt16LE(objects[t.id].live ? 65535 : objects[t.id].first + t.pic, j * 2); });
    const mk = Buffer.alloc(l.marks.length * 8);
    l.marks.forEach((m, j) => { mk.writeInt16LE(m.x, j * 8); mk.writeInt16LE(m.y, j * 8 + 2); mk.writeUInt16LE(m.turn, j * 8 + 4); mk.writeUInt16LE(names.indexOf(m.mark), j * 8 + 6); });
    const map = Buffer.alloc(g.view.length); g.view.forEach((c, j) => map[j] = c >= 0x2000000 ? GLOW_FIRST + glow.indexOf(c - 0x2000000) : c >= 0x1000000 ? c - 0x1000000 : index(c)); g.map = map;
    [l.w, l.h, order.length, l.marks.length, g.W, g.H, g.top, l.plan ? l.plan.length : 0].forEach((v, j) => heads.writeUInt16LE(v, i * LH + j * 2));
    [put(l.chars), put(l.flags), put(cells), put(th), put(tp), put(mk), put(map, 16), put(g.low), put(g.mat), put(g.heights), l.plan ? put(l.plan) : 0, g.left || 0].forEach((at, j) => heads.writeUInt32LE(at, i * LH + 16 + j * 4));
  });
  const atLevels = put(heads), fb = Buffer.alloc(font.length * 32);
  font.forEach((g, i) => { fb.writeUInt16LE(g.cp, i * 32); fb.writeUInt8(g.adv, i * 32 + 2); g.rows.forEach((r, y) => fb.writeUInt16LE(r, i * 32 + 4 + y * 2)); });
  const atFont = put(fb); put(Buffer.alloc(0));

  const pack = Buffer.concat(parts);
  pack.write("SUPK", 0); pack.writeUInt32LE(VERSION, 4); pack.writeUInt32LE(pack.length, 8);
  [objects.length, pictures.length, skins.length, levels.length, font.length, rampEnd].forEach((n, i) => pack.writeUInt32LE(n, 12 + i * 4));
  [atPal, atDim, atRemap, atWays, atDefs, atFrames, atSkins, atLevels, atFont].forEach((n, i) => pack.writeUInt32LE(n, 36 + i * 4));
  pack.writeUInt32LE(Math.round(squash * 65536), 72); pack.writeUInt32LE(Math.round(rise * 65536), 76); pack.writeUInt32LE(Math.round(65536 / squash), 80);

  fs.mkdirSync(out, { recursive: true });
  const kb = n => (n / 1024).toFixed(0) + " KB", sheet = args.includes("--sheet");
  if (sheet) {
    console.log(cost.sort((a, b) => b[1] - a[1]).map(([n, b]) => `  ${n} ${kb(b)}`).join("\n"));
    const cell = 200, W = cell * 8, H = cell * objects.length, img = Buffer.alloc(W * H * 3, 0x48);
    objects.forEach((o, i) => { for (let k = 0; k < 8; k++) { const f = crop(S.bake(o.models[0], (k / 8 + 0.5) * 2 * Math.PI, { tilt: o.tilt, outline: o.spec.outline })); for (let y = 0; y < f.h; y++) for (let x = 0; x < f.w; x++) {
      const n = y * f.w + x, c = f.c[n] >= 0 ? (o.glow.has(f.c[n]) ? f.c[n] : palette[index(f.c[n])]) : -1, X = k * cell + 100 + f.x + x, Y = i * cell + 150 + f.y + y;
      if (c >= 0 && X >= k * cell && X < (k + 1) * cell && Y >= i * cell && Y < (i + 1) * cell) Buffer.from(rgb(c)).copy(img, (Y * W + X) * 3); } } });
    writePng(path.join(out, "sheet.png"), W, H, img);
    for (const l of levels) { const px = Buffer.alloc(l.land.map.length * 3); l.land.map.forEach((c, i) => { const v = rgb(palette[c]); px[i * 3] = v[0]; px[i * 3 + 1] = v[1]; px[i * 3 + 2] = v[2]; }); writePng(path.join(out, `map-${l.name}.png`), l.land.W, l.land.map.length / l.land.W, px); }
  }
  if (pack.length > MAX_BYTES) fail(`the pack is ${(pack.length / 1048576).toFixed(2)} MB; the limit is ${MAX_BYTES / 1048576}. Use a smaller level, or fewer paints, turns or objects`);
  fs.writeFileSync(path.join(out, "pack.bin"), pack);
  const list = (kind, names) => names.length ? `enum {\n${names.map((n, i) => `    ${kind}_${n} = ${i},`).join("\n")}\n};\n` : "";
  fs.writeFileSync(path.join(out, "pack.h"), `// Written by tools/pack.js. Do not edit.\n#pragma once\n` + list("OBJ", objects.map(o => o.name)) + list("LEVEL", levels.map(l => l.name)) + list("MARK", names) +
    Object.entries(art.colors || {}).map(([n, c]) => `#define COLOR_${n} ${index(hex(c))}\n`).join(""));
  console.log(`${path.basename(game)}: ${kb(pack.length)}, of which objects ${kb(objectBytes)} (${pictures.length} pictures, ${skins.length} live), levels ${levels.map(l => `${l.w} x ${l.h}`).join(", ")}, ${font.length} letters, ${base.length} colours from ${count.size}`);
}
main();
