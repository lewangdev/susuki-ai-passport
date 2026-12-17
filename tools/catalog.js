#!/usr/bin/env node
// Lists every object a game can use, wherever it is kept: ./susuki art [WORD]. Look at one with tools/view.js.
"use strict";
const { artDirs } = require("./stack.js"), path = require("path"), ROOT = path.join(__dirname, ".."), word = process.argv[2] || "";
for (const { dir, json } of artDirs(ROOT)) {
  const seen = json.objects.filter(o => !o.id.includes("@") && (o.id + " " + o.name).toLowerCase().includes(word.toLowerCase()));
  if (!seen.length) continue;
  console.log(`\n${path.relative(ROOT, dir)}   (id, width x depth x height in px, paints, frames)`);
  for (const o of seen) {
    const frames = o.paints[0].frames.length;
    console.log(`  ${o.id.padEnd(18)}${`${o.w} x ${o.h} x ${o.count}`.padEnd(16)}${o.paints.length} paints${frames > 1 ? `, ${frames} frames` : ""}${o.parts && o.parts.length ? "   cannot be used: it has moving parts" : ""}`);
  }
}
console.log("\nThose in assets/ are drawn at half size: give them \"size\": 2. Those in a game's assets/ are used as they are.");
