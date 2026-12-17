// The engine's own tests, on the template's pack. Built with the address and undefined-behaviour sanitizers.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pack.h"
#include "su_internal.h"

static int bad;
#define CHECK(x) do { if (!(x)) { printf("FAIL  %s:%d  %s\n", __FILE__, __LINE__, #x); bad++; } } while (0)

// ---- a game and a port for the tests ----
static int hits, clicks, holds, ticked; static bool seen_down; static su_input seen;
static void g_start(int s) { (void)s; su_level_open(0); }
static void g_tick(const su_input *in) { ticked++; seen = *in; seen_down = in->down[SU_OK]; hits += in->hit[SU_OK]; clicks += in->click[SU_OK]; holds += in->hold[SU_OK]; }
static void g_draw(void) { su_world(); }
const su_game game = { .id = "test", .title = "Test", .idle_secs = 2, .start = g_start, .tick = g_tick, .draw = g_draw };
static uint8_t store[1024], set[1024]; static size_t stored, set_size; static int sets;      // the game's save, and the settings beside it
bool su_port_store(const char *n, const void *d, size_t s) {
    if (strcmp(n, "test")) { CHECK(!strcmp(n, "test.s")); memcpy(set, d, s); set_size = s; sets++; } else { memcpy(store, d, s); stored = s; }
    return true;
}
size_t su_port_fetch(const char *n, void *d, size_t s) {
    const bool game_s = !strcmp(n, "test"); const size_t have = game_s ? stored : set_size;
    if (have > s) return 0;
    memcpy(d, game_s ? store : set, have); return have;
}

static void numbers(void) {
    for (int a = 0; a < 65536; a += 37) {
        double r = a * 2 * M_PI / 65536;
        CHECK(fabs(su_sin14((su_ang)a) - 16384 * sin(r)) < 60);
        fx x = su_ahead_x((su_ang)a, FX(50)), y = su_ahead_y((su_ang)a, FX(50));
        CHECK(abs(su_turn_to((su_ang)a, su_toward(x, y))) < SU_DEG(0.6));
        CHECK(abs(su_len(x, y) - FX(50)) < FX(0.3));
    }
    CHECK(su_ahead_y(0, FX(1)) == -FX(1) && su_ahead_x(SU_DEG(90), FX(1)) == FX(1));
    CHECK(su_sqrt(0) == 0 && su_sqrt(99) == 9 && su_sqrt(4294836225u) == 65535);
    CHECK(abs(su_len(FX(3000), FX(4000)) - FX(5000)) < FX(2) && abs(su_len(300, 400) - 500) < 4);
    for (int i = 0; i < 1000; i++) { int n = su_range(-3, 5); CHECK(n >= -3 && n <= 5); }
}

static void keys(void) {
    su_filter f = { -1, -1, 0 };
    int t = 0; while (su_filter_tick(&f, SU_UP, 10) < 0) t += 10;
    CHECK(t == 30);                                                  // counts on the fourth 10 ms reading
    for (int i = 0; i < 10; i++) CHECK(su_filter_tick(&f, i % 2 ? -1 : SU_DOWN, 10) == SU_UP);    // a shaky contact is not another key
    su_filter_tick(&f, SU_UP, 10);
    t = 0; while (su_filter_tick(&f, -1, 10) >= 0) t += 10;
    CHECK(t == 110);

    bool up[SU_KEYS] = { 0 }, ok[SU_KEYS] = { 0, 0, 1 };
    su_boot(1, 0); hits = clicks = holds = 0;
    for (int i = 0; i < 10; i++) su_step(ok);
    su_step(up); CHECK(hits == 1 && clicks == 1 && holds == 0);
    for (int i = 0; i < 60; i++) su_step(ok);
    su_step(up); CHECK(hits == 2 && clicks == 1 && holds == 1);
    // The screen goes off when idle, time stops, and the key that wakes it does nothing else.
    for (int i = 0; i < 130; i++) su_step(up);
    CHECK(!su_render());
    int was = ticked; for (int i = 0; i < 10; i++) su_step(up);
    CHECK(ticked == was);
    for (int i = 0; i < 5; i++) su_step(ok);
    CHECK(hits == 2 && su_render());
    su_step(up); su_step(up); su_step(ok); CHECK(hits == 3 && seen_down);
}

