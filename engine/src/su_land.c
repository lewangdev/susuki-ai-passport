// The ground: a picture painted by tools/land.js, with grass that the wind goes through and water that glitters.
#include <string.h>
#include "su_internal.h"

enum { PRESSED = 12 };
static struct { int x, y, r, age; } pressed[PRESSED];      // map px, not squashed
static int next_pressed;

void su_press(fx x, fx y, int radius) {
    // Somebody who hardly moved keeps their place in the list.
    const int px = x >> 15, py = y >> 15;
    for (int i = 0; i < PRESSED; i++) if (pressed[i].age && su_abs(pressed[i].x - px) < 9 && su_abs(pressed[i].y - py) < 9) { pressed[i].x = px; pressed[i].y = py; pressed[i].r = radius; pressed[i].age = 40; return; }
    pressed[next_pressed].x = px; pressed[next_pressed].y = py; pressed[next_pressed].r = radius; pressed[next_pressed].age = 40;
    next_pressed = (next_pressed + 1) % PRESSED;
}

void su_land_reset(void) { memset(pressed, 0, sizeof pressed); }

static inline __attribute__((always_inline)) unsigned mixed(unsigned x, unsigned y) { unsigned h = x * 374761393u + y * 668265263u; h = (h ^ h >> 13) * 1274126177u; return h ^ h >> 16; }

// One row of the picture from bytes that begin anywhere: whole words are read and put together, because the chip's memcpy
// goes byte by byte when the two ends do not line up.
static inline __attribute__((always_inline)) void copy_row(uint8_t *to, const uint8_t *from) {
    const unsigned off = (unsigned)((uintptr_t)from & 3) * 8;
    const uint32_t *in = (const uint32_t *)(const void *)(from - off / 8); uint32_t *out = (uint32_t *)(void *)to;
    if (!off) { for (int i = 0; i < SU_PX_W / 4; i += 4, in += 4, out += 4) { uint32_t a = in[0], b = in[1], c = in[2], d = in[3]; out[0] = a; out[1] = b; out[2] = c; out[3] = d; } return; }
    const unsigned up = 32 - off; uint32_t a = *in++;
    for (int i = 0; i < SU_PX_W / 4; i += 2, in += 2, out += 2) { const uint32_t b = in[0], c = in[1]; out[0] = a >> off | b << up; out[1] = b >> off | c << up; a = c; }
}

// Eight rows of the map: colours as they are, heights for 4 x 4 px at a time.
static void SU_HOT ground(su_view v, int y) {
    const int step = su_p.vw >> 2, off = v.x & 3, last = step + (su_p.left >> 2) - (v.x >> 2); int was = -1;
    uint32_t line[SU_PX_W / 4 + 1];
    for (int r = 0; r < 8; r++) {
        copy_row(su_fb[y + r], su_p.map + su_strip_row(v.y + y + r, 1) * su_p.vw + v.x);
        const int at = (v.y + y + r) >> 2;
        if (at == was) { copy_row(su_hb[y + r], su_hb[y + r - 1]); continue; }
        const uint8_t *in = su_p.low + su_strip_row(at, 4) * step + (v.x >> 2); was = at;
        for (int i = 0; i <= SU_PX_W / 4; i++) line[i] = in[i < last ? i : last - 1] * 0x01010101u;
        copy_row(su_hb[y + r], (const uint8_t *)line + off);
    }
}

// One blade: from its root up, bent by `bend`, dark at the root and light at the tip.
static inline __attribute__((always_inline)) void blade(int x, int y, unsigned c, int len, int bend, int light) {      // c: the colour it stands on, counted from the first ramp
    const int base = (int)(c & ~15u) + 1, reach = (bend < 0 ? -bend : bend) * len * len >> 8;
    if (x <= reach || x + reach + 1 >= SU_PX_W) return;                    // at the very edge of the picture there is none
    if (len > y) len = y;
    int z = su_hb[y][x], tone = ((int)(c & 15) - 1) * 16, way = 0, turn = bend;
    if (tone < 0) tone = 0;
    uint8_t *f = &su_fb[y][x], *h = &su_hb[y][x];
    // way is bend * k * k, added up.
    for (int k = 0; k < len; k++, f -= SU_PX_W, h -= SU_PX_W, z++, tone += light, way += turn, turn += 2 * bend) {
        const int o = way >> 8;
        f[o] = (uint8_t)(base + (tone > 255 ? 15 : tone >> 4)); h[o] = (uint8_t)z;
    }
    su_count.blades++;
}

