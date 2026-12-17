// Night Post: six letters to take round a small town before midnight. UP and DOWN steer, the van drives by itself,
// and OK brakes. streets.c has the other cars and the stand-in driver.
#include <stdio.h>
#include <string.h>
#include "night_post.h"

enum { LETTERS = 6, DOORS = 16, FIRST_SECS = 70, MORE_SECS = 15 };
typedef enum { TITLE, PLAY, PAUSE, OVER } page;
typedef struct { uint16_t best; uint8_t tilt, quiet; } record;      // best: seconds left

van_t van;
int van_target_x, van_target_y;
static page now;
static record saved;
static su_menu menu;
static su_mark doors[DOORS];
static int door_count, order[DOORS], delivered, secs_left, bumps, scene, said, pinned;
static int32_t time_left;                                          // ticks
static bool won, new_best, leaning, steady;                                // leaning: this drive is steered by tilting
static const char *notice; static int notice_left, lost_tilt;

static const su_sfx sfx_pick[] = { { SU_PULSE, 40, 660, 0, 90, 2, 0 }, { SU_PULSE, 40, 880, 0, 90, 2, 80 }, { SU_PULSE, 40, 1320, 0, 240, 2, 160 } };
static const su_sfx sfx_bump[] = { { SU_NOISE, 70, 400, 0, 160, 0, 0 }, { SU_TRIANGLE, 80, 140, 50, 200, 0, 0 } };
static const su_sfx sfx_move[] = { { SU_SQUARE, 18, 520, 0, 40, 0, 0 } };
static const su_sfx sfx_low[] = { { SU_SQUARE, 30, 980, 0, 60, 0, 0 } };
static const su_sfx sfx_won[] = { { SU_PULSE, 40, 523, 0, 200, 2, 0 }, { SU_PULSE, 40, 659, 0, 200, 2, 140 }, { SU_PULSE, 40, 784, 0, 200, 2, 280 }, { SU_PULSE, 45, 1047, 0, 600, 2, 420 } };
static const su_sfx sfx_lost[] = { { SU_TRIANGLE, 70, 392, 370, 260, 4, 0 }, { SU_TRIANGLE, 70, 294, 220, 600, 4, 260 } };

static void song(bool on) {
    if (!on) { su_music(NULL, NULL, NULL); return; }
    su_music("t104 l8 v26 w1 o4 e g b4 a g e4 d e g4 e d < b4 > c e g4 f+ e d4 < b > d e2. r4",
             "t104 l8 v40 w2 o2 e b e b c g c g a > e < a > e < b > f+ < b > f+ < c g c g d a d a e b e b e b e b",
             "t104 l8 v9 w4 o4 r c16 r16 r c16 r16");
}

static void aim(void) {
    const su_mark *d = &doors[order[delivered % door_count]];
    van_target_x = d->x; van_target_y = d->y;
}

static void begin(void) {
    su_level_open(LEVEL_TOWN);
    su_mark at = { 0 };
    su_mark_find(MARK_START, 0, &at);
    van = (van_t){ .x = su_fx(at.x), .y = su_fx(at.y), .heading = at.heading };
    for (door_count = 0; door_count < DOORS && su_mark_find(MARK_DOOR, door_count, &doors[door_count]); door_count++) order[door_count] = door_count;
    for (int i = door_count - 1; i > 0; i--) { int j = su_range(0, i), t = order[i]; order[i] = order[j]; order[j] = t; }
    // Not the next-door letter first: the start should be a drive.
    if (su_touch(van.x, van.y, su_fx(doors[order[0]].x), su_fx(doors[order[0]].y), 200)) { int t = order[0]; order[0] = order[door_count - 1]; order[door_count - 1] = t; }
    delivered = bumps = pinned = 0; won = new_best = false;
    time_left = (scene == 2 ? 3 : FIRST_SECS) * SU_TICK_HZ; said = 0;
    traffic_start();
    aim();
}

static void go(page to) {
    now = to;
    menu = (su_menu){ .at = 0, .count = to == OVER ? 2 : 3 };
    if (to != PLAY) su_hum(SU_PULSE, 0, 0);
}

static void say(const char *what) { notice = what; notice_left = 150; }

// Into the streets. Tilting first learns how the device is held, so it starts again after every stop.
static void drive_on(void) {
    leaning = saved.tilt && su_tilt_center();
    if (saved.tilt && !leaning) say("没有体感，用按键");
    go(PLAY);
}

