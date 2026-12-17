#!/usr/bin/env node
// Turns a game's art.json and level files into the one pack the engine reads, and a header with the names in it.
//
//   node tools/pack.js games/NAME [--out build/NAME] [--sheet]
//
// Writes into the out folder:
//   pack.bin   palette, baked objects, ground tiles, levels and the letters the game uses
//   pack.h     OBJ_*, LEVEL_*, MARK_* and COLOR_* for the game's C code
//   sheet.png  with --sheet: every object at eight headings, to look at
//
// The device has no GPU and no FPU, so the turning is done here. Every object is drawn as a stack of slices at each
// of its headings, and stored as a flat picture with a height for every pixel. The engine compares heights, so
// objects still go in front of and behind each other pixel by pixel without sorting.
// docs/art.md describes art.json. Needs only Node (no packages).
"use strict";
const fs = require("fs"), path = require("path"), zlib = require("zlib"), crypto = require("crypto");

const ROOT = path.join(__dirname, "..");
const VERSION = 1, TILE = 32, MAX_BYTES = 5 * 1024 * 1024;
const ART_FIRST = 1, GLOW_FIRST = 208, UI_FIRST = 240;
// The order is SU_INK and so on in engine/include/susuki.h.
const UI = ["#000000", "#10121c", "#2b3044", "#59607a", "#9aa3b8", "#f4f1e6", "#ffcf5c", "#f08a3c",
  "#e2483d", "#ff8fa3", "#7ee081", "#2f8f5b", "#6fd3ff", "#3467c9", "#a86bd8", "#8a5a3b"];

function fail(msg) { console.error("pack: " + msg); process.exit(1); }

const { readPng, writePng } = require("./png.js");

// ---- colour ----------------------------------------------------------------------------------------------------
const hex = s => { const m = /^#([0-9a-f]{6})$/i.exec(s || ""); if (!m) fail("not a colour: " + s); return parseInt(m[1], 16); };
const rgb = c => [c >> 16 & 255, c >> 8 & 255, c & 255];
const join = (r, g, b) => Math.min(255, Math.round(r)) << 16 | Math.min(255, Math.round(g)) << 8 | Math.min(255, Math.round(b));
const scale = (c, k) => join(...rgb(c).map(v => v * k));
const to565 = c => (c >> 19 & 31) << 11 | (c >> 10 & 63) << 5 | (c >> 3 & 31);
const apart = (a, b) => { const p = rgb(a), q = rgb(b); return 3 * (p[0] - q[0]) ** 2 + 5 * (p[1] - q[1]) ** 2 + 2 * (p[2] - q[2]) ** 2; };
const DIM = 0.52;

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
const source = JSON.parse(fs.readFileSync(path.join(ROOT, "assets/objects.json"), "utf8"));
const sheets = new Map();
function slicesOf(dir, name, w, h, count) {
  const file = path.join(dir, name);
  if (sheets.has(file)) return sheets.get(file);
  const png = readPng(file);
  if (png.w !== w * count || png.h !== h) fail(name + ": sheet has the wrong size");
  const slices = [];
  for (let z = 0; z < count; z++) {
    const px = new Int32Array(w * h).fill(-1); let any = false;
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const i = (y * png.w + z * w + x) * 4;
      if (png.px[i + 3]) { px[y * w + x] = png.px[i] << 16 | png.px[i + 1] << 8 | png.px[i + 2]; any = true; }
    }
    slices.push(any ? px : null);
  }
  sheets.set(file, slices);
  return slices;
}