static uint32_t clock_ms;
static void up_of(double x, double y, double v[3]) { x *= M_PI / 180; y *= M_PI / 180; v[0] = -sin(x); v[1] = -cos(x) * sin(y); v[2] = cos(x) * cos(y); }
static bool gyro; static double bias[3];
// Degrees: right edge down, top edge down. The device turns there within `ticks` / 4 and then holds still.
static void lean(int ticks, double x, double y) {
    static double ax, ay; const double fx0 = ax, fy0 = ay; const int move = ticks / 4 ? ticks / 4 : 1;
    const bool none[SU_KEYS] = { 0 };
    for (int i = 0; i < ticks; i++) {
        double a[3], b[3], k = i + 1 >= move ? 1 : (double)(i + 1) / move;
        up_of(ax, ay, a); ax = fx0 + (x - fx0) * k; ay = fy0 + (y - fy0) * k; up_of(ax, ay, b);
        clock_ms += 17;
        int pull[3], spin[3];
        for (int n = 0; n < 3; n++) {
            const int p = (n + 1) % 3, q = (n + 2) % 3;
            pull[n] = (int)(8192 * b[n]); spin[n] = (int)(64 * (bias[n] + ((b[p] - a[p]) * b[q] - (b[q] - a[q]) * b[p]) * 180 / M_PI / 0.017));
        }
        su_feel(clock_ms, pull, gyro ? spin : NULL);
        su_awake(); su_step(none);
    }
}
static void still(int ticks) { const bool none[SU_KEYS] = { 0 }; for (int i = 0; i < ticks; i++) { clock_ms += 17; su_awake(); su_step(none); } }
static void tilts(void) {
    su_boot(1, 0);
    still(5); CHECK(!seen.can_tilt && !su_tilt_center());            // a Standard model
    for (int g = 0; g < 2; g++) for (int grip = 0; grip <= 80; grip += 40) {
        gyro = g; bias[0] = 5; bias[1] = -7; bias[2] = 3;            // a gyroscope that shows turning at rest
        su_boot(1, 0); lean(8, 3, grip); CHECK(seen.can_tilt && seen.tilt == SU_TILT_OFF && su_tilt_center());
        lean(6, 3, grip); CHECK(seen.tilt == SU_TILT_STEADY && !seen.tilt_x);
        lean(20, 3, grip); CHECK(seen.tilt == SU_TILT_READY && !su_abs(seen.tilt_x) && su_abs(seen.tilt_y) < 2);
        lean(40, 18, grip); CHECK(su_abs(seen.tilt_x - 50) <= 2 && su_abs(seen.tilt_y) <= 2);
        lean(400, 18, grip); CHECK(su_abs(seen.tilt_x - 50) <= 2 && su_abs(seen.tilt_y) <= 2);        // held for seven seconds it stays
        lean(40, -27, grip); CHECK(su_abs(seen.tilt_x + 100) <= 2);
        lean(40, 3, grip + 15); CHECK(su_abs(seen.tilt_x) <= 2 && su_abs(seen.tilt_y - 50) <= 2);
    }
    // One jolt while the grip is learned is forgiven.
    su_boot(1, 0); gyro = false; lean(8, 3, 40); su_tilt_center(); lean(4, 3, 40);
    clock_ms += 17; su_feel(clock_ms, (const int[]){ -4096, -4000, 5800 }, NULL); lean(24, 3, 40); CHECK(seen.tilt == SU_TILT_READY && !seen.tilt_x);
    // The gyroscope answers within a tick, and is believed while a push of the hand upsets the accelerometer.
    gyro = true; su_boot(1, 0); lean(8, 0, 40); su_tilt_center(); lean(24, 0, 40); lean(4, 15, 40); CHECK(su_abs(seen.tilt_x - 50) <= 5);
    for (int i = 0; i < 6; i++) { clock_ms += 17; su_feel(clock_ms, (const int[]){ 3000, -4600, 6200 }, (const int[]){ 320, -448, 192 }); still(1); clock_ms -= 17; }
    CHECK(seen.tilt_x > 20);                                         // a sideways shove of 0.4 g for a tenth of a second
    lean(240, 15, 40); CHECK(su_abs(seen.tilt_x - 50) <= 2);         // and then it finds its way back
    lean(60, 0, 40);
    for (int i = 0; i < 10; i++) { clock_ms += 17; su_feel(clock_ms, (const int[]){ -20000, 0, 0 }, (const int[]){ 320, -448, 192 }); still(1); }       // a hard shake is not a lean
    CHECK(su_abs(seen.tilt_x) <= 2);
    still(40); CHECK(seen.tilt == SU_TILT_OFF && !seen.can_tilt);    // the sensor went away ...
    lean(30, 0, 40); CHECK(seen.tilt == SU_TILT_OFF && seen.can_tilt);   // ... and is back: the player chooses
    CHECK(su_tilt_center());
    for (int i = 0; i < 70; i++) { lean(2, i % 2 ? 20 : -20, 40); CHECK(seen.tilt != SU_TILT_READY); lean(2, i % 2 ? 5 : -5, 40); }
    CHECK(seen.tilt == SU_TILT_OFF);                                 // never held still
}

