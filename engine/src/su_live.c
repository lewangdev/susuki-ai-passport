// Things that move: their skin, voxel by voxel, turned and tipped for every picture and lit by a sun that stays where
// it is. Any heading, any slope, a nose that dips when braking: nothing is drawn in advance.
#include "su_internal.h"

typedef struct { int32_t x, y, z; } axis;                  // 16.16 px in the world
typedef struct { int32_t u, v, z; } step;                  // the same on the screen: right, down, and height
enum { SUN_X = -9175, SUN_Y = -4588, SUN_Z = 12780,        // tools/stack.js: SUN, and the way light glances to the camera (2.14)
       HALF_X = -5734, HALF_Y = 4964, HALF_Z = 14549 };

static step on_screen(axis a) {
    return (step){ a.x, (int32_t)(((int64_t)a.y * su_p.head->squash - (int64_t)a.z * su_p.head->rise) >> 16), a.z };
}
static axis along(axis a, int p, axis b, int q) {          // a * p + b * q, with p and q in 2.14
    return (axis){ (int32_t)(((int64_t)a.x * p + (int64_t)b.x * q) >> 14), (int32_t)(((int64_t)a.y * p + (int64_t)b.y * q) >> 14), (int32_t)(((int64_t)a.z * p + (int64_t)b.z * q) >> 14) };
}
// x to the art's right, y to its front, z up: where each points once the thing is turned, pitched and rolled.
static void frame_of(const su_pose *p, axis *x, axis *y, axis *z) {
    const su_ang turn = (su_ang)(p->heading + 32768);
    const int c = su_cos14(turn) * 4, s = su_sin14(turn) * 4;
    const axis up = { 0, 0, 65536 }, side = { c, s, 0 }, front = { -s, c, 0 };
    const int pc = su_cos14((su_ang)p->pitch), ps = su_sin14((su_ang)p->pitch), rc = su_cos14((su_ang)p->roll), rs = su_sin14((su_ang)p->roll);
    *y = along(front, pc, up, ps);
    const axis lid = along(up, pc, front, -ps);
    *x = along(side, rc, lid, rs); *z = along(lid, rc, side, -rs);
}

void su_lie(int obj, su_pose *p) {
    const su_skin *k = &su_p.skins[su_p.defs[obj].first];
    const fx a = su_fx(k->h) / 5, b = su_fx(k->w) / 5;     // 0.4 of its length and width from the middle, in units
    const fx fx_ = su_ahead_x(p->heading, a), fy = su_ahead_y(p->heading, a), rx = su_ahead_x((su_ang)(p->heading + 16384), b), ry = su_ahead_y((su_ang)(p->heading + 16384), b);
    // A small angle is its own tangent: 10430 is a radian.
    p->pitch = (int)((int64_t)(su_ground(p->x + fx_, p->y + fy) - su_ground(p->x - fx_, p->y - fy)) * 10430 / (2 * a));
    p->roll = (int)((int64_t)(su_ground(p->x - rx, p->y - ry) - su_ground(p->x + rx, p->y + ry)) * 10430 / (2 * b));
}

