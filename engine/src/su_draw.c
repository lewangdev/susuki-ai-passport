// The picture. Two planes of 120 x 160 bytes: a colour from the palette, and how far that pixel is above the ground.
// A pixel higher up is nearer the camera, so comparing heights puts everything in front of what is behind it, with
// no sorting. Light is worked out on a grid of 4 x 4 px and applied, dithered, while the rows go to the screen.
#include <string.h>
#include "su_internal.h"

enum { GRID_W = SU_W / 4 + 1, GRID_H = SU_H / 4 + 1, GLOW_FIRST = 208, BITS = 64, GROUND = 0, SHADED = 1 };

uint8_t su_fb[SU_H][SU_W] __attribute__((aligned(4))), su_hb[SU_H][SU_W] __attribute__((aligned(4)));
su_camera su_cam;
su_counts su_count;
bool su_big_endian;
int su_wind_tick;
static uint8_t grid[GRID_H][GRID_W];
static uint16_t lut[16][256];
static su_bit bits[BITS];
static int next_bit, sky = -1;
static uint32_t sky_shade, sky_light;
static struct { int c, s, tx, ty, step, jx, jy; } v;     // the camera as drawn: cos and sin, and its place in whole px

// ---- view --------------------------------------------------------------------------------------------------------
static void view_set(void) {
    v.step = ((su_cam.heading + 512) >> 10) & 63;
    su_ang a = (su_ang)(-(v.step << 10));
    v.c = su_cos14(a); v.s = su_sin14(a);
    int64_t x = ((int64_t)su_cam.x * v.c - (int64_t)su_cam.y * v.s) >> 14, y = ((int64_t)su_cam.x * v.s + (int64_t)su_cam.y * v.c) >> 14;
    v.tx = (int)(x >> 16);
    v.ty = (int)((y * su_p.head->squash) >> 32);
    v.jx = v.jy = 0;
    if (su_cam.shake > 0) { v.jx = su_range(-su_cam.shake, su_cam.shake); v.jy = su_range(-su_cam.shake, su_cam.shake); }
}

static void project(fx x, fx y, int alt, int *sx, int *sy) {
    int64_t a = ((int64_t)x * v.c - (int64_t)y * v.s) >> 14, b = ((int64_t)x * v.s + (int64_t)y * v.c) >> 14;
    *sx = (int)(a >> 16) - v.tx + su_cam.ax + v.jx;
    *sy = (int)((b * su_p.head->squash) >> 32) - v.ty + su_cam.ay + v.jy - (int)((alt * (int64_t)su_p.head->rise + 32768) >> 16);
}

bool su_project(fx x, fx y, int alt, int *sx, int *sy) {
    project(x, y, alt, sx, sy);
    return *sx > -64 && *sy > -64 && *sx < SU_W + 64 && *sy < SU_H + 64;
}

void su_world_reset(void) {
    su_cam = (su_camera){ .ax = 60, .ay = 104 };
    memset(bits, 0, sizeof bits);
}

void su_sky(int bright, uint32_t shade, uint32_t light) {
    bright = su_clamp(bright, 0, 15);
    if (sky < 0 || shade != sky_shade || light != sky_light) {
        sky_shade = shade; sky_light = light;
        for (int n = 0; n < 16; n++) {
            int r = (int)((shade >> 16 & 255) * (15 - n) + (light >> 16 & 255) * n) / 15, g = (int)((shade >> 8 & 255) * (15 - n) + (light >> 8 & 255) * n) / 15, b = (int)((shade & 255) * (15 - n) + (light & 255) * n) / 15;
            for (int i = 0; i < 256; i++) {
                unsigned c = su_p.palette[i], k = c;
                if (i < GLOW_FIRST) k = ((c >> 11) * r / 255) << 11 | ((c >> 5 & 63) * g / 255) << 5 | (c & 31) * b / 255;
                lut[n][i] = (uint16_t)(su_big_endian ? (k >> 8 | k << 8) : k);
            }
        }
    }
    sky = bright;
}