// One pose at one heading: `layers` lowest first. Colours are 24-bit, heights are slices above the ground.
function bake(layers, reach, top, turn, o, squash, rise) {
  const side = Math.ceil(reach) + 2, cast = o.shadow === false ? 0 : 1;
  const left = side + 2, right = side + 2 + Math.ceil(top * 0.45 * cast), up = Math.ceil(side * squash + top * rise) + 2, down = Math.ceil(side * squash + top * 0.16 * cast) + 2;
  const W = left + right, H = up + down, colour = new Int32Array(W * H).fill(-1), height = new Uint8Array(W * H), shade = new Uint8Array(W * H);
  const c0 = Math.cos(turn), s0 = Math.sin(turn);
  for (const l of layers) {
    const c = Math.cos(turn + l.rot), s = Math.sin(turn + l.rot), r = Math.ceil(Math.hypot(l.w, l.h) / 2) + 1;
    const bend = Math.round((o.lean || 0) * (l.z / Math.max(1, top)) ** 1.5);
    const cx = left + Math.round(l.px * c0 - l.py * s0) + bend, cy = up + Math.round((l.px * s0 + l.py * c0) * squash);
    const put = (ox, oy, shadow) => {
      const ry = Math.ceil(r * squash);
      for (let y = Math.max(0, oy - ry); y < Math.min(H, oy + ry); y++) for (let x = Math.max(0, ox - r); x < Math.min(W, ox + r); x++) {
        const ex = x + 0.5 - ox, ey = (y + 0.5 - oy) / squash;
        const ix = Math.floor(ex * c + ey * s) + (l.w >> 1), iy = Math.floor(-ex * s + ey * c) + (l.h >> 1);
        if (ix < 0 || iy < 0 || ix >= l.w || iy >= l.h) continue;
        const v = l.px_[iy * l.w + ix];
        if (v < 0) continue;
        if (shadow) shade[y * W + x] = 1; else { colour[y * W + x] = v; height[y * W + x] = Math.min(250, l.z); }
      }
    };
    put(cx, cy - Math.round(l.z * rise), false);
    if (cast) put(cx + Math.round(l.z * 0.45), cy + Math.round(l.z * 0.16), true);
  }
  // Lit top edges and a dark outline, as Susuki's light pass drew them, but only once and here.
  const out = colour.slice(), z = height.slice();
  for (let y = 1; y < H - 1; y++) for (let x = 1; x < W - 1; x++) {
    const i = y * W + x;
    if (colour[i] >= 0) {
      if (!o.glow.has(colour[i]) && o.outline !== false && (colour[i - W] < 0 || height[i - W] + 3 < height[i])) out[i] = scale(colour[i], 1.16);
    } else if (o.outline !== false) {
      let low = 255, from = -1;
      for (const n of [i - 1, i + 1, i - W, i + W]) if (colour[n] >= 0 && height[n] < low) { low = height[n]; from = colour[n]; }
      if (from >= 0) { out[i] = scale(from, 0.3); z[i] = low; }
    }
  }
  let x0 = W, y0 = H, x1 = 0, y1 = 0;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const i = y * W + x;
    if (out[i] >= 0) shade[i] = 0;
    if (out[i] >= 0 || shade[i]) { x0 = Math.min(x0, x); x1 = Math.max(x1, x + 1); y0 = Math.min(y0, y); y1 = Math.max(y1, y + 1); }
  }
  if (x1 === 0) return { x: 0, y: 0, w: 0, h: 0, c: [], z: [], s: [] };
  const w = x1 - x0, h = y1 - y0, f = { x: x0 - left, y: y0 - up, w, h, c: new Int32Array(w * h), z: new Uint8Array(w * h), s: new Uint8Array(w * h) };
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const i = (y + y0) * W + x + x0, k = y * w + x; f.c[k] = out[i]; f.z[k] = z[i]; f.s[k] = shade[i]; }
  return f;
}