static void finish(bool good) {
    won = good; secs_left = time_left / SU_TICK_HZ;
    if (good && secs_left > saved.best) { saved.best = (uint16_t)secs_left; new_best = true; su_save(1, &saved, sizeof saved); }
    song(false);
    if (good) SU_PLAY(sfx_won); else SU_PLAY(sfx_lost);
    go(OVER);
}

static void start(int which) {
    scene = which;
    if (!su_load(1, &saved, sizeof saved)) saved = (record){ 0 };
    su_volume(saved.quiet ? 0 : 70);
    begin(); song(true); go(TITLE);
    if (scene == 1) { delivered = LETTERS; time_left = 31 * SU_TICK_HZ; finish(true); }
    if (scene == 2) go(PLAY);
    if (scene == 3) { go(PLAY); go(PAUSE); }
    if (scene == 4 || scene == 5) saved.tilt = 1;                    // steered by tilting; in 5 the sensor fails on the way
}

static void drive(const su_input *in) {
    int steer = 0;                                                  // -100..100
    if (leaning) steer = su_abs(in->tilt_x) < 8 ? 0 : su_clamp(in->tilt_x * 2, -100, 100);
    else steer = in->down[SU_DOWN] ? 100 : in->down[SU_UP] ? -100 : 0;

    int cell = su_cell(su_int(van.x) >> 5, su_int(van.y) >> 5);
    bool road = strchr("^v<>+Sc_D", cell) && cell;
    fx top = road ? FX(1.75) : FX(0.95);
    if (van.back > 0) { van.back--; van.speed = -FX(0.75); }
    else if (in->down[SU_OK]) van.speed = van.speed > FX(0.07) ? van.speed - FX(0.07) : 0;
    else if (van.speed < top) van.speed += FX(0.022);
    else van.speed -= FX(0.04);

    // Full steering from a walking pace on, so braking makes the circle smaller: 44 px wide at top speed, 20 when slow.
    // Rolling back from a bump the nose still goes the way that is pressed: holding the key gets round what was hit.
    fx pace = su_abs(van.speed);
    int rate = (int)((int64_t)SU_DEG(2.3) * steer / 100 * (pace > FX(0.7) ? FX(0.7) : pace) / FX(0.7));
    van.heading = (su_ang)(van.heading + rate);
    const fx was_x = van.x, was_y = van.y;
    van.x += su_ahead_x(van.heading, van.speed); van.y += su_ahead_y(van.heading, van.speed);

    su_bump b = su_slide(&van.x, &van.y, 12);
    bool car = traffic_push(&van.x, &van.y, 12);
    // Wedged between two things it would rub along for ever: after half a second without getting anywhere it backs out.
    pinned = (b.hit || car) && van.back == 0 && pace > FX(0.2) && su_len(van.x - was_x, van.y - was_y) < pace / 4 ? pinned + 1 : 0;
    if (pinned > SU_TICK_HZ / 2) { van.back = 40; pinned = 0; }
    if ((b.hit || car) && van.back == 0) {
        fx ahead = -(su_mul(b.nx, su_ahead_x(van.heading, FX(1))) + su_mul(b.ny, su_ahead_y(van.heading, FX(1))));
        if (van.speed > FX(0.5) && ahead <= FX(0.85) && !car) van.speed -= FX(0.05);      // a glancing blow slides along
        else if (van.speed > FX(0.5)) {
            if (van.speed > FX(0.9)) { bumps++; su_cam.shake = 3; SU_PLAY(sfx_bump); su_puff(van.x, van.y, 8, 8, SU_SILVER, FX(1.1), 24, 10); }
            van.back = 26;
        } else if (van.speed < FX(0.3) && ahead > FX(0.5) && !in->down[SU_OK]) van.back = 26;
    }
    if (!road && pace > FX(0.6) && su_ticks() % 8 == 0) su_puff(van.x - su_ahead_x(van.heading, FX(16)), van.y - su_ahead_y(van.heading, FX(16)), 1, 1, COLOR_DUST, FX(0.3), 24, 2);
    su_hum(SU_PULSE, 44 + (pace >> 10) * 34 / 64, 12);
}