// ---- ground -----------------------------------------------------------------------------------------------------
static void SU_HOT ground(void) {
    const int64_t un = su_p.head->unsquash;
    const fx du = v.c * 4, dv = -v.s * 4;
    const unsigned w = (unsigned)su_p.w, h = (unsigned)su_p.h;
    for (int y = 0; y < SU_H; y++) {
        // Back from the middle of the row's first pixel to the world.
        int64_t ty = ((int64_t)(2 * (y - su_cam.ay - v.jy + v.ty) + 1) * un) >> 1, tx = ((int64_t)(2 * (v.tx - su_cam.ax - v.jx) + 1)) * 32768;
        fx a = (fx)((tx * v.c + ty * v.s) >> 14), b = (fx)((-tx * v.s + ty * v.c) >> 14);
        uint8_t *out = su_fb[y];
        unsigned was = ~0u;
        const uint8_t *tex = su_p.beyond;
        for (int x = 0; x < SU_W; x++, a += du, b += dv) {
            unsigned cx = (unsigned)a >> 21, cy = (unsigned)b >> 21, cell = cy << 11 | cx;
            if (cell != was) { was = cell; tex = cx < w && cy < h ? su_p.tex + ((unsigned)su_p.tiles[cy * w + cx] << 10) : su_p.beyond; }
            out[x] = tex[((unsigned)b >> 11 & 0x3e0) | ((unsigned)a >> 16 & 31)];
        }
    }
}

// ---- pictures ---------------------------------------------------------------------------------------------------
static const uint8_t *SU_HOT skip_rows(const uint8_t *p, int rows, bool body) {
    while (rows-- > 0) for (int n = *p++; n; n--) { int len = p[1]; p += 2 + (body ? 2 * len : 0); }
    return p;
}

static void SU_HOT blit(const su_pic *f, int sx, int sy, int alt, int look) {
    int x0 = sx + f->x, y0 = sy + f->y, top = y0 < 0 ? -y0 : 0, end = y0 + f->h > SU_H ? SU_H - y0 : f->h;
    if (x0 >= SU_W || x0 + f->w <= 0 || top >= end) return;
    su_count.pictures++;
    const uint8_t *p = skip_rows(su_p.base + f->body, top, true);
    unsigned drawn = 0;
    for (int r = top; r < end; r++) {
        uint8_t *fb = su_fb[y0 + r], *hb = su_hb[y0 + r];
        int x = x0;
        for (int n = *p++; n; n--) {
            x += p[0];
            int len = p[1], from = x < 0 ? -x : 0, to = x + len > SU_W ? SU_W - x : len;
            const uint8_t *c = p + 2, *z = c + len;
            if (look & (SU_FLASH | SU_GHOST)) {
                for (int i = from; i < to; i++) {
                    if (look & SU_GHOST && ((x + i) & 1 || (y0 + r) & 1)) continue;
                    int k = z[i] + alt;
                    if (k > hb[x + i]) { hb[x + i] = (uint8_t)(k > 255 ? 255 : k); fb[x + i] = look & SU_FLASH ? SU_WHITE : c[i]; }
                }
            } else if (!alt) {
                for (int i = from; i < to; i++) { unsigned k = z[i]; if (k > hb[x + i]) { hb[x + i] = (uint8_t)k; fb[x + i] = c[i]; } }
            } else {
                for (int i = from; i < to; i++) { int k = z[i] + alt; if (k > hb[x + i]) { hb[x + i] = (uint8_t)(k > 255 ? 255 : k); fb[x + i] = c[i]; } }
            }
            drawn += (unsigned)len;
            x += len; p += 2 + 2 * len;
        }
    }
    su_count.pixels += drawn;
}