static void SU_HOT grow(su_view v, int y) {
    const int step = su_p.vw >> 3, by0 = (v.y + y) >> 3; const unsigned t = (unsigned)su_wind_tick;
    // The blocks of the map do not start where the rows do: take those whose first row lies here.
    const int by = by0 + ((v.y + y) & 7 ? 1 : 0), top = by * 8 - v.y;
    if (top >= SU_PX_H || by * 8 >= su_p.vh) return;
    const uint8_t *mat = su_p.mat + su_strip_row(by, 8) * step;
    const int wy = (int)(((int64_t)(by * 8 - su_p.top) * su_p.head->unsquash) >> 16);
    int near[PRESSED], count = 0, gust = 0; const unsigned ramps = su_p.head->ramp_end - 1u;
    bool blown = false;
    for (int i = 0; i < PRESSED; i++) if (pressed[i].age && su_abs(wy - pressed[i].y) < pressed[i].r) near[count++] = i;
    for (int bx = v.x >> 3, end = (v.x + SU_PX_W + 7) >> 3; bx < end && bx < step + (su_p.left >> 3); bx++) {
        const int m = mat[bx], left = bx * 8 - v.x;
        if (!(m & 7)) continue;
        unsigned h = mixed((unsigned)bx, (unsigned)by);
        if ((m & 7) == 4) {       // water: short bright lines that come and go, all drifting the same way
            int wave = su_sin14((su_ang)(h * 64 + t * 260)), x = left + (int)((h >> 8) + (t >> 3)) % 8, py = top + (int)(h >> 20) % 8;
            if (wave < 9000 || py >= SU_PX_H) continue;
            const uint8_t *shine = su_remap + (wave > 14500 ? 11 : 9) * 256;
            for (int i = 0, n = 2 + (wave >> 12); i < n; i++) if ((unsigned)(x + i) < SU_PX_W) { uint8_t *p = &su_fb[py][x + i]; *p = shine[*p]; }
            continue;
        }
        // Two long waves of wind cross the land, with a quick tremble on top.
        if (!blown || !(bx & 1)) gust = (su_sin14((su_ang)(t * 300 - (unsigned)(bx * 1900 + by * 1300))) + su_sin14((su_ang)(t * 170 - (unsigned)(bx * 700) + (unsigned)(by * 2300)))) >> 7;      // -256..256. Two blocks share one
        blown = true;
        int bend = 10 + (gust * 5 >> 5) + (su_sin14((su_ang)(h * 16 + t * 900)) >> 11), light = 18 + (gust > 0 ? gust >> 4 : gust >> 5), flat = 0;
        for (int n = 0; n < count; n++) {
            const int i = near[n];
            int dx = bx * 8 + 4 - pressed[i].x, dy = wy - pressed[i].y, r = pressed[i].r;
            if (dx > r || dx < -r) continue;
            int d = dx * dx + dy * dy; if (d >= r * r) continue;
            flat = pressed[i].age > 20 ? 2 : 1; bend += (dx > 0 ? 60 : -60) * pressed[i].age / 40;
        }
        if (m & 128) light -= 8;
        if (light < 0) light = 0;
        for (int i = 0, n = (m & 3) + 2; i < n; i++, h = h * 1664525u + 1013904223u) {
            const int x = left + (int)(h >> 13 & 7), py = top + (int)(h >> 19 & 7);
            if ((unsigned)x >= SU_PX_W || (unsigned)py >= SU_PX_H) continue;
            const unsigned c = su_fb[py][x] - 1u;                           // only grass grows grass: not the edge of a path
            if (c < ramps) blade(x, py, c, 3 + (m & 3) + (int)(h >> 24 & 3) - flat * 2, bend + (int)(h >> 27) - 16, light);
        }
    }
}

// from and to count steps of 8 rows. Grass reaches up into rows that are already there, never down into later ones.
bool SU_HOT su_ground_rows(su_view v, int from, int to) {
    if (!from) su_count.blades = 0;
    if (!from) for (int i = 0; i < PRESSED; i++) if (pressed[i].age) pressed[i].age--;
    for (int j = from; j < to; j++) {
        const uint32_t t0 = SU_CLOCK(); ground(v, j * 8); const uint32_t t1 = SU_CLOCK(); su_spent[SU_T_GROUND] += t1 - t0;
        // Blocks begin up to 7 rows further down, so the ones above are grown when all their rows are drawn.
        if (j) grow(v, (j - 1) * 8);
        su_spent[SU_T_GRASS] += SU_CLOCK() - t1;
    }
    if (from < to && to == SU_PX_H / 8) grow(v, SU_PX_H - 8);
    return true;
}