static void play(const su_input *in) {
    if (leaning && in->tilt == SU_TILT_STEADY) return;              // the clock waits too
    if (leaning && in->tilt == SU_TILT_OFF) { leaning = false; saved.tilt = 0; lost_tilt++; go(PAUSE); say("体感断开，换按键"); return; }
    if (leaning && su_abs(in->tilt_x) >= 8) su_awake();
    drive(in);
    traffic_tick();
    if (su_touch(van.x, van.y, su_fx(van_target_x), su_fx(van_target_y), 34)) {
        su_puff(su_fx(van_target_x), su_fx(van_target_y), 12, 22, SU_GOLD, FX(1.2), 50, 8);
        delivered++; SU_PLAY(sfx_pick);
        if (delivered == LETTERS) { finish(true); return; }
        time_left += MORE_SECS * SU_TICK_HZ;
        aim();
    }
    if (time_left < 10 * SU_TICK_HZ && time_left % SU_TICK_HZ == 0) SU_PLAY(sfx_low);
    if (--time_left <= 0) { finish(false); return; }
    if (in->ticks[SU_OK] == 80 && van.speed == 0) go(PAUSE);        // stopped, and still on the brake
}

static void switches(int entry, const su_input *in) {
    if (entry == 1 && !saved.tilt && !in->can_tilt) { say("没有体感，用按键"); SU_PLAY(sfx_low); }
    else if (entry == 1) { saved.tilt = !saved.tilt; su_save(1, &saved, sizeof saved); }
    if (entry == 2) { saved.quiet = !saved.quiet; su_volume(saved.quiet ? 0 : 70); su_save(1, &saved, sizeof saved); }
}

static void tick(const su_input *in) {
    if (notice_left > 0) notice_left--;
    steady = leaning && in->tilt == SU_TILT_STEADY;
    if (now == PLAY) play(in);
    else {
        if (in->hit[SU_UP] || in->hit[SU_DOWN]) SU_PLAY(sfx_move);
        int pick = su_menu_tick(&menu, in);
        if (now == OVER) {
            if (pick == 0) { begin(); song(true); drive_on(); }
            if (pick == 1) { begin(); song(true); go(TITLE); }
        } else {
            if (pick == 0) drive_on();
            switches(pick, in);
            if (now == TITLE) { van.heading += SU_DEG(0.12); traffic_tick(); }
        }
    }
    su_cam.x = van.x + su_ahead_x(van.heading, van.speed * 6); su_cam.y = van.y + su_ahead_y(van.heading, van.speed * 6);
    su_cam.heading = van.heading; su_cam.clear = now == PLAY ? 24 : 0; su_cam.ay = now == PLAY ? 112 : 100;
}

// Dusk turns to night as the letters go out.
static void evening(void) {
    int dark = su_clamp(delivered * 2 + 1, 0, 9);
    su_sky(10 - dark, delivered < 2 ? 0x5a4a78 : 0x34427c, 0xffe9c4);
}

static void envelope(int x, int y, int colour) {
    su_rect(x, y, 11, 8, colour); su_rect(x, y, 11, 1, SU_INK); su_rect(x, y + 7, 11, 1, SU_INK); su_rect(x, y, 1, 8, SU_INK); su_rect(x + 10, y, 1, 8, SU_INK);
    for (int i = 1; i < 5; i++) { su_pixel(x + i, y + i, SU_INK); su_pixel(x + 10 - i, y + i, SU_INK); }
    su_pixel(x + 5, y + 4, SU_RED);
}

static void hud(void) {
    char text[24];
    envelope(13, 9, SU_WHITE);
    snprintf(text, sizeof text, "%d/%d", delivered, LETTERS);
    su_label(27, 6, SU_WHITE, text);
    int left = (time_left + SU_TICK_HZ - 1) / SU_TICK_HZ;
    snprintf(text, sizeof text, "%d", left);
    int colour = left > 10 ? SU_GOLD : su_ticks() % 20 < 10 ? SU_RED : SU_WHITE;
    su_label(108 - su_text_w(text), 6, colour, text);
    su_bar(52, 10, 34, 6, left, FIRST_SECS, colour);

    // The way to the door: over it when it can be seen, an arrow round the van when not.
    int sx, sy;
    su_project(su_fx(van_target_x), su_fx(van_target_y), 0, &sx, &sy);
    if (sx > 8 && sx < SU_W - 8 && sy > 34 && sy < SU_H - 8) envelope(sx - 5, sy - 26 + su_sin14((su_ang)(su_ticks() * 900)) / 5000, SU_GOLD);
    else {
        su_ang way = (su_ang)(su_toward(su_fx(van_target_x) - van.x, su_fx(van_target_y) - van.y) - van.heading);
        int ax = 60 + (su_sin14(way) * 34 >> 14), ay = 100 - (su_cos14(way) * 30 >> 14);
        su_arrow(ax, ay, 8, way, SU_BLACK); su_arrow(ax, ay, 6, way, SU_GOLD);
        snprintf(text, sizeof text, "%d", su_int(su_len(su_fx(van_target_x) - van.x, su_fx(van_target_y) - van.y)) / 10);
        su_small(ax - su_small_w(text) / 2 + 1, ay + 11, SU_BLACK, text); su_small(ax - su_small_w(text) / 2, ay + 10, SU_WHITE, text);
    }
    const char *tip = steady ? "拿稳，别动" : notice_left ? notice : said < 300 ? said++, leaning ? "左右倾斜转弯" : "上键左 下键右" : NULL;
    if (tip) su_label((SU_W - su_text_w(tip)) / 2, 138, SU_WHITE, tip);
}