function loadObject(name, spec, dirs, art) {
  let def, dir;
  for (const d of dirs) { def = d.json.objects.find(o => o.id === spec.id); if (def) { dir = d.dir; break; } }
  if (!def) fail(`${name}: no object "${spec.id}" in objects.json`);
  const headings = spec.headings || 64, paints = spec.paints || [0];
  if (headings > 64 || headings & (headings - 1)) fail(name + ": headings must be 1, 2, 4 ... 64");
  const swaying = spec.sway || 0, glow = new Set();
  const frames = [], animated = Math.max(...def.paints[paints[0]].frames.map((_, i) => i + 1), ...def.parts.map(p => p.turn ? 8 : 1));
  const poses = swaying ? 3 : spec.frames || animated;
  if (swaying && animated > 1) fail(name + ": an animated object cannot sway as well");
  let top = def.count, reach = Math.hypot(def.w, def.h) / 2;
  for (const p of def.parts) { top = Math.max(top, p.z + p.count); reach = Math.max(reach, Math.hypot(p.at[0] - def.w / 2, p.at[1] - def.h / 2) + Math.hypot(p.w, p.h) / 2); }
  for (const n of paints) {
    const paint = def.paints[n];
    if (!paint) fail(`${name}: "${spec.id}" has no paint ${n}`);
    for (const e of paint.emissive) glow.add(join(...e));
    for (let f = 0; f < poses; f++) {
      const t = def.loop ? def.loop * f / poses : 0, layers = [];
      slicesOf(dir, paint.frames[f % paint.frames.length], def.w, def.h, def.count).forEach((px_, z) => px_ && layers.push({ px_, w: def.w, h: def.h, z, px: 0, py: 0, rot: 0 }));
      def.parts.forEach((p, i) => {
        const at = v => v ? v[Math.min(v.length - 1, Math.floor(t * def.rate))] : 0;
        slicesOf(dir, paint.parts[i][f % paint.parts[i].length], p.w, p.h, p.count).forEach((px_, z) => px_ && layers.push({ px_, w: p.w, h: p.h, z: z + p.z + Math.round(at(p.lift)),
          px: p.at[0] - def.w / 2 + at(p.moveX), py: p.at[1] - def.h / 2 + at(p.moveY), rot: at(p.turn) }));
      });
      layers.sort((a, b) => a.z - b.z);
      const o = { outline: spec.outline, shadow: spec.shadow, glow, lean: swaying ? (f - 1) * swaying : 0 };
      // The art faces down its sheet; heading 0 is up the screen.
      for (let h = 0; h < headings; h++) frames.push(bake(layers, reach, top, (h / headings + 0.5 + (spec.front || 0) / 360) * 2 * Math.PI, o, art.squash, art.rise));
    }
  }
  let solid = spec.solid !== undefined ? spec.solid : def.solid;
  if (solid === true) {
    const base = slicesOf(dir, def.paints[0].frames[0], def.w, def.h, def.count).find(s => s); let a = 0, b = 0;
    base.forEach((v, i) => { if (v >= 0) { a = Math.max(a, Math.abs(i % def.w - def.w / 2 + 0.5)); b = Math.max(b, Math.abs((i / def.w | 0) - def.h / 2 + 0.5)); } });
    solid = [Math.ceil(a), Math.ceil(b)];
  }
  return { name, headings, poses, paints: paints.length, fps: swaying ? 0 : Math.round(def.fps), sway: !!swaying, top, solid, light: spec.light, frames, glow, see: spec.seeThrough !== undefined ? spec.seeThrough : top > 24 };
}

