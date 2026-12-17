// The other cars, which keep to the lanes drawn in town.txt, and the driver --bench uses.
#include <string.h>
#include "night_post.h"

enum { CARS = 6 };
typedef struct { fx x, y; int cx, cy, dir, kind, wait; su_ang heading; } car_t;      // it drives to the middle of cell cx, cy
static const struct { uint8_t obj, paint, half; } KINDS[CARS] = { { OBJ_BUS, 0, 17 }, { OBJ_CAR, 1, 9 }, { OBJ_TRUCK, 0, 10 }, { OBJ_TAXI, 0, 10 }, { OBJ_CAR, 0, 9 }, { OBJ_TRUCK, 1, 10 } };
static car_t cars[CARS];
static int count;
static const int8_t DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };                   // north, east, south, west
static fx middle(int c) { return su_fx(c * SU_TILE + SU_TILE / 2); }

static bool may_go(int x, int y, int dir) {
    int c = su_cell(x, y);
    return c == '+' || c == "^>v<"[dir] || ((c == 'c' || c == 'S') && su_cell(x + DX[dir], y + DY[dir]) == "^>v<"[dir]);
}

static void choose(car_t *c) {
    int ways[3], n = 0;
    const int turns[3] = { 0, 1, 3 };
    for (int i = 0; i < 3; i++) { int d = (c->dir + turns[i]) & 3; if (may_go(c->cx + DX[d], c->cy + DY[d], d)) ways[n++] = d; }
    c->dir = n ? ways[su_range(0, n - 1)] : (c->dir + 2) & 3;      // a dead end: turn round
    c->cx += DX[c->dir]; c->cy += DY[c->dir];
}

void traffic_start(void) {
    su_mark m;
    for (count = 0; count < CARS && su_mark_find(MARK_TRAFFIC, count, &m); count++) {
        car_t *c = &cars[count];
        *c = (car_t){ .x = su_fx(m.x), .y = su_fx(m.y), .cx = m.x >> 5, .cy = m.y >> 5, .kind = count };
        for (int d = 0; d < 4; d++) if (su_cell(c->cx + DX[d], c->cy + DY[d]) == "^>v<"[d]) c->dir = d;
        c->heading = (su_ang)(c->dir << 14);
        c->cx += DX[c->dir]; c->cy += DY[c->dir];
    }
}

static bool blocked(const car_t *c, fx x, fx y) {
    const fx far = su_fx(KINDS[c->kind].half + 26), px = c->x + su_ahead_x(c->heading, far), py = c->y + su_ahead_y(c->heading, far);
    return su_touch(px, py, x, y, 24);
}

void traffic_tick(void) {
    for (int i = 0; i < count; i++) {
        car_t *c = &cars[i];
        bool stop = blocked(c, van.x, van.y);
        for (int k = 0; k < count; k++) if (k != i && blocked(c, cars[k].x, cars[k].y)) stop = true;
        c->wait = stop ? c->wait + 1 : 0;
        if (stop && c->wait < 150) continue;                        // after 2.5 seconds squeeze past, or two cars wait for ever
        fx dx = middle(c->cx) - c->x, dy = middle(c->cy) - c->y;
        if (su_abs(dx) < FX(6) && su_abs(dy) < FX(6)) { choose(c); dx = middle(c->cx) - c->x; dy = middle(c->cy) - c->y; }
        int turn = su_turn_to(c->heading, su_toward(dx, dy));
        c->heading = (su_ang)(c->heading + su_clamp(turn, -SU_DEG(4), SU_DEG(4)));
        fx len = su_len(dx, dy);
        if (len) { c->x += su_mul(su_div(dx, len), FX(0.6)); c->y += su_mul(su_div(dy, len), FX(0.6)); }
    }
}

void traffic_draw(int dark) {
    for (int i = 0; i < count; i++) {
        const car_t *c = &cars[i];
        int sx, sy;
        if (!su_project(c->x, c->y, 0, &sx, &sy)) continue;
        su_draw(KINDS[c->kind].obj, KINDS[c->kind].paint, c->x, c->y, 0, c->heading, 0, SU_PLAIN);
        const int nose = KINDS[c->kind].half + 8;
        if (dark) su_beam(c->x + su_ahead_x(c->heading, su_fx(nose)), c->y + su_ahead_y(c->heading, su_fx(nose)), c->heading, 70, dark * 13);
    }
}