// The shadow: the box round the thing, cast along the sun onto the land, and everything between its corners.
static void SU_HOT shadow(const su_skin *k, const su_pose *p, axis ax, axis ay, axis az, int lift) {
    static int16_t lo[SU_PX_H], hi[SU_PX_H];
    int sx[8], sy[8], top = SU_PX_H, end = -1, high = 0;
    for (int i = 0; i < 8; i++) {
        const int x = (i & 1 ? 1 : -1) * (k->w * 7 >> 4), y = (i & 2 ? 1 : -1) * (k->h * 15 >> 5), z = i & 4 ? k->n * 3 >> 2 : 0;
        const int32_t wx = ax.x * x + ay.x * y + az.x * z, wy = ax.y * x + ay.y * y + az.y * z, wz = ax.z * x + ay.z * y + az.z * z;
        int up = (wz >> 16) + lift; if (up < 0) up = 0;
        const fx gx = p->x + wx / 2 + up * 23527, gy = p->y + wy / 2 + up * 11763;      // 0.718 and 0.359 px for each px of height
        const int g = su_ground(gx, gy) >> 15;
        sx[i] = su_px(gx); sy[i] = su_py(gy, g); if (g > high) high = g;
        if (sy[i] < top) top = sy[i];
        if (sy[i] > end) end = sy[i];
    }
    if (top < 0) top = 0;
    if (end >= SU_PX_H) end = SU_PX_H - 1;
    for (int y = top; y <= end; y++) { lo[y] = SU_PX_W; hi[y] = -1; }
    for (int i = 0; i < 8; i++) for (int j = i + 1; j < 8; j++) {
        int a = sy[i] < sy[j] ? i : j, b = a == i ? j : i, n = sy[b] - sy[a]; if (!n) n = 1;
        int32_t x = su_fx(sx[a]) + 32768; const int32_t d = su_fx(sx[b] - sx[a]) / n;
        for (int y = sy[a]; y <= sy[b]; y++, x += d) { if (y < 0 || y >= SU_PX_H) continue; int q = x >> 16; if (q < lo[y]) lo[y] = (int16_t)su_clamp(q, 0, SU_PX_W); if (q > hi[y]) hi[y] = (int16_t)su_clamp(q, -1, SU_PX_W - 1); }
    }
    const uint8_t *dim = su_p.dim; high += 9;
    for (int y = top; y <= end; y++) { uint8_t *f = su_fb[y], *h = su_hb[y]; for (int x = lo[y]; x <= hi[y]; x++) if (h[x] <= high) f[x] = dim[f[x]]; }
}

static void SU_HOT runs(const uint8_t *q, const uint8_t *end, step o, step ax, step ay, step az, step d, const uint16_t *tone, const uint8_t *remap, bool whole) {
    uint8_t *const height = &su_hb[0][0], *const colour = &su_fb[0][0];
    while (q < end) {
        const int x = q[0], y = q[1], z = q[2]; int n = q[3]; q += 4;
        int32_t u = o.u + x * ax.u + y * ay.u + z * az.u, v = o.v + x * ax.v + y * ay.v + z * az.v, h = o.z + x * ax.z + y * ay.z + z * az.z;
        if (!whole) {
            // Leave out what is outside the picture: whole runs, then the ends of those that cross its edge.
            const int32_t u1 = u + (n - 1) * d.u, v1 = v + (n - 1) * d.v;
            if ((u < 0 && u1 < 0) || (v < 0 && v1 < 0) || (u >= SU_PX_W << 16 && u1 >= SU_PX_W << 16) || (v >= SU_PX_H << 16 && v1 >= SU_PX_H << 16)) { q += 2 * n; continue; }
            if ((u | u1 | v | v1) < 0 || u >= SU_PX_W << 16 || u1 >= SU_PX_W << 16 || v >= SU_PX_H << 16 || v1 >= SU_PX_H << 16) {
                for (; n; n--, q += 2, u += d.u, v += d.v, h += d.z) {
                    const int sx = u >> 16, sy = v >> 16, k = h >> 16;
                    if ((unsigned)sx >= SU_PX_W || (unsigned)sy >= SU_PX_H) continue;
                    if (k > su_hb[sy][sx]) { su_hb[sy][sx] = (uint8_t)k; su_fb[sy][sx] = remap[tone[q[1]] + q[0]]; }
                }
                continue;
            }
        }
        for (const uint8_t *stop = q + 2 * n; q < stop; q += 2, u += d.u, v += d.v, h += d.z) {
            const int at = (v >> 16) * SU_PX_W + (u >> 16), k = h >> 16; uint8_t *b = height + at;
            if (k > *b) { *b = (uint8_t)k; colour[at] = remap[tone[q[1]] + q[0]]; }
        }
    }
}

uint8_t su_remap[SU_LEVELS * 256];
void su_lit_start(void) { for (unsigned i = 0; i < sizeof su_remap; i++) su_remap[i] = su_p.remap[i]; }