static void SU_HOT shadow(const su_pic *f, int sx, int sy) {
    int x0 = sx + f->x, y0 = sy + f->y, top = y0 < 0 ? -y0 : 0, end = y0 + f->h > SU_H ? SU_H - y0 : f->h;
    if (x0 >= SU_W || x0 + f->w <= 0 || top >= end) return;
    const uint8_t *p = skip_rows(su_p.base + f->shade, top, false), *dim = su_p.dim;
    for (int r = top; r < end; r++) {
        uint8_t *fb = su_fb[y0 + r], *hb = su_hb[y0 + r];
        int x = x0;
        for (int n = *p++; n; n--, p += 2) {
            x += p[0];
            int len = p[1], from = x < 0 ? -x : 0, to = x + len > SU_W ? SU_W - x : len;
            for (int i = from; i < to; i++) if (hb[x + i] == GROUND) { hb[x + i] = SHADED; fb[x + i] = dim[fb[x + i]]; }
            x += len;
            su_count.shade += (unsigned)len;
        }
    }
}

static const su_pic *picture(const su_def *d, int paint, int frame, su_ang heading) {
    unsigned turn = (su_ang)(heading - (v.step << 10)), n = d->headings;
    unsigned h = ((turn * n + 32768) >> 16) & (n - 1);
    paint = paint < 0 || paint >= d->paints ? 0 : paint;
    frame = frame < 0 ? 0 : frame % d->frames;
    return &su_p.pics[d->first + (unsigned)((paint * d->frames + frame) * d->headings) + h];
}

static void lamp(const su_def *d, int sx, int sy);

void su_draw(int obj, int paint, fx x, fx y, int alt, su_ang heading, int frame, int look) {
    const su_def *d = &su_p.defs[obj];
    int gx, gy, sx, sy;
    project(x, y, 0, &gx, &gy); project(x, y, alt, &sx, &sy);
    const su_pic *f = picture(d, paint, frame, heading);
    if (!(look & SU_NO_SHADOW)) shadow(f, gx, gy);
    blit(f, sx, sy, alt, look);
    if (d->light_radius) lamp(d, gx, gy);
}

int su_frame(int obj) {
    const su_def *d = &su_p.defs[obj];
    return d->fps ? (int)(su_ticks() * d->fps / SU_TICK_HZ) % d->frames : 0;
}

void su_clear(int colour) {
    memset(su_fb, colour, sizeof su_fb); memset(su_hb, 0, sizeof su_hb); memset(grid, 240, sizeof grid);
    memset(&su_count, 0, offsetof(su_counts, missing_letters));
}