// ---- ground ----------------------------------------------------------------------------------------------------
const hash = (x, y, s) => { let h = Math.imul(x, 374761393) + Math.imul(y, 668265263) + Math.imul(s, 1274126177) | 0; h = Math.imul(h ^ h >>> 13, 1274126177); return ((h ^ h >>> 16) >>> 0) / 4294967296; };
// Smooth noise that repeats every 64 px, so a 2 x 2 block of tiles has no seams.
function noise(x, y, cell, seed) {
  const n = 64 / cell, gx = x / cell, gy = y / cell, x0 = Math.floor(gx), y0 = Math.floor(gy), k = v => v * v * (3 - 2 * v), m = v => (v % n + n) % n;
  const fx = k(gx - x0), fy = k(gy - y0), at = (i, j) => hash(m(x0 + i), m(y0 + j), seed);
  return (at(0, 0) * (1 - fx) + at(1, 0) * fx) * (1 - fy) + (at(0, 1) * (1 - fx) + at(1, 1) * fx) * fy;
}
function groundColour(spec, x, y, seed) {
  const list = spec.colors, grain = spec.grain === undefined ? 0.35 : spec.grain, big = spec.patch || 16;
  let v = noise(x, y, big, seed) * 0.7 + noise(x, y, 4, seed + 1) * 0.3;
  v += (hash((x % 64 + 64) % 64, (y % 64 + 64) % 64, seed + 2) - 0.5) * grain;
  return hex(list[Math.max(0, Math.min(list.length - 1, Math.floor(((v - 0.5) * 1.5 + 0.5) * list.length)))]);
}

