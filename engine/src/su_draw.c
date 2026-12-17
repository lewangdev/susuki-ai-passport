// The picture: ground first (su_land.c), then what stands on it, then what moves (su_live.c), then lamps. Two planes
// of 240 x 320 bytes hold a palette colour and a height for every pixel. Light is worked out on a grid of 8 x 8 px and
// applied, dithered, while the rows go to the screen.
#include <string.h>
#include "su_internal.h"

enum { GRID_W = SU_PX_W / 8 + 1, GRID_H = SU_PX_H / 8 + 1, BITS = 64, STEPS = SU_PX_H / 8 };

uint8_t su_fb[SU_PX_H][SU_PX_W] __attribute__((aligned(4))), su_hb[SU_PX_H][SU_PX_W] __attribute__((aligned(4)));
su_camera su_cam;
su_view su_v;
su_counts su_count;
bool su_big_endian;
int su_wind_tick;
uint32_t su_spent[SU_T_PARTS];
static uint8_t grid[GRID_H][GRID_W];
static uint16_t lut[16][256];
static su_bit bits[BITS];
static int next_bit, sky = -1, early;                     // early: steps of 8 rows drawn by su_ahead for the view in early_v
static su_view early_v, shown_v;
static bool aimed;                                         // early_v is known
static uint32_t sky_shade, sky_light;

// ---- view --------------------------------------------------------------------------------------------------------
static su_view view_now(void) {
    const int z = su_ground(su_cam.x, su_cam.y) >> 15;
    su_v = (su_view){ 0, 0 };
    int x = su_px(su_cam.x) - su_cam.ax * 2, y = su_py(su_cam.y, z) - su_cam.ay * 2;
    if (su_cam.shake > 0) { unsigned h = su_ticks() * 2654435761u; x += (int)((h >> 20) % (unsigned)(su_cam.shake * 2 + 1)) - su_cam.shake; y += (int)((h >> 8 & 4095) % (unsigned)(su_cam.shake * 2 + 1)) - su_cam.shake; }
    return (su_view){ su_clamp(x, su_p.left, su_p.left + su_p.vw - SU_PX_W), su_clamp(y, 0, su_p.vh - SU_PX_H) };
}

bool su_project(fx x, fx y, int alt, int *sx, int *sy) {
    *sx = su_px(x) >> 1; *sy = su_py(y, (su_ground(x, y) >> 15) + alt * 2) >> 1;
    return *sx > -64 && *sy > -64 && *sx < SU_W + 64 && *sy < SU_H + 64;
}

void su_world_reset(void) {
    su_cam = (su_camera){ .ax = 60, .ay = 92 };
    early = 0; aimed = false;
    memset(bits, 0, sizeof bits);
    su_lit_start(); su_land_reset();
}

void su_sky(int bright, uint32_t shade, uint32_t light) {
    bright = su_clamp(bright, 0, 15);
    if (sky < 0 || shade != sky_shade || light != sky_light) {
        sky_shade = shade; sky_light = light;
        for (int n = 0; n < 16; n++) {
            int r = (int)((shade >> 16 & 255) * (15 - n) + (light >> 16 & 255) * n) / 15, g = (int)((shade >> 8 & 255) * (15 - n) + (light >> 8 & 255) * n) / 15, b = (int)((shade & 255) * (15 - n) + (light & 255) * n) / 15;
            for (int i = 0; i < 256; i++) {
                unsigned c = su_p.palette[i], k = c;
                if (i < SU_GLOW_FIRST) k = ((c >> 11) * r / 255) << 11 | ((c >> 5 & 63) * g / 255) << 5 | (c & 31) * b / 255;
                lut[n][i] = (uint16_t)(su_big_endian ? (k >> 8 | k << 8) : k);
            }
        }
    }
    sky = bright;
}

void SU_HOT su_ahead(int free) {
    if (!su_p.map) return;
    if (!aimed) { const su_view keep = su_v; early_v = view_now(); su_v = keep; aimed = true; }
    const int to = free / 8;
    if (to > early) { su_ground_rows(early_v, early, to); early = to; }
}

// ---- pictures ---------------------------------------------------------------------------------------------------
static struct { int x0, x1, y0, y1; } hole;               // where SU_GHOST lets one see through

