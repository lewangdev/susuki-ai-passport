#!/usr/bin/env node
// Puts pictures of one size side by side, to look at them at once: node tools/contact.js OUT.png PICTURE ...
"use strict";
const { readPng, writePng } = require("./png.js");
const [out, ...files] = process.argv.slice(2);
if (!files.length) { console.error("usage: node tools/contact.js OUT.png PICTURE ..."); process.exit(2); }
const all = files.map(readPng), cols = Math.min(6, all.length), w = all[0].w + 8, h = all[0].h + 8;
const W = cols * w, H = Math.ceil(all.length / cols) * h, rgb = Buffer.alloc(W * H * 3, 0x46);
all.forEach((p, i) => { for (let y = 0; y < Math.min(p.h, h); y++) for (let x = 0; x < Math.min(p.w, w); x++) p.px.copy(rgb, ((Math.floor(i / cols) * h + y) * W + (i % cols) * w + x) * 3, (y * p.w + x) * 4, (y * p.w + x) * 4 + 3); });
writePng(out, W, H, rgb);