static void sway(void) {
    su_sway s = { 0 }; su_pose p = { 0 };
    su_boot(1, 0);
    #define FOLLOW(n, x, y) for (int i = 0; i < (n); i++) { lean(1, x, y); su_sway_tick(&s, &seen); }
    FOLLOW(60, 0, 40); CHECK(seen.tilt == SU_TILT_READY);            // it asks for the grip by itself
    su_sway_pose(&s, &p); CHECK(!p.pitch && !p.roll && !p.heading);
    FOLLOW(90, 18, 40);                                              // the right side lowered, and it faces north: its right side goes down
    su_sway_pose(&s, &p); CHECK(p.roll > SU_DEG(9) && su_turn_to(0, p.heading) > SU_DEG(20));
    su_sway at = s; at.at[2] = 0; p = (su_pose){ .heading = SU_DEG(180) }; su_sway_pose(&at, &p); CHECK(p.roll < -SU_DEG(9) && su_abs(p.pitch) < SU_DEG(2));
    p = (su_pose){ .heading = SU_DEG(90) }; su_sway_pose(&at, &p); CHECK(p.pitch < -SU_DEG(9) && su_abs(p.roll) < SU_DEG(2));       // facing that way its nose does
    int most = 0; FOLLOW(90, -90, 40); for (int k = 0; k < 2; k++) if (su_abs(s.at[k]) > most) most = su_abs(s.at[k]);
    CHECK(most < SU_DEG(24) * 16);                                   // never over on its side
    for (int i = 0; i < 120; i++) { still(1); su_sway_tick(&s, &seen); }       // the sensor went away: back to rest
    p = (su_pose){ 0 }; su_sway_pose(&s, &p); CHECK(su_abs(p.roll) < SU_DEG(1) && su_abs(p.pitch) < SU_DEG(1));
    FOLLOW(90, 0, 40); CHECK(seen.tilt == SU_TILT_READY);            // and is back: it tries again
}

static bool tap(su_key k, int ticks) {
    bool left = false;
    for (int i = 0; i < ticks + 1; i++) { bool raw[SU_KEYS] = { 0 }; raw[k] = i < ticks; su_step(raw); left |= su_settings_tick(&seen); su_clear(SU_BLACK); su_settings_draw(); }
    return left;
}
static void settings(void) {
    static const char *const names[] = { "一", "二", "三" };
    int picked = 1; const su_choice more[] = { { "石", names, 3, &picked } };
    set_size = 0; sets = 0; su_boot(1, 0);
    CHECK(su_volume_now() == 70 && su_light_now() == 80 && su_idle_now() == 2);      // the game's own time, until the player chooses
    su_settings_open(more, 1);
    tap(SU_UP, 5); CHECK(tap(SU_OK, 5) && !sets);                    // "back" is above the first row. Nothing changed, nothing is written
    su_settings_open(more, 1);
    tap(SU_OK, 5); tap(SU_UP, 5); CHECK(su_volume_now() == 80);
    tap(SU_UP, 90); CHECK(su_volume_now() == 100); tap(SU_DOWN, 200); CHECK(su_volume_now() == 0); tap(SU_UP, 5); tap(SU_OK, 5);
    tap(SU_DOWN, 5); tap(SU_OK, 5); tap(SU_DOWN, 200); CHECK(su_light_now() == 10); tap(SU_UP, 5); tap(SU_OK, 5);      // never dark
    tap(SU_DOWN, 5); tap(SU_OK, 5); tap(SU_UP, 5); CHECK(su_idle_now() == 60); for (int i = 0; i < 6; i++) tap(SU_UP, 5); CHECK(su_idle_now() == 0); tap(SU_DOWN, 5); CHECK(su_idle_now() == 300); tap(SU_OK, 5);
    tap(SU_DOWN, 5); tap(SU_OK, 5); tap(SU_UP, 5); tap(SU_UP, 5); CHECK(picked == 0);      // round and round
    CHECK(!sets && tap(SU_OK, 40) && sets == 1);                     // a long press leaves from anywhere, and saves once
    su_boot(1, 0); CHECK(su_volume_now() == 10 && su_light_now() == 20 && su_idle_now() == 300);
    set[set_size - 1] ^= 1; su_boot(1, 0); CHECK(su_volume_now() == 70 && su_light_now() == 80);      // a damaged save counts as none
    set_size = 0; su_boot(1, 0); su_count.missing_letters = 0;
}