static void SU_HOT blit(const su_pic *f, int sx, int sy, int alt, int look, int bend, int tall) {
    int x0 = sx + f->x, y0 = sy + f->y, top = y0 < 0 ? -y0 : 0, end = y0 + f->h > SU_PX_H ? SU_PX_H - y0 : f->h;
    if (x0 >= SU_PX_W + 8 || x0 + f->w <= -8 || top >= end) return;
    su_count.pictures++;
    const uint8_t *p = su_p.base + f->body + ((const uint32_t *)(const void *)(su_p.base + f->rows))[top >> 4];
    for (int r = top & ~15; r < top; r++) for (int n = *p++; n; n--) p += 2 + 2 * p[1];
    unsigned drawn = 0;
    for (int r = top; r < end; r++) {
        uint8_t *fb = su_fb[y0 + r], *hb = su_hb[y0 + r];
        const int up = -f->y - r; int x = x0 + (bend && up > 0 ? bend * up * up >> 16 : 0);
        const bool see = look & SU_GHOST && y0 + r >= hole.y0 && y0 + r < hole.y1;
        for (int n = *p++; n; n--) {
            x += p[0];
            const int len = p[1], from = x < 0 ? -x : 0, to = x + len > SU_PX_W ? SU_PX_W - x : len;
            const uint8_t *c = p + 2, *z = c + len;
            if (see || look & SU_FLASH) {
                for (int i = from; i < to; i++) {
                    if (see && x + i >= hole.x0 && x + i < hole.x1 && ((x + i) & 1 || (y0 + r) & 1)) continue;
                    int k = z[i] + alt;
                    if (k > hb[x + i]) { hb[x + i] = (uint8_t)(k > 255 ? 255 : k); fb[x + i] = look & SU_FLASH ? SU_WHITE : c[i]; }
                }
            } else if (alt + tall < 250) {
                uint8_t *f1 = fb + x + from, *h1 = hb + x + from; const uint8_t *c1 = c + from, *z1 = z + from, *stop = z + to;
                for (; z1 < stop; z1++, c1++, f1++, h1++) { const int k = *z1 + alt; if (k > *h1) { *h1 = (uint8_t)k; *f1 = *c1; } }
            } else {
                for (int i = from; i < to; i++) { int k = z[i] + alt; if (k > hb[x + i]) { hb[x + i] = (uint8_t)(k > 255 ? 255 : k); fb[x + i] = c[i]; } }
            }
            drawn += (unsigned)len;
            x += len; p += 2 + 2 * len;
        }
    }
    su_count.pixels += drawn;
}

static void lamp(const su_def *d, int sx, int sy);

void su_draw_pose(int obj, int paint, const su_pose *p, int frame, int look) {
    const su_def *d = &su_p.defs[obj];
    const int z = su_ground(p->x, p->y) >> 15;
    if (d->flags & 1) {
        if (!(look & SU_STIFF) && p->alt < FX(3)) su_press(p->x, p->y, su_p.skins[d->first].h / 2 + 6);
        const uint32_t t = SU_CLOCK(); su_skin_draw(obj, paint, p, frame, look); su_spent[SU_T_LIVE] += SU_CLOCK() - t;
    } else if (d->headings) {
        paint = paint < 0 || paint >= d->paints ? 0 : paint; frame = frame < 0 ? 0 : frame % d->frames;
        const unsigned turn = ((unsigned)p->heading * d->headings + 32768) / 65536 % d->headings;
        const int up = z + (p->alt >> 15);
        blit(&su_p.pics[d->first + (unsigned)((paint * d->frames + frame) * d->headings) + turn], su_px(p->x), su_py(p->y, up), up, look & ~SU_GHOST, 0, d->top);
    }
    if (d->light_radius) lamp(d, su_px(p->x), su_py(p->y, z));
}

void su_draw(int obj, int paint, fx x, fx y, fx alt, su_ang heading, int frame, int look) {
    su_pose p = { x, y, alt, heading, 0, 0 };
    if (su_p.defs[obj].flags & 1 && alt < FX(2)) su_lie(obj, &p);
    su_draw_pose(obj, paint, &p, frame, look);
}

int su_frame(int obj) {
    const su_def *d = &su_p.defs[obj];
    return d->fps ? (int)(su_ticks() * d->fps / SU_TICK_HZ) % d->frames : 0;
}

void su_clear(int colour) {
    memset(su_fb, colour, sizeof su_fb); memset(su_hb, 0, sizeof su_hb); memset(grid, 240, sizeof grid); early = 0; aimed = false;
    memset(&su_count, 0, offsetof(su_counts, missing_letters));
}

