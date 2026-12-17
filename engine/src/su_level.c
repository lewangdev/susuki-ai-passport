// The pack, the open level, and walls.
#include <string.h>
#include "su_internal.h"

struct su_open su_p;
static uint32_t hidden[4096 / 32];

bool su_pack_open(const void *data, size_t size) {
    const su_pack *h = data;
    if (!data || ((uintptr_t)data & 3) || size < sizeof *h || memcmp(h->magic, "SUPK", 4) || h->version != 3 || h->size > size) return false;
    const uint8_t *b = data;
    su_p = (struct su_open){ .base = b, .head = h, .palette = (const uint16_t *)(b + h->at_palette), .dim = b + h->at_dim, .remap = b + h->at_remap, .ways = (const int8_t *)(b + h->at_ways), .skins = (const su_skin *)(b + h->at_skins),
        .defs = (const su_def *)(b + h->at_defs), .pics = (const su_pic *)(b + h->at_pics), .letters = (const su_letter *)(b + h->at_letters) };
    return true;
}

const su_def *su_def_of(int obj) { return &su_p.defs[obj]; }

void su_level_open(int level) {
    const uint8_t *b = su_p.base;
    const su_level_head *l = (const su_level_head *)(b + su_p.head->at_levels) + level;
    su_p.w = l->w; su_p.h = l->h; su_p.nthings = l->things; su_p.nmarks = l->marks;
    su_p.vw = l->vw; su_p.vh = l->vh; su_p.top = l->top;
    su_p.left = (int)l->left; su_p.map = b + l->map - su_p.left; su_p.low = b + l->low - su_p.left / 4; su_p.mat = b + l->mat - su_p.left / 8; su_p.heights = b + l->heights; su_p.plan = l->strips ? b + l->plan : NULL; su_p.thing_pics = (const uint16_t *)(b + l->pic);
    su_p.chars = b + l->chars; su_p.flags = b + l->flags;
    su_p.cells = (const uint16_t *)(b + l->cells); su_p.things = (const su_thing *)(b + l->thing); su_p.marks = (const su_mark *)(b + l->mark);
    memset(hidden, 0, sizeof hidden);
    su_world_reset();
}

int su_level_w(void) { return su_p.w; }
int su_level_h(void) { return su_p.h; }
static bool inside(int x, int y) { return x >= 0 && y >= 0 && x < su_p.w && y < su_p.h; }
int su_cell(int x, int y) { return inside(x, y) ? su_p.chars[y * su_p.w + x] : 0; }

// Heights are stored every 16 px (8 units) in half px, and the land between them is a smooth sheet.
fx SU_HOT su_ground(fx x, fx y) {
    if (!su_p.heights) return 0;
    const int w = su_p.w * 4 + 1;
    x = su_clamp(x, 0, su_fx(su_p.w * SU_TILE) - 1); y = su_clamp(y, 0, su_fx(su_p.h * SU_TILE) - 1);
    const uint8_t *p = su_p.heights + (y >> 19) * w + (x >> 19);
    int a = (x >> 11) & 255, b = (y >> 11) & 255;
    return ((p[0] * (256 - a) + p[1] * a) * (256 - b) + (p[w] * (256 - a) + p[w + 1] * a) * b) >> 2;
}
int su_thing_count(void) { return su_p.nthings; }
const su_thing *su_thing_at(int i) { return &su_p.things[i]; }
bool su_thing_hidden(int i) { return hidden[i >> 5] >> (i & 31) & 1; }
void su_thing_hide(int i, bool on) {
    if (i < 0 || i >= su_p.nthings) return;
    if (on) hidden[i >> 5] |= 1u << (i & 31); else hidden[i >> 5] &= ~(1u << (i & 31));
}

bool su_mark_find(int mark, int n, su_mark *out) {
    for (int i = 0; i < su_p.nmarks; i++)
        if (su_p.marks[i].id == mark && n-- == 0) { *out = su_p.marks[i]; return true; }
    return false;
}

bool su_touch(fx ax, fx ay, fx bx, fx by, int reach) {
    int dx = su_int(ax - bx), dy = su_int(ay - by);
    return su_abs(dx) <= reach && su_abs(dy) <= reach && dx * dx + dy * dy <= reach * reach;
}