static void saves(void) {
    struct { int a, b; } in = { 7, -9 }, out = { 0 };
    CHECK(!su_load(1, &out, sizeof out));
    CHECK(su_save(1, &in, sizeof in) && su_load(1, &out, sizeof out) && out.a == 7 && out.b == -9);
    CHECK(!su_load(2, &out, sizeof out)); CHECK(!su_load(1, &out, 4));
    for (size_t i = 0; i < stored; i++) { store[i] ^= 4; CHECK(!su_load(1, &out, sizeof out)); store[i] ^= 4; }
    char big[600] = { 0 }; CHECK(!su_save(1, big, sizeof big));
}

static void walls(void) {
    su_level_open(0); su_seed(5);
    for (int n = 0; n < 4000; n++) {
        fx x = su_fx(su_range(-40, su_level_w() * 32 + 40)), y = su_fx(su_range(-40, su_level_h() * 32 + 40));
        for (int i = 0; i < 6; i++) su_slide(&x, &y, 6);
        CHECK(su_int(x) >= 5 && su_int(y) >= 5 && su_int(x) <= su_level_w() * 32 - 5 && su_int(y) <= su_level_h() * 32 - 5);
    }
    for (int i = 0; i < su_thing_count(); i++) {
        const su_thing *t = su_thing_at(i); const su_def *d = su_def_of(t->obj);
        if (d->solid != 1 || t->x < 64 || t->y < 64 || t->x > su_level_w() * 32 - 64 || t->y > su_level_h() * 32 - 64) continue;
        fx x = su_fx(t->x) + 9, y = su_fx(t->y); su_bump b = su_slide(&x, &y, 6);
        CHECK(b.hit && !su_touch(x, y, su_fx(t->x), su_fx(t->y), d->solid_a + 5));
        su_thing_hide(i, true); x = su_fx(t->x); y = su_fx(t->y); CHECK(!su_slide(&x, &y, 2).hit); su_thing_hide(i, false);
    }
}