void su_world(void) {
    memset(&su_count, 0, offsetof(su_counts, missing_letters));
    view_set();
    ground();
    memset(su_hb, 0, sizeof su_hb);
    memset(grid, sky * 16, sizeof grid);
    // Only the cells that can reach into the picture: a circle round its middle.
    int up = (int)(((int64_t)(su_cam.ay - SU_H / 2) * su_p.head->unsquash) >> 16);
    int mx = su_int(su_cam.x) - (up * v.s >> 14), my = su_int(su_cam.y) - (up * v.c >> 14);
    const int far = 232;
    int x0 = su_clamp((mx - far) >> 5, 0, su_p.w), x1 = su_clamp(((mx + far) >> 5) + 1, 0, su_p.w);
    int y0 = su_clamp((my - far) >> 5, 0, su_p.h), y1 = su_clamp(((my + far) >> 5) + 1, 0, su_p.h);
    int fx0 = 0, fy0 = 0;
    if (su_cam.clear) project(su_cam.x, su_cam.y, 0, &fx0, &fy0);
    for (int cy = y0; cy < y1; cy++) for (int k = su_p.cells[cy * su_p.w + x0], e = su_p.cells[cy * su_p.w + x1]; k < e; k++) {
        const su_thing *t = &su_p.things[k];
        if (su_thing_hidden(k)) continue;
        const su_def *d = &su_p.defs[t->obj];
        int sx, sy;
        project(su_fx(t->x), su_fx(t->y), 0, &sx, &sy);
        int reach = d->reach;
        if (sx + reach < 0 || sx - reach >= SU_W || sy + reach < 0 || sy - reach >= SU_H) {
            if (d->light_radius && sx > -d->light_radius && sx < SU_W + d->light_radius && sy > -d->light_radius && sy < SU_H + d->light_radius) lamp(d, sx, sy);
            continue;
        }
        // Gusts roll over the map: a wave of the place and the time picks one of the three bent pictures.
        int frame = d->flags & 1 ? (su_sin14((su_ang)(su_wind_tick * 420 - t->x * 190 - t->y * 110)) + 3 * 16384 / 2) / 16384 : d->fps ? su_frame(t->obj) : 0;
        const su_pic *f = picture(d, t->paint, frame, (su_ang)(t->turn << 8));
        int look = su_cam.clear && d->flags & 2 && sy > fy0 && sy + f->y < fy0 - 2 && sx + f->x < fx0 + 10 && sx + f->x + f->w > fx0 - 10 ? SU_GHOST : 0;
        shadow(f, sx, sy);
        blit(f, sx, sy, 0, look);
        if (d->light_radius) lamp(d, sx, sy);
    }
    for (int i = 0; i < BITS; i++) {
        const su_bit *b = &bits[i];
        if (b->life <= 0) continue;
        int sx, sy, z = su_int(b->z);
        project(b->x, b->y, z, &sx, &sy);
        for (int j = 0; j < b->size; j++) for (int k = 0; k < b->size; k++) {
            int px = sx + k, py = sy + j;
            if (px >= 0 && py >= 0 && px < SU_W && py < SU_H && z + 2 > su_hb[py][px]) su_fb[py][px] = b->colour;
        }
    }
}

// ---- light ------------------------------------------------------------------------------------------------------
static void SU_HOT glow_at(int sx, int sy, int radius, int strength) {
    su_count.lamps++;
    const int tall = (int)((radius * (int64_t)su_p.head->squash) >> 16);
    int x0 = su_clamp((sx - radius + 3) >> 2, 0, GRID_W), x1 = su_clamp((sx + radius + 4) >> 2, 0, GRID_W);
    int y0 = su_clamp((sy - tall + 3) >> 2, 0, GRID_H), y1 = su_clamp((sy + tall + 4) >> 2, 0, GRID_H);
    const int rr = radius * radius, one = (1 << 20) / (rr ? rr : 1);
    for (int y = y0; y < y1; y++) {
        int dy = (int)(((y * 4 - sy) * (int64_t)su_p.head->unsquash) >> 16), dd = dy * dy;
        for (int x = x0; x < x1; x++) {
            int dx = x * 4 - sx, d = rr - dx * dx - dd;
            if (d <= 0) continue;
            int f = d * one >> 12, n = grid[y][x] + (strength * (f * f >> 8) >> 8);     // f: 256 at the lamp, 0 at the rim
            grid[y][x] = (uint8_t)(n > 240 ? 240 : n);
        }
    }
}

static void lamp(const su_def *d, int sx, int sy) {
    glow_at(sx, sy - (int)((d->light_z * (int64_t)su_p.head->rise) >> 17), d->light_radius, d->light_strength);
}

void su_glow(fx x, fx y, int z, int radius, int strength) {
    int sx, sy;
    project(x, y, z, &sx, &sy);
    glow_at(sx, sy, su_clamp(radius, 1, 200), strength);
}

void su_beam(fx x, fx y, su_ang heading, int length, int strength) {
    int sx, sy;
    project(x, y, 0, &sx, &sy);
    su_ang a = (su_ang)(heading - (v.step << 10));
    const int c = su_cos14(a), s = su_sin14(a);
    su_count.lamps++;
    for (int gy = 0; gy < GRID_H; gy++) {
        int dy = (int)(((gy * 4 - sy) * (int64_t)su_p.head->unsquash) >> 16);
        for (int gx = 0; gx < GRID_W; gx++) {
            int dx = gx * 4 - sx, along = (dx * s - dy * c) >> 14, across = su_abs((dx * c + dy * s) >> 14), wide = 7 + along * 3 / 8;
            if (along < 0 || along >= length || across >= wide) continue;
            int edge = (wide - across) * 512 / wide, f = (length - along) * 256 / length * (edge > 256 ? 256 : edge) >> 8;
            int n = grid[gy][gx] + (strength * f >> 8);
            grid[gy][gx] = (uint8_t)(n > 240 ? 240 : n);
        }
    }
}