static void bits_draw(void) {
    for (int i = 0; i < BITS; i++) {
        const su_bit *b = &bits[i];
        if (b->life <= 0) continue;
        // A speck has the height it really has and no more: one that is given a start would shine through walls.
        const int z = b->z >> 15, sx = su_px(b->x), sy = su_py(b->y, z), n = b->size + 1;
        for (int j = 0; j < n; j++) for (int k = 0; k < n; k++) {
            int px = sx + k, py = sy + j;
            if (px >= 0 && py >= 0 && px < SU_PX_W && py < SU_PX_H && z >= su_hb[py][px]) { su_fb[py][px] = b->colour; su_hb[py][px] = (uint8_t)(z > 255 ? 255 : z); }
        }
    }
}

void su_world(void) {
    const su_view want = view_now();
    if (early && (want.x != early_v.x || want.y != early_v.y)) early = 0;
    su_count = (su_counts){ .blades = early ? su_count.blades : 0, .missing_letters = su_count.missing_letters };
    su_v = shown_v = want;
    su_ground_rows(want, early, STEPS); early = 0; aimed = false;
    const uint32_t began = SU_CLOCK();
    memset(grid, sky * 16, sizeof grid);
    // Cells that can reach into the picture. Hills and tall things reach up into it from below.
    const int top = (int)(((int64_t)(su_v.y - su_p.top) * su_p.head->unsquash) >> 22), end = (int)(((int64_t)(su_v.y + SU_PX_H + su_p.top + 40) * su_p.head->unsquash) >> 22);
    const int x0 = su_clamp((su_v.x >> 6) - 2, 0, su_p.w), x1 = su_clamp(((su_v.x + SU_PX_W) >> 6) + 3, 0, su_p.w), y0 = su_clamp(top - 2, 0, su_p.h), y1 = su_clamp(end + 2, 0, su_p.h);
    const int cz = su_ground(su_cam.x, su_cam.y) >> 15, hx = su_px(su_cam.x), hy = su_py(su_cam.y, cz);
    hole.x0 = hx - 34; hole.x1 = hx + 34; hole.y0 = hy - 52; hole.y1 = hy + 26;
    for (int cy = y0; cy < y1; cy++) for (int k = su_p.cells[cy * su_p.w + x0], e = su_p.cells[cy * su_p.w + x1]; k < e; k++) {
        const su_thing *t = &su_p.things[k];
        if (su_thing_hidden(k)) continue;
        const su_def *d = &su_p.defs[t->obj];
        const int sx = su_px(su_fx(t->x)), sy = su_py(su_fx(t->y), t->alt), reach = d->reach + 8, far = d->light_radius * 2;
        if (far && sx > -far && sx < SU_PX_W + far && sy > -far && sy < SU_PX_H + far) lamp(d, sx, sy);
        if (sx + reach < 0 || sx - reach >= SU_PX_W || sy + reach < 0 || sy - reach >= SU_PX_H) continue;
        if (su_p.thing_pics[k] == 65535) {
            su_pose p = { su_fx(t->x), su_fx(t->y), 0, (su_ang)(t->turn << 8), 0, 0 }; su_lie(t->obj, &p);
            su_skin_draw(t->obj, t->paint, &p, su_frame(t->obj), SU_NO_SHADOW); continue;
        }
        const su_pic *f = &su_p.pics[su_p.thing_pics[k]];
        // Gusts roll over the map, the same ones that go through the grass.
        int bend = 0;
        if (d->sway) bend = (su_sin14((su_ang)((unsigned)su_wind_tick * 300 - (unsigned)(t->x * 475 + t->y * 209))) + (su_sin14((su_ang)((unsigned)su_wind_tick * 560 + (unsigned)(t->x * 900))) >> 2) + 5000) * d->sway / (d->top * d->top >> 2) ;
        const int look = su_cam.clear && d->flags & 2 && sy > hy && sy + f->y < hy && sx + f->x < hole.x1 && sx + f->x + f->w > hole.x0 ? SU_GHOST : 0;
        blit(f, sx, sy, t->alt, look, bend, d->top);
    }
    bits_draw();
    su_spent[SU_T_THINGS] += SU_CLOCK() - began;
}