bool traffic_push(fx *x, fx *y, int radius) {
    for (int i = 0; i < count; i++) for (int end = -1; end <= 1; end += 2) {       // a car is two circles, front and back
        fx cx = cars[i].x + su_ahead_x(cars[i].heading, su_fx(KINDS[cars[i].kind].half) * end), cy = cars[i].y + su_ahead_y(cars[i].heading, su_fx(KINDS[cars[i].kind].half) * end), need = su_fx(radius + 11);
        if (!su_touch(*x, *y, cx, cy, radius + 11)) continue;
        fx dx = *x - cx, dy = *y - cy, far = su_len(dx, dy);
        if (!far) { dx = far = FX(1); dy = 0; }
        *x = cx + su_mul(su_div(dx, far), need); *y = cy + su_mul(su_div(dy, far), need);
        return true;
    }
    return false;
}

// ---- the stand-in driver: how far every cell is from the door, then downhill ------------------------------------
static uint16_t far_to[40 * 40];
static int for_x = -1, for_y;

static const char SOLID[] = "~BNKTVbUfGHiLCMPR";
static int price(int x, int y) {
    int c = su_cell(x, y);
    if (!c || strchr(SOLID, c)) return 0;
    if (strchr("^v<>+Sc", c)) return 2;
    int p = 6;
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        int n = su_cell(x + i, y + j);
        if (n && strchr("BNKHT", n)) return 40;                     // a house is wider than its cell: its corners reach in here
        if (n && strchr(SOLID, n)) p = 12;
    }
    return p;
}

// One cell on toward `dir`. Against the lane is dear: that is where the other cars come from.
static int step_price(int x, int y, int dir) {
    int p = price(x, y), c = su_cell(x, y);
    return p && c && c == "v<^>"[dir] ? p + 12 : p;
}

static void survey(int tx, int ty) {
    const int w = su_level_w(), h = su_level_h();
    memset(far_to, 0xff, sizeof far_to);
    far_to[ty * w + tx] = 0;
    for (bool more = true; more;) {
        more = false;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            if (!price(x, y)) continue;
            for (int d = 0; d < 4; d++) {
                int nx = x + DX[d], ny = y + DY[d];
                if (nx < 0 || ny < 0 || nx >= w || ny >= h || far_to[ny * w + nx] == 0xffff) continue;
                int v = far_to[ny * w + nx] + step_price(x, y, d);
                if (v < far_to[y * w + x]) { far_to[y * w + x] = (uint16_t)v; more = true; }
            }
        }
    }
    for_x = tx; for_y = ty;
}

void drive_for_me(bool key[SU_KEYS]) {
    int tx = van_target_x >> 5, ty = van_target_y >> 5, w = su_level_w(), h = su_level_h();
    if (tx != for_x || ty != for_y) survey(tx, ty);
    int x = su_clamp(su_int(van.x) >> 5, 0, w - 1), y = su_clamp(su_int(van.y) >> 5, 0, h - 1);
    for (int step = 0, way = -1; step < 2; step++) {
        int bx = x, by = y, best = 0xffff, to = -1;
        if (x == tx && y == ty) break;
        for (int d = 0; d < 4; d++) { int nx = x + DX[d], ny = y + DY[d]; if (nx < 0 || ny < 0 || nx >= w || ny >= h || far_to[ny * w + nx] == 0xffff) continue; int v = far_to[ny * w + nx] + step_price(x, y, d); if (v < best) { best = v; bx = nx; by = ny; to = d; } }
        if (step && to != way) break;                               // round a corner one cell at a time
        x = bx; y = by; way = to;
    }
    int turn = su_turn_to(van.heading, su_toward(middle(x) - van.x, middle(y) - van.y));
    bool sharp = su_abs(turn) > SU_DEG(50), slow = false;
    for (int i = 0; i < count; i++) if (su_touch(van.x + su_ahead_x(van.heading, FX(38)), van.y + su_ahead_y(van.heading, FX(38)), cars[i].x, cars[i].y, 26) && cars[i].wait < 200) slow = true;
    // Wedged between a tree and a lamp it would roll back and forth for ever: after two seconds in one place it turns the
    // wheel hard for one, to the other side each time.
    static fx at_x, at_y; static int stuck, side;
    if (slow || su_len(van.x - at_x, van.y - at_y) > FX(24)) { at_x = van.x; at_y = van.y; stuck = 0; }
    if (++stuck > 130) { key[side ? SU_UP : SU_DOWN] = true; if (stuck > 190) { stuck = 0; side = !side; } return; }
    if (((sharp && van.speed > FX(1)) || (slow && van.speed > 0)) && van.back == 0) key[SU_OK] = true;
    else if (turn < -SU_DEG(11)) key[SU_UP] = true;
    else if (turn > SU_DEG(11)) key[SU_DOWN] = true;
}