function buildLevel(name, file, art, objects, tex) {
  const rows = fs.readFileSync(file, "utf8").replace(/\r/g, "").split("\n").filter(l => l.length && !l.startsWith("//"));
  const w = Math.max(...rows.map(r => r.length)), h = rows.length, legend = art.legend || {};
  if (w > 128 || h > 128) fail(`${name}: ${w} x ${h} cells; a level may be 128 x 128`);
  const cell = (x, y) => {
    const ch = (y >= 0 && y < h && rows[y][x]) || art.outside || " ";
    if (!legend[ch]) fail(`${name}: "${ch}" at column ${x + 1}, row ${y + 1} is not in art.json's legend`);
    return legend[ch];
  };
  const spec = (x, y) => { const t = art.tiles[cell(x, y).tile]; if (!t) fail(`${name}: no tile "${cell(x, y).tile}"`); return t; };
  const same = (x, y, t) => { const n = cell(x, y).tile; return n === t || (art.tiles[n].group && art.tiles[n].group === art.tiles[t].group); };
  const tiles = Buffer.alloc(w * h), chars = Buffer.alloc(w * h), flags = Buffer.alloc(w * h), things = [], marks = [];
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const here = cell(x, y), t = here.tile, s = spec(x, y), n = y * w + x;
    chars[n] = (rows[y][x] || art.outside || " ").charCodeAt(0);
    flags[n] = s.solid ? 1 : 0;
    const seed = 7 * Object.keys(art.tiles).indexOf(t) + 11, near = [];
    if (s.edge) for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) if ((i || j) && !same(x + i, y + j, t)) near.push([i, j]);
    // A road two cells wide gets a broken line down its middle.
    let lane = 0;
    if (s.lane) {
      const r = (i, j) => same(x + i, y + j, t);
      const tall = r(0, -1) && r(0, 1), wide = r(-1, 0) && r(1, 0);
      if (tall && !r(-1, 0) && r(1, 0) && !r(2, 0)) lane = 1; else if (tall && !r(1, 0) && r(-1, 0) && !r(-2, 0)) lane = 2;
      else if (wide && !r(0, -1) && r(0, 1) && !r(0, 2)) lane = 3; else if (wide && !r(0, 1) && r(0, -1) && !r(0, -2)) lane = 4;
    }
    const key = [t, x & 1, y & 1, near.join(";"), lane].join("|");
    if (!tex.ids.has(key)) {
      const px = new Int32Array(TILE * TILE), e = s.edge;
      for (let v = 0; v < TILE; v++) for (let u = 0; u < TILE; u++) {
        const wx = (x & 1) * TILE + u, wy = (y & 1) * TILE + v;
        let c = groundColour(s, wx, wy, seed);
        if (near.length) {
          let d = 99;
          for (const [i, j] of near) d = Math.min(d, Math.hypot(i < 0 ? u + 0.5 : i > 0 ? TILE - u - 0.5 : 0, j < 0 ? v + 0.5 : j > 0 ? TILE - v - 0.5 : 0));
          d += (noise(wx, wy, 8, 5) - 0.5) * (e.wobble || 0);
          if (d < e.width) c = e.into ? groundColour(art.tiles[e.into], wx, wy, 7 * Object.keys(art.tiles).indexOf(e.into) + 11) : hex(e.color);
          else if (e.line && d < e.width + 1) c = hex(e.line);
        }
        const along = lane < 3 ? v : u, across = [99, TILE - 1 - u, u, TILE - 1 - v, v][lane];
        if (lane && across < 1 && along >= 8 && along < 24) c = hex(s.lane);
        px[v * TILE + u] = c;
      }
      if (tex.list.length === 255) fail("more than 255 different ground tiles");
      tex.ids.set(key, tex.list.length); tex.list.push(px);
    }
    tiles[n] = tex.ids.get(key);
    const add = (o, i, dx, dy, pick) => {
      const id = objects.findIndex(k => k.name === o.object);
      if (id < 0) fail(`${name}: no object "${o.object}"`);
      const r = k => hash(x * 31 + i, y * 17 + k, 91), any = v => v === undefined || v === "any";
      things.push({ n, x: Math.round((x + dx) * TILE), y: Math.round((y + dy) * TILE), id, paint: any(o.paint) && (pick || o.paint === "any") ? Math.floor(r(1) * objects[id].paints) : o.paint || 0,
        turn: o.heading === "any" || (pick && o.heading === undefined) ? Math.floor(r(2) * 256) : Math.round((o.heading === undefined ? 180 : o.heading) / 360 * 256) & 255 });
    };
    if (here.object) add(here, 0, 0.5 + (here.dx || 0), 0.5 + (here.dy || 0), false);
    if (here.mark) marks.push({ mark: here.mark, x: x * TILE + TILE / 2, y: y * TILE + TILE / 2, turn: Math.round((here.heading || 0) / 360 * 65536) & 65535 });
    (s.scatter || []).forEach((o, k) => {
      const want = o.perTile + hash(x, y, 300 + k), clear = near.length ? 0.3 : 0.04;
      if (!here.object && !here.mark) for (let i = 0; i < Math.floor(want); i++) add(o, i + 10 * k + 1, clear + hash(x, y, 400 + i + 20 * k) * (1 - 2 * clear), clear + hash(x, y, 500 + i + 20 * k) * (1 - 2 * clear), true);
    });
  }
  // The ground goes on outside the map.
  const far = legend[art.outside || " "] || fail(`${name}: "outside" is not in the legend`), key = "outside|" + far.tile;
  if (!tex.ids.has(key)) { const px = new Int32Array(TILE * TILE); for (let v = 0; v < TILE; v++) for (let u = 0; u < TILE; u++) px[v * TILE + u] = groundColour(art.tiles[far.tile], u, v, 7 * Object.keys(art.tiles).indexOf(far.tile) + 11); tex.ids.set(key, tex.list.length); tex.list.push(px); }
  if (things.length > 4096) fail(`${name}: ${things.length} objects; a level may have 4096`);
  return { name, w, h, outside: tex.ids.get(key), tiles, chars, flags, things, marks };
}