// ---- light ------------------------------------------------------------------------------------------------------
static void SU_HOT glow_at(int sx, int sy, int radius, int strength) {        // px
    su_count.lamps++;
    const int tall = (int)((radius * (int64_t)su_p.head->squash) >> 16);
    int x0 = su_clamp((sx - radius + 7) >> 3, 0, GRID_W), x1 = su_clamp((sx + radius + 8) >> 3, 0, GRID_W);
    int y0 = su_clamp((sy - tall + 7) >> 3, 0, GRID_H), y1 = su_clamp((sy + tall + 8) >> 3, 0, GRID_H);
    const int rr = radius * radius, one = (1 << 26) / (rr ? rr : 1);
    for (int y = y0; y < y1; y++) {
        int dy = (int)(((y * 8 - sy) * (int64_t)su_p.head->unsquash) >> 16), dd = dy * dy;
        for (int x = x0; x < x1; x++) {
            int dx = x * 8 - sx, d = rr - dx * dx - dd;
            if (d <= 0) continue;
            // 256 at the lamp, 0 at the rim. Light on light adds less and less, so nothing burns out.
            int f = (int)(((int64_t)d * one) >> 18), n = grid[y][x], add = strength * (f * f >> 8) >> 8;
            grid[y][x] = (uint8_t)(n + (240 - n) * add / (240 + (add >> 2)));
        }
    }
}

static void lamp(const su_def *d, int sx, int sy) {
    glow_at(sx, sy - (int)((d->light_z * (int64_t)su_p.head->rise) >> 16), d->light_radius * 2, d->light_strength);
}

void su_glow(fx x, fx y, int z, int radius, int strength) {
    if (strength > 0) glow_at(su_px(x), su_py(y, (su_ground(x, y) >> 15) + z * 2), su_clamp(radius, 1, 200) * 2, strength > 240 ? 240 : strength);
}

void SU_HOT su_beam(fx x, fx y, su_ang heading, int length, int strength) {
    const int sx = su_px(x), sy = su_py(y, su_ground(x, y) >> 15), c = su_cos14(heading), s = su_sin14(heading);
    const uint32_t began = SU_CLOCK();
    length *= 2; su_count.lamps++;
    if (sx < -length || sy < -length || sx >= SU_PX_W + length || sy >= SU_PX_H + length) return;
    for (int gy = 0; gy < GRID_H; gy++) {
        int dy = (int)(((gy * 8 - sy) * (int64_t)su_p.head->unsquash) >> 16);
        for (int gx = 0; gx < GRID_W; gx++) {
            int dx = gx * 8 - sx, along = (dx * s - dy * c) >> 14, across = su_abs((dx * c + dy * s) >> 14), wide = 16 + along * 3 / 8;
            if (along < 0 || along >= length || across >= wide) continue;
            int edge = (wide - across) * 512 / wide, f = (length - along) * 256 / length * (edge > 256 ? 256 : edge) >> 8, n = grid[gy][gx];
            grid[gy][gx] = (uint8_t)(n + (240 - n) * (strength * f >> 8) / 240);
        }
    }
    su_spent[SU_T_LAMPS] += SU_CLOCK() - began;
}

// A 4 x 4 ordered dither: light fades in a pattern of whole pixels, not in bands. The pattern lies on the land and
// not on the glass, so it does not crawl when the picture moves.
static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

// The glass is round at the corners, with a radius of 30 screen px. What lies outside must be black: the panel shows it.
static const uint8_t corner[30] = { 30, 23, 20, 17, 16, 14, 12, 11, 10, 9, 8, 7, 6, 6, 5, 5, 4, 3, 3, 3, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1 };
static void SU_HOT round_off(int y, uint16_t *line) {
    int n = corner[y < 30 ? y : SU_PX_H - 1 - y];
    for (int i = 0; i < n; i++) line[i] = line[SU_PX_W - 1 - i] = 0;
}

// Four pixels in one light: where the pattern is the same for all four, most of the time, that is four lookups.
static inline __attribute__((always_inline)) void four(uint32_t *o, const uint8_t *in, int light, const uint16_t (*add)[4], const uint8_t *kind) {
    const uint16_t *t = lut[light >> 4]; const int f = light & 15;
    if (kind[f] < 2) {
        t += kind[f] << 8;
        const uint32_t a = t[in[0]], b = t[in[1]], c = t[in[2]], d = t[in[3]];
        o[0] = a | b << 16; o[1] = c | d << 16;
    } else {
        const uint16_t *m = add[f];
        const uint32_t a = t[in[0] + m[0]], b = t[in[1] + m[1]], c = t[in[2] + m[2]], d = t[in[3] + m[3]];
        o[0] = a | b << 16; o[1] = c | d << 16;
    }
}