// The picture is right whatever the camera does, and nothing is written outside it.
static void pictures(void) {
    static uint16_t rows[SU_PX_W * 16];
    su_level_open(0); su_seed(9);
    for (int n = 0; n < 1500; n++) {
        su_cam.x = su_fx(su_range(-300, su_level_w() * 32 + 300)); su_cam.y = su_fx(su_range(-300, su_level_h() * 32 + 300));
        su_cam.shake = su_range(0, 5); su_cam.clear = n & 1; su_wind_tick = (int)(su_rand() & 0xffffff);
        su_sky(su_range(0, 15), su_rand() & 0xffffff, su_rand() & 0xffffff);
        su_puff(su_cam.x, su_cam.y, 5, 3, SU_GOLD, FX(1), 30, 5); su_bits_tick();
        su_world();
        su_pose odd = { su_cam.x + su_fx(su_range(-90, 90)), su_cam.y + su_fx(su_range(-160, 90)), su_fx(su_range(0, 120)), (su_ang)su_rand(), su_range(-32768, 32767), su_range(-32768, 32767) };
        su_draw_pose(OBJ_HERO, 0, &odd, n, SU_PLAIN);
        for (int k = 0; k < 6; k++) su_draw(su_range(0, OBJ_LANTERN), su_range(0, 1), su_cam.x + su_fx(su_range(-90, 90)), su_cam.y + su_fx(su_range(-160, 90)), su_fx(su_range(0, 100)), (su_ang)su_rand(), (int)(su_rand() & 15), (int)(su_rand() & 7));
        su_glow(su_cam.x, su_cam.y, 0, su_range(1, 250), 240); su_beam(su_cam.x, su_cam.y, (su_ang)su_rand(), 150, 240); su_rain(60);
        su_text(su_range(-40, 130), su_range(-20, 170), SU_WHITE, "都找到了 Ag"); su_small(su_range(-40, 130), su_range(-10, 170), SU_WHITE, "12.5"); su_panel(su_range(-50, 100), su_range(-50, 150), 60, 40);
        su_arrow(su_range(-9, 130), su_range(-9, 170), 8, (su_ang)su_rand(), SU_RED);
        for (int y = 0; y < SU_PX_H; y += 16) {
            su_scan(y, 16, rows);
            for (int j = 0; j < 16; j++) for (int x = 0; x < SU_PX_W; x++) {       // outside the round glass all is black
                int at = y + j, dx = x < 30 ? 30 - x : x > 209 ? x - 209 : 0, dy = at < 30 ? 30 - at : at > 289 ? at - 289 : 0;
                if (dx && dy && dx * dx + dy * dy > 900) CHECK(!rows[j * SU_PX_W + x]);
            }
        }
    }
    CHECK(!su_count.missing_letters);
    su_text(0, 0, SU_WHITE, "\xe9\xbe\x98\xff\xe4"); CHECK(su_count.missing_letters);      // a letter not in the pack, then broken UTF-8
}

// Heights alone decide what is in front, so the order things are drawn in must not matter.
static uint8_t first[SU_PX_H][SU_PX_W], colours[SU_PX_H][SU_PX_W];
static void order(void) {
    su_level_open(0);
    for (int turn = 0; turn < 16; turn++) {
        su_cam.x = su_fx(su_level_w() * 16); su_cam.y = su_fx(su_level_h() * 16);
        const su_ang a = (su_ang)(turn * 4096); fx ax = su_cam.x + su_ahead_x(a, FX(9)), ay = su_cam.y + su_ahead_y(a, FX(9));
        su_world(); memcpy(colours, su_hb, sizeof colours);
        su_draw(OBJ_HERO, 0, ax, ay, 0, 0, 0, SU_NO_SHADOW | SU_STIFF); su_draw(OBJ_HERO, 1, su_cam.x, su_cam.y, 0, a, 3, SU_NO_SHADOW | SU_STIFF); memcpy(first, su_hb, sizeof first);
        CHECK(memcmp(first, colours, sizeof first));
        su_world(); su_draw(OBJ_HERO, 1, su_cam.x, su_cam.y, 0, a, 3, SU_NO_SHADOW | SU_STIFF); su_draw(OBJ_HERO, 0, ax, ay, 0, 0, 0, SU_NO_SHADOW | SU_STIFF);
        CHECK(!memcmp(first, su_hb, sizeof first));
        int sx, sy; su_project(su_cam.x, su_cam.y, 0, &sx, &sy); CHECK(sx >= 0 && sy >= 0 && sx < SU_W && sy < SU_H);
        int nx, ny; su_project(su_cam.x, su_cam.y - FX(20), 0, &nx, &ny); CHECK(ny < sy - 8 && nx == sx);              // north is up
        su_project(su_cam.x, su_cam.y, 20, &nx, &ny); CHECK(ny <= sy - 14 && ny >= sy - 17 && nx == sx);               // and so is height
    }
}