// ---- letters ---------------------------------------------------------------------------------------------------
function lettersOf(dir) {
  const set = new Set();
  for (let c = 32; c < 127; c++) set.add(c);
  const read = d => fs.readdirSync(d, { withFileTypes: true }).forEach(e => {
    if (e.isDirectory()) read(path.join(d, e.name));
    else if (/\.[ch]$/.test(e.name)) {
      const text = fs.readFileSync(path.join(d, e.name), "utf8").replace(/\/\*[^]*?\*\/|\/\/[^\n]*/g, "");
      for (const ch of text) if (ch.codePointAt(0) > 126) set.add(ch.codePointAt(0));
    }
  });
  read(dir);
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
  const tilt = (art.tilt || 38) * Math.PI / 180;
  art.squash = Math.sin(tilt); art.rise = Math.cos(tilt);
  const dirs = [{ dir: path.join(ROOT, "assets"), json: source }];
  if (fs.existsSync(path.join(game, "assets/objects.json"))) dirs.unshift({ dir: path.join(game, "assets"), json: JSON.parse(fs.readFileSync(path.join(game, "assets/objects.json"), "utf8")) });

  const objects = Object.entries(art.objects || {}).map(([n, s]) => loadObject(n, s, dirs, art));
  const tex = { ids: new Map(), list: [] };
  const levels = Object.entries(art.levels || {}).map(([n, f]) => buildLevel(n, path.join(game, f), art, objects, tex));
  const font = makeFont(lettersOf(game));

  const count = new Map(), glow = [], pinned = [];
  for (const o of objects) { for (const g of o.glow) if (!glow.includes(g)) glow.push(g); }
  if (glow.length > UI_FIRST - GLOW_FIRST) fail(`${glow.length} glowing colours; the palette has room for ${UI_FIRST - GLOW_FIRST}`);
  for (const o of objects) for (const f of o.frames) for (const c of f.c) if (c >= 0 && !o.glow.has(c)) count.set(c, (count.get(c) || 0) + 1);
  for (const px of tex.list) for (const c of px) pinned.push(c, scale(c, DIM));
  for (const c of Object.values(art.colors || {})) pinned.push(hex(c));
  const base = makePalette(count, pinned, GLOW_FIRST - ART_FIRST), palette = new Array(256).fill(0);
  base.forEach((c, i) => palette[ART_FIRST + i] = c); glow.forEach((c, i) => palette[GLOW_FIRST + i] = c); UI.forEach((c, i) => palette[UI_FIRST + i] = hex(c));
  const memo = new Map();
  const index = c => { if (!memo.has(c)) { let b = 0, d = Infinity; base.forEach((p, i) => { const q = apart(p, c); if (q < d) { d = q; b = i; } }); memo.set(c, ART_FIRST + b); } return memo.get(c); };
  const dim = Buffer.alloc(256);
  for (let i = 0; i < 256; i++) dim[i] = i >= ART_FIRST && i < ART_FIRST + base.length ? index(scale(palette[i], DIM)) : i >= UI_FIRST ? i : 0;

  const parts = []; let size = 0;
  const put = (b, align = 4) => { const gap = (align - size % align) % align; if (gap) { parts.push(Buffer.alloc(gap)); size += gap; } const at = size; parts.push(b); size += b.length; return at; };
  const HEAD = 72; put(Buffer.alloc(HEAD));
  const pal = Buffer.alloc(512); palette.forEach((c, i) => pal.writeUInt16LE(to565(c), i * 2));
  const atPal = put(pal), atDim = put(dim);

  const defs = Buffer.alloc(objects.length * 24), pictures = [], seen = new Map(); let whole = 0; const cost = [];
  objects.forEach((o, i) => {
    const first = pictures.length, before = size;
    for (const f of o.frames) {
      const body = [], shade = [];
      for (let y = 0; y < f.h; y++) for (const [list, on] of [[body, k => f.c[k] >= 0], [shade, k => f.s[k]]]) {
        const spans = []; let x = 0, last = 0;
        while (x < f.w) {
          while (x < f.w && !on(y * f.w + x)) x++;
          if (x >= f.w) break;
          const from = x; while (x < f.w && on(y * f.w + x) && x - from < 255) x++;
          if (from - last > 255) fail(o.name + " is too wide");
          spans.push(from - last, x - from); last = x;
          if (list === body) { for (let k = from; k < x; k++) { const c = f.c[y * f.w + k], g = glow.indexOf(c); spans.push(o.glow.has(c) ? GLOW_FIRST + g : index(c)); } for (let k = from; k < x; k++) spans.push(f.z[y * f.w + k] + 2); }
        }
        let n = 0; for (let k = 0; k < spans.length;) { n++; k += 2 + (list === body ? 2 * spans[k + 1] : 0); }
        list.push(n, ...spans);
      }
      const both = Buffer.from(body.concat(shade)), id = crypto.createHash("sha1").update(both).digest("hex");
      whole += both.length;
      if (!seen.has(id)) seen.set(id, put(both, 1));
      pictures.push({ x: f.x, y: f.y, w: f.w, h: f.h, at: seen.get(id), shade: seen.get(id) + body.length });
    }
    cost.push([o.name, size - before]);
    const d = i * 24, s = o.solid, round = typeof s === "number", l = o.light || {};
    defs.writeUInt32LE(first, d); defs.writeUInt8(o.headings, d + 4); defs.writeUInt8(o.poses, d + 5); defs.writeUInt8(o.paints, d + 6); defs.writeUInt8(o.fps, d + 7);
    defs.writeUInt8((o.sway ? 1 : 0) | (o.see ? 2 : 0), d + 8); defs.writeUInt8(Math.min(255, o.top), d + 9); defs.writeUInt8(s ? (round ? 1 : 2) : 0, d + 10);
    defs.writeUInt8(s ? (round ? Math.round(s) : s[0]) : 0, d + 11); defs.writeUInt8(s && !round ? s[1] : 0, d + 12);
    defs.writeUInt8(l.radius || 0, d + 13); defs.writeUInt8(l.strength || (l.radius ? 200 : 0), d + 14); defs.writeUInt8(l.z || 0, d + 15);
    defs.writeUInt16LE(Math.max(...o.frames.map(f => Math.max(-f.x, f.x + f.w, -f.y, f.y + f.h))), d + 16);
  });
  const atDefs = put(defs), frames = Buffer.alloc(pictures.length * 16);
  pictures.forEach((f, i) => { const d = i * 16; frames.writeInt16LE(f.x, d); frames.writeInt16LE(f.y, d + 2); frames.writeUInt16LE(f.w, d + 4); frames.writeUInt16LE(f.h, d + 6); frames.writeUInt32LE(f.at, d + 8); frames.writeUInt32LE(f.shade, d + 12); });
  const atFrames = put(frames);
  const atTiles = put(Buffer.concat(tex.list.map(px => Buffer.from(Array.from(px, index)))), 16);

  const names = [...new Set(levels.flatMap(l => l.marks.map(m => m.mark)))].sort();
  const heads = Buffer.alloc(levels.length * 36);
  levels.forEach((l, i) => {
    const order = l.things.sort((a, b) => a.n - b.n), th = Buffer.alloc(order.length * 8), cells = Buffer.alloc((l.w * l.h + 1) * 2); let k = 0;
    for (let n = 0; n <= l.w * l.h; n++) { while (k < order.length && order[k].n < n) k++; cells.writeUInt16LE(k, n * 2); }
    order.forEach((t, j) => { th.writeInt16LE(t.x, j * 8); th.writeInt16LE(t.y, j * 8 + 2); th.writeUInt8(t.id, j * 8 + 4); th.writeUInt8(t.paint, j * 8 + 5); th.writeUInt8(t.turn, j * 8 + 6); });
    const mk = Buffer.alloc(l.marks.length * 8);
    l.marks.forEach((m, j) => { mk.writeInt16LE(m.x, j * 8); mk.writeInt16LE(m.y, j * 8 + 2); mk.writeUInt16LE(m.turn, j * 8 + 4); mk.writeUInt16LE(names.indexOf(m.mark), j * 8 + 6); });
    [put(l.tiles), put(l.chars), put(l.flags), put(cells), put(th), put(mk)].forEach((at, j) => heads.writeUInt32LE(at, i * 36 + 8 + j * 4));
    heads.writeUInt16LE(l.w, i * 36); heads.writeUInt16LE(l.h, i * 36 + 2); heads.writeUInt16LE(order.length, i * 36 + 4); heads.writeUInt16LE(l.marks.length, i * 36 + 6); heads.writeUInt32LE(l.outside, i * 36 + 32);
  });
  const atLevels = put(heads), fb = Buffer.alloc(font.length * 32);
  font.forEach((g, i) => { fb.writeUInt16LE(g.cp, i * 32); fb.writeUInt8(g.adv, i * 32 + 2); g.rows.forEach((r, y) => fb.writeUInt16LE(r, i * 32 + 4 + y * 2)); });
  const atFont = put(fb); put(Buffer.alloc(0));

  const pack = Buffer.concat(parts);
  pack.write("SUPK", 0); pack.writeUInt32LE(VERSION, 4); pack.writeUInt32LE(pack.length, 8);
  [objects.length, pictures.length, tex.list.length, levels.length, font.length].forEach((n, i) => pack.writeUInt32LE(n, 12 + i * 4));
  [atPal, atDim, atDefs, atFrames, atTiles, atLevels, atFont].forEach((n, i) => pack.writeUInt32LE(n, 32 + i * 4));
  pack.writeUInt32LE(Math.round(art.squash * 65536), 60); pack.writeUInt32LE(Math.round(art.rise * 65536), 64); pack.writeUInt32LE(Math.round(65536 / art.squash), 68);
  if (pack.length > MAX_BYTES) fail(`the pack is ${(pack.length / 1048576).toFixed(1)} MB; the limit is 5. Use fewer headings, paints or objects`);

  fs.mkdirSync(out, { recursive: true });
  fs.writeFileSync(path.join(out, "pack.bin"), pack);
  const list = (kind, names) => names.length ? `enum {\n${names.map((n, i) => `    ${kind}_${n} = ${i},`).join("\n")}\n};\n` : "";
  fs.writeFileSync(path.join(out, "pack.h"), `// Written by tools/pack.js. Do not edit.\n#pragma once\n` + list("OBJ", objects.map(o => o.name)) + list("LEVEL", levels.map(l => l.name)) + list("MARK", names) +
    Object.entries(art.colors || {}).map(([n, c]) => `#define COLOR_${n} ${index(hex(c))}\n`).join(""));
  console.log(`${path.basename(game)}: ${(pack.length / 1024).toFixed(0)} KB, ${objects.length} objects (${pictures.length} pictures, ${(whole / 1024).toFixed(0)} KB before sharing), ${tex.list.length} tiles, ${font.length} letters, ${base.length} colours from ${count.size}`);
  if (args.includes("--sheet")) {
    console.log(cost.sort((a, b) => b[1] - a[1]).map(([n, b]) => `  ${n} ${(b / 1024).toFixed(0)} KB`).join("\n"));
    const cell = 96, W = cell * 8, H = cell * objects.length, img = Buffer.alloc(W * H * 3, 0x48);
    objects.forEach((o, i) => { for (let k = 0; k < 8; k++) { const f = o.frames[Math.floor(k * o.headings / 8)]; for (let y = 0; y < f.h; y++) for (let x = 0; x < f.w; x++) {
      const n = y * f.w + x, c = f.c[n] >= 0 ? (o.glow.has(f.c[n]) ? f.c[n] : palette[index(f.c[n])]) : f.s[n] ? 0x252525 : -1, X = k * cell + 40 + f.x + x, Y = i * cell + 72 + f.y + y;
      if (c >= 0 && X >= k * cell && X < (k + 1) * cell && Y >= i * cell && Y < (i + 1) * cell) Buffer.from(rgb(c)).copy(img, (Y * W + X) * 3); } } });
    writePng(path.join(out, "sheet.png"), W, H, img);
  }
}
main();