void su_skin_draw(int obj, int paint, const su_pose *p, int frame, int look) {
    const su_def *d = &su_p.defs[obj];
    paint = paint < 0 || paint >= d->paints ? 0 : paint; frame = frame < 0 ? 0 : frame % d->frames;
    const su_skin *k = &su_p.skins[d->first + (unsigned)(paint * d->frames + frame)];
    const int ground = su_ground(p->x, p->y) >> 15, lift = p->alt >> 15, cx = su_px(p->x), cy = su_py(p->y, ground + lift), reach = d->reach;
    if (cx + reach * 2 < 0 || cx - reach * 2 >= SU_PX_W || cy + reach < 0 || cy - reach >= SU_PX_H) return;
    axis ax, ay, az; frame_of(p, &ax, &ay, &az);
    if (!(look & SU_NO_SHADOW) && !d->no_shadow) shadow(k, p, ax, ay, az, lift);

    // How light each facing is. The sun and the glance are turned into the art's own axes, which is cheaper than
    // turning every normal.
    const bool shade = su_p.mat[su_strip_row(su_clamp((cy + su_v.y + (int)((lift * (int64_t)su_p.head->rise) >> 16)) >> 3, 0, (su_p.vh >> 3) - 1), 8) * (su_p.vw >> 3) + su_clamp((cx + su_v.x) >> 3, su_p.left >> 3, ((su_p.left + su_p.vw) >> 3) - 1)] & 128 && !lift;
#define DOT(a, X, Y, Z) (int)(((int64_t)(a).x * (X) + (int64_t)(a).y * (Y) + (int64_t)(a).z * (Z)) >> 16)
    const int s[3] = { DOT(ax, SUN_X, SUN_Y, SUN_Z), DOT(ay, SUN_X, SUN_Y, SUN_Z), DOT(az, SUN_X, SUN_Y, SUN_Z) }, g[3] = { DOT(ax, HALF_X, HALF_Y, HALF_Z), DOT(ay, HALF_X, HALF_Y, HALF_Z), DOT(az, HALF_X, HALF_Y, HALF_Z) };
#undef DOT
    uint16_t tone[256];
    for (int n = 0; n < 32; n++) {
        const int8_t *w = su_p.ways + n * 3;
        int lit = (w[0] * s[0] + w[1] * s[1] + w[2] * s[2]) / 127, glance = (w[0] * g[0] + w[1] * g[1] + w[2] * g[2]) / 127;      // 2.14
        if (lit < 0 || shade) lit = shade && lit > 0 ? lit / 4 : 0;
        int bright = 614 + (lit * 635 >> 14) + (w[2] > 0 ? w[2] * 102 / 127 : 0);       // 1024 is 1
        for (int o = 0; o < 8; o++) {
            int l = (bright * (737 + 41 * o) / 1024 - 410 + 43) / 87;
            if (glance > 15700 && !shade) l += 2;
            if (look & SU_FLASH) l = 11;
            tone[o << 5 | n] = (uint16_t)(su_clamp(l, 0, SU_LEVELS - 1) << 8);
        }
    }
    const step x = on_screen(ax), y = on_screen(ay), z = on_screen(az);
    step o = { su_fx(cx) + 32768, su_fx(cy) + 32768, su_fx(ground + lift + 1) + 32768 };
    o.u -= (x.u * (k->w - 1) + y.u * (k->h - 1)) / 2; o.v -= (x.v * (k->w - 1) + y.v * (k->h - 1)) / 2; o.z -= (x.z * (k->w - 1) + y.z * (k->h - 1)) / 2;
    const bool whole = cx - reach >= 1 && cx + reach < SU_PX_W - 1 && cy - reach >= 1 && cy + reach < SU_PX_H - 1 && ground + lift + reach < 250;
    const uint8_t *b = su_p.base;
    // A side is seen when it faces the viewer: that is when the step out of it goes down the picture.
    const int out[5] = { 1, x.v, -x.v, y.v, -y.v };
    for (int i = 0; i < 5; i++) if (out[i] > -2000) { runs(b + k->at[i], b + k->at[i + 1], o, x, y, z, i < 3 ? y : x, tone, su_remap, whole); su_count.voxels += (k->at[i + 1] - k->at[i]) / 2; }
}
