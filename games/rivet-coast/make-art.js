// Writes art.json: eight levels share most of it, and JSON has no way to say so.   node games/rivet-coast/make-art.js
"use strict";
const fs = require("fs"), path = require("path");
const live = (id, o) => ({ id, live: true, ...o }), still = (id, o) => ({ id, turns: 1, solid: 0, ...o }), lamp = (radius, strength, z) => ({ light: { radius, strength, z } });
const objects = {
  IDLE: live("keeper-idle", { weight: 6 }), RUN: live("keeper-run", { weight: 6 }), JUMP: live("keeper-jump", { weight: 4 }), PRONE: live("keeper-prone", { weight: 4 }), HURT: live("keeper-hurt"), DIE: live("keeper-die"),
  CRAB: live("crab", { weight: 3 }), GUNNER: live("gunner", { weight: 3 }), DRONE: live("drone", { weight: 3 }), ROLLER: live("roller", { weight: 3 }), TURRET: live("turret", { paints: [0, 1, 2], weight: 3 }), BEAMER: live("beamer", { paints: [0, 1], weight: 3 }),
  TOOLBOX: live("toolbox", { paints: [0, 1, 2, 3, 4, 5], weight: 3 }), BOOTS: live("boots"), CAN: live("heart-can"), RIVET: live("rivet", { paints: [0, 1, 2], shadow: false }), SHELL: live("shell", { paints: [0, 1], shadow: false }), BOMB: live("bomb"),
  GATE: live("gate", { paints: [0, 1] }), WAVE: live("wave", { shadow: false }),
  CRANE: live("boss-crane", { paints: [0, 1] }), CLAW: live("boss-crane-claw"), PROW: live("boss-prow", { paints: [0, 1] }), ANCHOR: live("boss-prow-anchor"), SPIDER: live("boss-spider", { paints: [0, 1] }), LOCO: live("boss-loco", { paints: [0, 1] }), CART: live("boss-loco-cart"),
  COIL: live("boss-coil", { paints: [0, 1] }), NODE: live("boss-coil-node", { paints: [0, 1] }), EEL: live("boss-eel", { paints: [0, 1] }), LINK: live("boss-eel-link"), STAMPER: live("boss-stamper", { paints: [0, 1] }), FIST: live("boss-stamper-fist"), FURNACE: live("boss-furnace", { paints: [0, 1, 2] }), LADLE: live("boss-furnace-ladle"),
  TRAM: live("rail-tram"), JET: live("jet", { paints: [0, 1] }), FLAME: live("flame", { shadow: false }), SPARK: live("spark", { shadow: false }), STEAM: live("steam", { shadow: false }), STAMP: live("stamp"),
};
const FACE = 160;                                                            // the way machines and bosses face: TURNED in rivet.h
// From which sides each of them is ever seen: the rest is not stored (docs/art.md, "faces").
for (const n of "CLAW PROW ANCHOR SPIDER LOCO CART COIL NODE EEL LINK STAMPER FIST FURNACE LADLE CRANE TRAM JET FLAME SPARK STEAM STAMP GATE WAVE ROLLER BEAMER BOMB".split(" ")) objects[n].faces = [FACE - 12, FACE + 12];
for (const n of ["RUN", "JUMP", "PRONE", "HURT", "DIE"]) objects[n].faces = [-45, 45];
for (const n of ["CRAB", "GUNNER", "DRONE"]) objects[n].faces = [110, 250];
const D15 = 165, scene = {};
const add = (name, id, o) => { objects[name] = still(id, o); return name; };
// For each level: its letters. A to E stand on the left and turn to the way, a to e are the same things on the right.
const set = (ground, list) => { const out = {}; list.forEach(([letter, name, id, o, dx]) => { add(name, id, o); out[letter] = { tile: ground, object: name, heading: o && o.heading || D15, dx: dx || 0 }; out[letter.toLowerCase() === letter ? letter.toUpperCase() : letter.toLowerCase()] = { tile: ground, object: name, heading: o && o.heading || D15, dx: -(dx || 0) }; }); for (const k in objects) delete objects[k].heading; return out; };
const road = (name, more) => ({ "=": { tile: name }, "Z": { tile: name, mark: "BOSS" }, "j": { tile: name, mark: "JET" }, "k": { tile: name, mark: "STAMP" }, ...more });
const levels = {
  DOCKS: { file: "levels/docks.txt", base: "SEA", legend: { ...road("PLANKS"), "~": { tile: "SEA" }, ",": { tile: "QUAY" },
    ...set("QUAY", [["A", "SHACK", "dock-shack", lamp(40, 170, 30), 0.4], ["B", "MAST", "dock-mast", {}, 0.4], ["C", "CRATES", "dock-crates", {}, 0.4], ["D", "NETS", "dock-nets", {}, 0.4], ["E", "POST", "dock-post", {}, 0.4]]), "p": { tile: "QUAY", object: "POST" }, "P": { tile: "QUAY", object: "POST" } } },
  YARD: { file: "levels/yard.txt", base: "GRAVEL", legend: { ...road("DECK"), "-": { tile: "DECK_LINE" }, "~": { tile: "DRYDOCK" }, ",": { tile: "GRAVEL" }, "<": { tile: "BELT_L" }, ">": { tile: "BELT_R" },
    ...set("GRAVEL", [["A", "RIBS", "yard-ribs", {}, 0.4], ["B", "SCREW", "yard-screw", {}, 0.4], ["C", "SHEETS", "yard-plates", {}, 0.4], ["D", "DRUMS", "yard-drums", {}, 0.4], ["E", "WORKLAMP", "yard-lamp", lamp(60, 210, 60), 0.4]]) } },
  CANYON: { file: "levels/canyon.txt", base: "ABYSS", legend: { ...road("PLANKS"), "~": { tile: "ABYSS" }, ",": { tile: "REDROCK" },
    ...set("REDROCK", [["A", "WINCH", "canyon-winch", {}, 0.4], ["B", "PYLON", "canyon-pylon", {}, 0.4], ["C", "PILLAR", "canyon-rock", {}, 0.4], ["D", "STONE", "canyon-stone", {}, 0.4], ["E", "FLAGPOST", "canyon-post", {}, 0.4]]) } },
  RAIL: { file: "levels/rail.txt", base: "CINDER", legend: { ...road("CINDER"), "~": { tile: "DRYDOCK" }, ",": { tile: "DRYGRASS" }, "t": { tile: "TRACK" }, "T": { tile: "TRACK", mark: "TRAM" },
    ...set("DRYGRASS", [["A", "WAGON", "rail-boxcar", {}, 0.4], ["B", "TANK", "rail-tower", {}, 0.4], ["C", "SIGNAL", "rail-signal", lamp(26, 160, 60), 0.4], ["D", "SLEEPERS", "rail-sleepers", {}, 0.4]]), "E": { tile: "DRYGRASS", object: "WORKLAMP", heading: D15, dx: 14 }, "e": { tile: "DRYGRASS", object: "WORKLAMP", heading: D15, dx: -14 } } },
  SNOW: { file: "levels/snow.txt", base: "SNOW", legend: { ...road("ICE"), "-": { tile: "ICE" }, "~": { tile: "CREVASSE" }, ",": { tile: "SNOW" },
    ...set("SNOW", [["A", "HUT", "snow-hut", lamp(44, 180, 24), 0.4], ["B", "FINS", "snow-transformer", {}, 0.4], ["C", "FIR", "snow-pine", {}, 0.4], ["D", "ICICLES", "snow-ice", {}, 0.4], ["E", "POWERPOLE", "snow-pole", {}, 0.4]]) } },
  TUNNEL: { file: "levels/tunnel.txt", base: "WALLTOP", legend: { ...road("BRICK"), "~": { tile: "CHANNEL" }, ",": { tile: "WALLTOP" }, "<": { tile: "SHALLOW" }, ">": { tile: "SHALLOW" },
    ...set("WALLTOP", [["A", "BEND", "pipe-bend", {}, 0.4], ["B", "BUTTRESS", "pipe-buttress", lamp(60, 200, 40), 0.4], ["C", "VALVE", "pipe-valve", {}, 0.4], ["D", "GRATE", "pipe-grate", lamp(34, 170, 10), 0.4], ["E", "CAGELAMP", "pipe-lamp", lamp(78, 225, 46), 0.4]]) } },
  GEAR: { file: "levels/gear.txt", base: "CONCRETE", legend: { ...road("SHOP"), "~": { tile: "SHAFT" }, ",": { tile: "CONCRETE" }, "<": { tile: "BELT_L" }, ">": { tile: "BELT_R" },
    ...set("CONCRETE", [["A", "BIGGEAR", "gear-wheel", {}, 0.4], ["B", "PRESS", "gear-press", {}, 0.4], ["C", "DESK", "gear-desk", lamp(30, 160, 30), 0.4], ["D", "BIN", "gear-bin", {}, 0.4], ["E", "DUCT", "gear-duct", {}, 0.4]]) } },
  MELT: { file: "levels/melt.txt", base: "LAVA", legend: { ...road("BASALT"), "~": { tile: "LAVA" }, ",": { tile: "SLAG" }, "<": { tile: "BELT_L" }, ">": { tile: "BELT_R" },
    ...set("SLAG", [["A", "CRUCIBLE", "melt-crucible", lamp(64, 220, 40), 0.4], ["B", "STACK", "melt-stack", lamp(50, 200, 80), 0.4], ["C", "EMBERS", "melt-slag", lamp(34, 180, 10), 0.4], ["D", "INGOTS", "melt-ingots", lamp(34, 180, 16), 0.4], ["E", "CHAIN", "melt-chain", {}, 0.4]]) } },
};
const tiles = {
  SEA: { style: "water", base: true, colors: ["#1b4f74", "#57aab4"], wobble: 3, round: 6 },
  ABYSS: { style: "earth", colors: ["#2c2036", "#352640", "#271c30"] }, DRYDOCK: { style: "earth", layer: 3, round: 4, colors: ["#1c232d", "#212a35", "#181e27"] }, CREVASSE: { style: "earth", layer: 3, round: 8, wobble: 4, colors: ["#1b3c63", "#234a75", "#173352"] }, SHAFT: { style: "earth", layer: 3, round: 2, colors: ["#15181e", "#191d25", "#111419"] },
  CHANNEL: { style: "water", layer: 3, colors: ["#16403f", "#3d8a78"], round: 4 }, SHALLOW: { style: "water", layer: 3, colors: ["#2b6f69", "#5fae98"], round: 4 }, LAVA: { style: "lava", colors: ["#3a1d1c", "#4c2420", "#2c1618"], glow: ["#ffb347", "#ff6a2b", "#ff3b30"], round: 8, wobble: 4 },
  GRAVEL: { style: "earth", colors: ["#6f6a62", "#7d776c", "#8a8375", "#615d58"] }, CINDER: { style: "earth", layer: 1, colors: ["#5b5450", "#67605a", "#726a61", "#504a48"], wobble: 5 }, REDROCK: { style: "earth", layer: 1, colors: ["#9c5136", "#ad6240", "#bd7549", "#8a452f"], wobble: 6, round: 12 },
  SNOW: { style: "earth", colors: ["#d3e2ec", "#dfeaf1", "#eaf2f6", "#c5d7e4"] }, SLAG: { style: "earth", layer: 1, colors: ["#3a3034", "#453a3c", "#50433f", "#2f282d"], wobble: 6, round: 12 },
  QUAY: { style: "paving", layer: 1, colors: ["#8a8172", "#99907f", "#7b7367", "#a69c88"], round: 6 }, WALLTOP: { style: "paving", colors: ["#4d5a48", "#586650", "#435042", "#5f6f52"] }, CONCRETE: { style: "plates", colors: ["#595d66", "#62666f"], tread: false },
  PLANKS: { style: "planks", layer: 2, colors: ["#8a6343", "#97704c", "#a67d55", "#7c583c"], round: 2 }, DECK: { style: "plates", layer: 2, colors: ["#5d7080", "#677b8b", "#546676"], rust: "#8c4326", round: 2 }, DECK_LINE: { style: "plates", layer: 2, colors: ["#5d7080", "#677b8b", "#546676"], rust: "#8c4326", stripe: "#e0aa34", round: 2 },
  ICE: { style: "road", layer: 2, colors: ["#8fbcd8", "#9fcbe2", "#b0d8ea", "#82aecb"], round: 10, wobble: 4 }, BRICK: { style: "paving", layer: 2, colors: ["#75685f", "#82736a", "#6a5f58", "#8e7f72"], round: 2 }, SHOP: { style: "plates", layer: 2, colors: ["#7b6a58", "#857462", "#716150"], rust: "#5d4030", round: 2 }, BASALT: { style: "plates", layer: 2, colors: ["#4b4650", "#55505a", "#423d47"], rust: "#8c4326", round: 4 },
  TRACK: { style: "rails", layer: 2, colors: ["#6d665e", "#7d756a", "#5d5751"], round: 1 }, BELT_L: { style: "belt", left: true, layer: 4, colors: ["#3b434e", "#f2b632"], round: 1 }, BELT_R: { style: "belt", layer: 4, colors: ["#3b434e", "#f2b632"], round: 1 },
  DRYGRASS: { style: "grass", layer: 1, long: 1, wobble: 5 },
};
const art = { tilt: 38.6821874535, hill: 12, steep: 4, crop: 16, colors: { SPARK: "#ffd98a", DUST: "#b7a58a", SMOKE: "#5b5f68", SNOWFLAKE: "#eef5fa", WATERY: "#7fc4c4", RUST: "#a8542c" }, ramps: { GREEN: ["#2c3a2e", "#55602f", "#8c8640", "#c8b25c"] }, objects, tiles, levels };
fs.writeFileSync(path.join(__dirname, "art.json"), JSON.stringify(art, null, 1).replace(/\n\s{3,}/g, " ").replace(/\n\s+\}/g, " }") + "\n");