static void draw(void) {
    evening();
    su_world();
    su_draw(OBJ_VAN, 0, van.x, van.y, 0, van.heading, 0, SU_PLAIN);
    traffic_draw();
    su_beam(van.x + su_ahead_x(van.heading, FX(14)), van.y + su_ahead_y(van.heading, FX(14)), van.heading, 130, 200);
    su_glow(su_fx(van_target_x), su_fx(van_target_y), 0, 40 + su_sin14((su_ang)(su_ticks() * 700)) / 3000, now == PLAY ? 220 : 0);
    if (now == PLAY) { hud(); return; }

    const char *entries[] = { now == OVER ? "再送一晚" : now == PAUSE ? "继续送信" : "开始送信", now == OVER ? "回到标题" : saved.tilt ? "操作：体感" : "操作：按键", saved.quiet ? "声音：关" : "声音：开" };
    char text[32];
    su_dim(0, 0, SU_W, SU_H);
    if (now == TITLE) {
        su_label(36, 24, SU_GOLD, "夜班邮差"); envelope(55, 44, SU_WHITE);
        if (saved.best) { snprintf(text, sizeof text, "最好：剩%d秒", saved.best); su_text_mid(58, SU_SILVER, text); }
        else su_text_mid(58, SU_SILVER, "午夜前送完六封信");
    } else if (now == PAUSE) su_label(48, 30, SU_GOLD, "暂停");
    else {
        su_label(36, 24, won ? SU_GOLD : SU_SKY, won ? "全部送达" : "午夜到了");
        if (won) snprintf(text, sizeof text, new_best ? "新纪录：剩%d秒" : "还剩%d秒", secs_left); else snprintf(text, sizeof text, "送到了%d封", delivered);
        su_text_mid(50, SU_WHITE, text);
    }
    su_menu_draw(&menu, 84, entries);
    if (notice_left) su_text_mid(138, SU_WHITE, notice);
}

// ---- the stand-in player ----------------------------------------------------------------------------------------
static void autoplay(bool key[SU_KEYS], int tilt[2]) {
    if (now == TITLE || (now == PAUSE && scene != 3)) key[SU_OK] = su_ticks() % 40 < 12;
    else if (now == PLAY && scene != 2) drive_for_me(key);
    if (leaning) { tilt[0] = key[SU_DOWN] ? 50 : key[SU_UP] ? -50 : 0; key[SU_UP] = key[SU_DOWN] = false; }
    if (scene == 5 && delivered >= 2) tilt[0] = 999;
}
static bool done(void) { return scene != 1 && scene != 3 ? now == OVER : su_ticks() > 60; }
static void report(void) {
    printf("%d letters, %d s left, %d bumps\n", delivered, secs_left, bumps);
    if (scene == 0 || scene >= 4) { su_check("all six letters arrive in time", won && delivered == LETTERS); su_check("the streets can be driven without many bumps", bumps <= 6); }
    if (scene == 5) su_check("a sensor that fails pauses the game, and the buttons finish it", lost_tilt == 1 && !leaning);
    if (scene == 1) { record r; su_check("the best time is saved", su_load(1, &r, sizeof r) && r.best == 31); }
    if (scene == 2) su_check("midnight ends the run", now == OVER && !won);
}

const su_game game = { .id = "nightpost", .title = "夜班邮差 Night Post", .idle_secs = 90, .start = start, .tick = tick, .draw = draw, .autoplay = autoplay, .done = done, .report = report };