// Ground drawn behind the picture that is going out is the ground drawn in one go, unless the camera has moved.
static void ahead(void) {
    su_level_open(0); su_seed(3);
    for (int n = 0; n < 60; n++) {
        su_cam.x = su_fx(su_range(0, su_level_w() * 32)); su_cam.y = su_fx(su_range(0, su_level_h() * 32)); su_wind_tick = n * 50;
        su_world(); memcpy(first, su_hb, sizeof first); memcpy(colours, su_fb, sizeof colours); const uint32_t blades = su_count.blades; CHECK(blades);
        memset(su_fb, 7, sizeof su_fb); memset(su_hb, 9, sizeof su_hb);
        for (int y = 16; y <= SU_PX_H - n % 5 * 64; y += 16) su_ahead(y);
        su_world(); CHECK(!memcmp(first, su_hb, sizeof first) && !memcmp(colours, su_fb, sizeof colours));
        CHECK(su_count.blades == blades);
        fx keep = su_cam.x; su_cam.x = su_fx(su_range(0, su_level_w() * 32)); for (int y = 16; y <= 160; y += 16) su_ahead(y);
        su_cam.x = keep; su_world(); CHECK(!memcmp(first, su_hb, sizeof first) && !memcmp(colours, su_fb, sizeof colours));
    }
}

static void land(void) {
    su_level_open(0); fx low = INT32_MAX, high = 0;
    const int w = su_level_w() * 32, h = su_level_h() * 32;
    for (int y = -40; y < h + 40; y += 3) for (int x = -40; x < w + 40; x += 3) {
        fx z = su_ground(su_fx(x), su_fx(y)); if (z < low) low = z; if (z > high) high = z;
        CHECK(su_abs(su_ground(su_fx(x) + FX(1), su_fx(y)) - z) < FX(1));                  // no cliffs, inside or past the edge
    }
    CHECK(low >= 0 && high > low + FX(6));
    su_pose p = { su_fx(w / 2), su_fx(h / 2), 0, 0, 0, 0 };                              // up one way is down the other
    for (int i = 0; i < 50; i++) { p.x = su_fx(su_range(40, w - 40)); p.y = su_fx(su_range(40, h - 40)); p.heading = (su_ang)su_rand(); su_lie(OBJ_HERO, &p); int a = p.pitch, b = p.roll; p.heading += 32768; su_lie(OBJ_HERO, &p); CHECK(su_abs(a + p.pitch) < 60 && su_abs(b + p.roll) < 60); }
}

static int pitch(const int16_t *p, int n) { int c = 0; for (int i = 1; i < n; i++) c += p[i - 1] < 0 && p[i] >= 0; return (int)((int64_t)c * SU_RATE / n); }
static void sounds(void) {
    static int16_t p[SU_RATE];
    su_volume(100); su_music(NULL, NULL, NULL);
    for (int i = 0; i < 3; i++) su_render_audio(p, SU_RATE);
    bool silent = true; for (int i = 0; i < SU_RATE; i++) silent &= p[i] == 0; CHECK(silent);
    su_music("t60 w0 o4 l1 a", NULL, NULL); su_render_audio(p, SU_RATE); CHECK(abs(pitch(p, SU_RATE) - 440) < 5);
    su_music("t60 w2 o5 l4 c&c&c&c", NULL, NULL); su_render_audio(p, SU_RATE); CHECK(abs(pitch(p, SU_RATE) - 523) < 5);
    static const char *odd[] = { "", "   ", "t0 l0 o99 c", ">>>>>>>>>>>>> b+", "<<<<<<<<<< c-", "v999 w9 z ? c..&", "r", "l64 c&" };
    for (unsigned i = 0; i < sizeof odd / sizeof *odd; i++) { su_music(odd[i], odd[i], odd[i]); su_render_audio(p, SU_RATE); }
    su_music(NULL, NULL, NULL);
    su_sfx loud[8]; for (int i = 0; i < 8; i++) loud[i] = (su_sfx){ SU_SQUARE, 100, 200, 4000, 900, 0, 0 };
    for (int i = 0; i < 10; i++) su_play(loud, 8);
    su_render_audio(p, SU_RATE);
}

int main(int argc, char **argv) {
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL; if (!f) return 2;
    fseek(f, 0, SEEK_END); size_t n = (size_t)ftell(f); rewind(f);
    uint8_t *d = malloc(n); if (!d || fread(d, 1, n, f) != n) return 2;
    fclose(f);
    CHECK(!su_pack_open(d, n - 1)); d[4] ^= 1; CHECK(!su_pack_open(d, n)); d[4] ^= 1;
    if (!su_pack_open(d, n)) return 2;
    numbers(); keys(); tilts(); sway(); settings(); saves(); walls(); pictures(); order(); ahead(); land(); sounds();
    printf("%s  engine tests\n", bad ? "FAIL" : "PASS");
    free(d);
    return bad != 0;
}