// Pushes (x, y) out of a box round the origin, in the box's own turn. True when it was inside.
static bool out_of_box(fx *x, fx *y, fx a, fx b, fx r, fx *nx, fx *ny) {
    fx qx = su_clamp(*x, -a, a), qy = su_clamp(*y, -b, b), dx = *x - qx, dy = *y - qy;
    if (dx || dy) {
        if (su_abs(dx) >= r || su_abs(dy) >= r) return false;
        fx d = su_len(dx, dy);
        if (d >= r || !d) return false;
        *nx = su_div(dx, d); *ny = su_div(dy, d);
        *x = qx + su_mul(*nx, r); *y = qy + su_mul(*ny, r);
        return true;
    }
    // The centre itself is inside: leave by the nearest side.
    fx sx = a - su_abs(*x), sy = b - su_abs(*y);
    *nx = *ny = 0;
    if (sx < sy) { *nx = *x < 0 ? -FX(1) : FX(1); *x = su_mul(*nx, a + r); }
    else { *ny = *y < 0 ? -FX(1) : FX(1); *y = su_mul(*ny, b + r); }
    return true;
}

su_bump su_slide(fx *x, fx *y, int radius) {
    su_bump bump = { .thing = -1 };
    const fx r = su_fx(radius), tile = su_fx(SU_TILE);
    for (int round = 0; round < 2; round++) {
        bool moved = false;
        // However far outside the map it is, it comes back in one go.
        fx inx = su_clamp(*x, r, su_p.w * tile - r), iny = su_clamp(*y, r, su_p.h * tile - r);
        if (inx != *x || iny != *y) {
            bump = (su_bump){ true, inx > *x ? FX(1) : inx < *x ? -FX(1) : 0, iny > *y ? FX(1) : iny < *y ? -FX(1) : 0, -1 };
            *x = inx; *y = iny; moved = true;
        }
        int cx = su_int(*x) >> 5, cy = su_int(*y) >> 5;
        for (int j = cy - 2; j <= cy + 2; j++) for (int i = cx - 2; i <= cx + 2; i++) {
            fx nx = 0, ny = 0;
            if (!inside(i, j)) continue;
            if (su_p.flags[j * su_p.w + i] & 1 && su_abs(i - cx) <= 1 && su_abs(j - cy) <= 1) {
                fx mx = i * tile + tile / 2, my = j * tile + tile / 2, dx = *x - mx, dy = *y - my;
                if (out_of_box(&dx, &dy, tile / 2, tile / 2, r, &nx, &ny)) {
                    *x = mx + dx; *y = my + dy; moved = true;
                    bump = (su_bump){ true, nx, ny, -1 };
                }
            }
            int cell = j * su_p.w + i;
            for (int k = su_p.cells[cell]; k < su_p.cells[cell + 1]; k++) {
                const su_thing *t = &su_p.things[k];
                const su_def *d = &su_p.defs[t->obj];
                if (!d->solid || su_thing_hidden(k)) continue;
                fx dx = *x - su_fx(t->x), dy = *y - su_fx(t->y);
                if (d->solid == 1) {
                    fx need = r + su_fx(d->solid_a);
                    if (su_abs(dx) >= need || su_abs(dy) >= need) continue;
                    fx far = su_len(dx, dy);
                    if (far >= need) continue;
                    if (far) { nx = su_div(dx, far); ny = su_div(dy, far); } else { nx = FX(1); ny = 0; }
                    *x = su_fx(t->x) + su_mul(nx, need); *y = su_fx(t->y) + su_mul(ny, need);
                } else {
                    su_ang a = (su_ang)(t->turn << 8);
                    int c = su_cos14(a), s = su_sin14(a);
                    fx u = (fx)(((int64_t)dx * c + (int64_t)dy * s) >> 14), v = (fx)((-(int64_t)dx * s + (int64_t)dy * c) >> 14), p, q;
                    if (!out_of_box(&u, &v, su_fx(d->solid_a), su_fx(d->solid_b), r, &p, &q)) continue;
                    *x = su_fx(t->x) + (fx)(((int64_t)u * c - (int64_t)v * s) >> 14); *y = su_fx(t->y) + (fx)(((int64_t)u * s + (int64_t)v * c) >> 14);
                    nx = (fx)(((int64_t)p * c - (int64_t)q * s) >> 14); ny = (fx)(((int64_t)p * s + (int64_t)q * c) >> 14);
                }
                moved = true;
                bump = (su_bump){ true, nx, ny, k };
            }
        }
        if (!moved) break;
    }
    return bump;
}