// A 4 x 4 ordered dither: light fades in a pattern of whole pixels, not in bands.
static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

// The glass is round at the corners, with a radius of 30 screen px. What lies outside must be black: the panel shows it.
static const uint8_t corner[30] = { 30, 23, 20, 17, 16, 14, 12, 11, 10, 9, 8, 7, 6, 6, 5, 5, 4, 3, 3, 3, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1 };
static void SU_HOT round_off(int y, uint16_t *line) {
    int n = corner[y < 30 ? y : SU_H * 2 - 1 - y];
    for (int i = 0; i < n; i++) line[i] = line[SU_W * 2 - 1 - i] = 0;
}

void SU_HOT su_scan(int row, int rows, uint16_t *out) {
    for (int y = row; y < row + rows; y++) {
        const uint8_t *a = grid[y >> 2], *b = a + GRID_W, *in = su_fb[y], *dots = bayer[y & 3];
        const int k = y & 3;
        uint32_t *o = (uint32_t *)(void *)out;
        int left = a[0] * (4 - k) + b[0] * k;                           // four times the light at this column
        for (int g = 0; g < GRID_W - 1; g++) {
            int right = a[g + 1] * (4 - k) + b[g + 1] * k, l = left * 4, d = right - left;
            for (int i = 0; i < 4; i++, l += d) {
                uint32_t p = lut[((l >> 4) + dots[i]) >> 4][*in++];
                *o++ = p | p << 16;
            }
            left = right;
        }
        memcpy(out + SU_W * 2, out, SU_W * 2 * sizeof *out);
        if (y < 15 || y >= SU_H - 15) { round_off(y * 2, out); round_off(y * 2 + 1, out + SU_W * 2); }
        out += SU_W * 4;
    }
}

// ---- particles --------------------------------------------------------------------------------------------------
void su_puff(fx x, fx y, int z, int n, int colour, fx speed, int life, int pull) {
    for (; n > 0; n--) {
        su_bit *b = &bits[next_bit]; next_bit = (next_bit + 1) % BITS;
        su_ang a = (su_ang)su_rand();
        fx s = su_mul(speed, su_range(16384, 65536));
        *b = (su_bit){ x, y, su_fx(z), su_ahead_x(a, s), su_ahead_y(a, s), su_mul(speed, su_range(0, 65536)), (int16_t)su_range(life / 2 + 1, life), (uint8_t)colour, (uint8_t)su_range(1, 2), (int8_t)pull };
    }
}

void su_bits_tick(void) {
    for (int i = 0; i < BITS; i++) {
        su_bit *b = &bits[i];
        if (b->life <= 0) continue;
        b->life--; b->x += b->vx; b->y += b->vy; b->z += b->vz; b->vz -= b->pull * 512;
        if (b->z < 0) { b->z = 0; b->vz = -b->vz / 3; b->vx /= 2; b->vy /= 2; }
    }
}

void su_rain(int amount) {
    for (int i = 0; i < amount && i < 60; i++) {
        unsigned h = (unsigned)(i * 2654435761u), y = (h >> 8) % (SU_H + 20) + su_ticks() * (3 + (h & 1)), turn = y / (SU_H + 20);
        int x = (int)((h ^ turn * 7919u) % SU_W), at = (int)(y % (SU_H + 20)) - 10;
        for (int k = 0; k < 4; k++) su_pixel(x, at + k, k == 3 ? SU_SILVER : SU_GREY);
    }
}