void SU_HOT su_scan(int row, int rows, uint16_t *out) {
    const uint32_t began = SU_CLOCK();
    // For each row of the pattern and each sixteenth between two lights: which of four pixels take the lighter one.
    static uint16_t add[4][16][4]; static uint8_t kind[4][16]; static int made = -1;
    if (made != (shown_v.x & 3)) {
        made = shown_v.x & 3;
        for (int y = 0; y < 4; y++) for (int f = 0; f < 16; f++) {
            int n = 0;
            for (int i = 0; i < 4; i++) { const int up = f + bayer[y][(i + made) & 3] > 15; add[y][f][i] = (uint16_t)(up * 256); n += up; }
            kind[y][f] = n == 0 ? 0 : n == 4 ? 1 : 2;
        }
    }
    for (int y = row; y < row + rows; y++, out += SU_PX_W) {
        const uint8_t *a = grid[y >> 3], *b = a + GRID_W, *in = su_fb[y];
        const int k = y & 7, p = (y + shown_v.y) & 3;
        if (aimed) su_fetch(su_p.map + su_strip_row(early_v.y + y, 1) * su_p.vw + early_v.x, SU_PX_W);
        uint32_t *o = (uint32_t *)(void *)out;
        int left = a[0] * (8 - k) + b[0] * k;                           // eight times the light at this column
        for (int g = 0; g < GRID_W - 1; g++, in += 8, o += 4) {
            const int right = a[g + 1] * (8 - k) + b[g + 1] * k, twice = left * 16, d = right - left;
            if (!d && kind[p][twice >> 7 & 15] < 2) {                      // the same light all over: most of a day
                const uint16_t *t = lut[twice >> 11] + (kind[p][twice >> 7 & 15] << 8);
                const uint32_t q = t[in[0]], r = t[in[1]], s = t[in[2]], u = t[in[3]], v = t[in[4]], w = t[in[5]], x = t[in[6]], z = t[in[7]];
                o[0] = q | r << 16; o[1] = s | u << 16; o[2] = v | w << 16; o[3] = x | z << 16;
                continue;                                               // right is left
            }
            four(o, in, (twice + d * 3) >> 7, add[p], kind[p]); four(o + 2, in + 4, (twice + d * 11) >> 7, add[p], kind[p]);
            left = right;
        }
        if (y < 30 || y >= SU_PX_H - 30) round_off(y, out);
    }
    su_spent[SU_T_SCAN] += SU_CLOCK() - began;
}

// ---- particles --------------------------------------------------------------------------------------------------
void su_puff(fx x, fx y, int z, int n, int colour, fx speed, int life, int pull) {
    for (; n > 0; n--) {
        su_bit *b = &bits[next_bit]; next_bit = (next_bit + 1) % BITS;
        su_ang a = (su_ang)su_rand();
        fx s = su_mul(speed, su_range(16384, 65536));
        *b = (su_bit){ x, y, su_ground(x, y) + su_fx(z), su_ahead_x(a, s), su_ahead_y(a, s), su_mul(speed, su_range(0, 65536)), (int16_t)su_range(life / 2 + 1, life), (uint8_t)colour, (uint8_t)su_range(1, 2), (int8_t)pull };
    }
}

void su_bits_tick(void) {
    for (int i = 0; i < BITS; i++) {
        su_bit *b = &bits[i];
        if (b->life <= 0) continue;
        b->life--; b->x += b->vx; b->y += b->vy; b->z += b->vz; b->vz -= b->pull * 512;
        const fx low = su_ground(b->x, b->y);
        if (b->z < low) { b->z = low; b->vz = -b->vz / 3; b->vx /= 2; b->vy /= 2; }
    }
}

// Rain falls in front of everything, a little aslant.
void su_rain(int amount) {
    for (int i = 0; i < amount && i < 60; i++) {
        unsigned h = (unsigned)(i * 2654435761u), y = (h >> 8) % (SU_PX_H + 40) + su_ticks() * (6 + (h & 3)), turn = y / (SU_PX_H + 40);
        int x = (int)((h ^ turn * 7919u) % (SU_PX_W + 40)), at = (int)(y % (SU_PX_H + 40)) - 20;
        for (int k = 0; k < 11; k++) { int px = x - (at + k) / 8, py = at + k; if (px >= 0 && px < SU_PX_W && py >= 0 && py < SU_PX_H) su_fb[py][px] = k > 7 ? SU_SILVER : SU_GREY; }
    }
}
