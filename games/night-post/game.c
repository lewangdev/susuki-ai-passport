// Night Post: six letters to take round a small town before midnight. UP and DOWN steer, the van drives by itself,
// and OK brakes. streets.c has the other cars and the stand-in driver.
#include <stdio.h>
#include <string.h>
#include "night_post.h"

enum { FACING = SU_DEG(140) };                                     // how the van stands on the title: its nose and one side show
enum { LETTERS = 6, DOORS = 16, FIRST_SECS = 70, MORE_SECS = 15, LIGHTS = LETTERS + 1 };
typedef enum { TITLE, PLAY, PAUSE, OVER, SETTINGS } page;
typedef struct { uint16_t best; uint8_t tilt, spare; } record;      // best: seconds left

van_t van;
int van_target_x, van_target_y;
static page now, came_from;                                         // came_from: where the settings were opened
static record saved;
static su_menu menu;
static su_mark doors[DOORS];
static int door_count, order[DOORS], delivered, secs_left, bumps, scene, said, pinned;
static su_ang turntable;                                            // on the title the van turns to show itself ...
static su_sway hand;                                               // ... and on a Motion model it follows the hand
static int shown, most_lean, most_turn;                            // shown: ticks on the title with the sensor working
static int steer_by;                                               // what the settings page changes; saved.tilt is what is kept
static const char *const steer_names[] = { SU_T("按键", "Keys"), SU_T("体感", "Tilt") };
static su_choice steering = { SU_T("操作", "Steer"), steer_names, 2, &steer_by };
static int light_at, jumps, aloft;                                         // light_at: 0..LETTERS * 64, the hour it looks like
static int32_t time_left;                                          // ticks
static bool won, new_best, leaning, steady, can_lean, gave_up;             // leaning: this drive is steered by tilting. gave_up: the sensor failed
static int wheel;                                                  // -100..100: how far it is steered
static const char *notice; static int notice_left, lost_tilt;

static const su_sfx sfx_pick[] = { { SU_PULSE, 40, 660, 0, 90, 2, 0 }, { SU_PULSE, 40, 880, 0, 90, 2, 80 }, { SU_PULSE, 40, 1320, 0, 240, 2, 160 } };
static const su_sfx sfx_bump[] = { { SU_NOISE, 70, 400, 0, 160, 0, 0 }, { SU_TRIANGLE, 80, 140, 50, 200, 0, 0 } };
static const su_sfx sfx_land[] = { { SU_NOISE, 45, 300, 0, 90, 0, 0 }, { SU_TRIANGLE, 60, 110, 60, 130, 0, 0 } };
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
    van.h = su_ground(van.x, van.y); su_cam.x = van.x; su_cam.y = van.y; turntable = FACING; light_at = 0; jumps = aloft = 0;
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
    menu = (su_menu){ .at = 0, .count = to == PAUSE ? 3 : 2 };
    if (to == TITLE) { hand = (su_sway){ 0 }; shown = 0; }
    if (to != PLAY) su_hum(SU_PULSE, 0, 0);
}

static void say(const char *what) { notice = what; notice_left = 150; }

// Into the streets. Tilting first learns how the device is held, so it starts again after every stop.
static void drive_on(void) {
    steady = leaning = saved.tilt && !gave_up && su_tilt_center();             // a Standard model has no sensor: the buttons, and no word about it
    go(PLAY);
}

static void finish(bool good) {
    won = good; secs_left = time_left / SU_TICK_HZ;
    if (good && secs_left > saved.best) { saved.best = (uint16_t)secs_left; new_best = true; su_save(2, &saved, sizeof saved); }
    song(false);
    if (good) SU_PLAY(sfx_won); else SU_PLAY(sfx_lost);
    go(OVER);
}

static void start(int which) {
    scene = which;
    if (!su_load(2, &saved, sizeof saved)) {                           // tilting is what a Motion model starts with; version 1 started with the buttons
        if (!su_load(1, &saved, sizeof saved)) saved = (record){ 0 };
        saved.tilt = 1;
    }
    gave_up = false;
    begin(); song(true); go(TITLE);
    if (scene == 1) { delivered = LETTERS; time_left = 31 * SU_TICK_HZ; finish(true); }
    if (scene == 2) go(PLAY);
    if (scene == 3) { go(PLAY); go(PAUSE); }
    if (scene == 6) saved.tilt = 0;                                  // buttons on a Motion model. In 5 the sensor fails on the way
}

// Hills: the van follows the ground until the ground falls away faster than it does, and then it flies.
// The body sits on springs, so it dives when braking, leans out of a bend and nods after a landing.
static void ride(int steer, fx gain) {
    const fx low = su_ground(van.x, van.y), was = van.h;
    aloft = was > low + FX(1) ? aloft + 1 : van.h > low ? aloft : 0;
    van.rise -= FX(0.035); van.h += van.rise;
    if (van.h <= low) {
        if (aloft > 7) { van.dip -= 420; su_cam.shake = 2; SU_PLAY(sfx_land); su_puff(van.x, van.y, 1, 12, COLOR_DUST, FX(0.7), 26, 3); jumps++; }
        aloft = 0; van.h = low; van.rise = su_clamp(low - was, -FX(1), FX(1));
    }
    su_pose p = { van.x, van.y, 0, van.heading, 0, 0 };
    const bool air = van.h > low + FX(1);
    if (air) { p.pitch = van.pitch - 90; p.roll = van.roll; } else su_lie(OBJ_VAN, &p);
    p.pitch += (int)((int64_t)gain * 24000 >> 16); p.roll -= (int)((int64_t)van.speed * steer >> 16) * 11;
    van.dip += (p.pitch - van.pitch) / 14 - van.dip / 5; van.sway += (p.roll - van.roll) / 14 - van.sway / 5;
    van.pitch = su_clamp(van.pitch + van.dip, -6500, 6500); van.roll = su_clamp(van.roll + van.sway, -6500, 6500);
}

static void drive(const su_input *in) {
    int steer = 0;                                                  // -100..100
    // Nothing for the first 2 degrees, then little by little: full lock is at 14.
    if (leaning) steer = su_abs(in->tilt_x) < 6 ? 0 : su_clamp((in->tilt_x - (in->tilt_x < 0 ? -6 : 6)) * 5 / 2, -100, 100);
    else steer = in->down[SU_DOWN] ? 100 : in->down[SU_UP] ? -100 : 0;

    wheel = steer;

    int cell = su_cell(su_int(van.x) >> 5, su_int(van.y) >> 5);
    bool road = strchr("^v<>+Sc_DO", cell) && cell;
    const fx over = van.h - su_ground(van.x, van.y);
    const bool air = over > FX(1);
    const fx top = road ? FX(1.4) : FX(0.85), had = van.speed;
    if (van.back > 0) { van.back--; van.speed = -FX(0.75); }
    else if (air) { }
    else if (in->down[SU_OK]) van.speed = van.speed > FX(0.07) ? van.speed - FX(0.07) : 0;
    else if (van.speed < top) van.speed += FX(0.022);
    else van.speed -= FX(0.04);

    // Full steering from a walking pace on, so braking makes the circle smaller: 70 units wide at top speed, 35 when slow.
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
            if (van.speed > FX(0.9)) { bumps++; su_cam.shake = 3; SU_PLAY(sfx_bump); su_puff(van.x, van.y, 8, 10, SU_SILVER, FX(0.9), 26, 10); }
            van.back = 26;
        } else if (van.speed < FX(0.3) && ahead > FX(0.5) && !in->down[SU_OK]) van.back = 26;
    }
    ride(steer, van.speed - had);
    if (!road && pace > FX(0.4) && !air && su_ticks() % 5 == 0) su_puff(van.x - su_ahead_x(van.heading, FX(17)), van.y - su_ahead_y(van.heading, FX(17)), 1, 2, COLOR_DUST, FX(0.3), 26, 2);
    su_hum(SU_PULSE, 44 + (pace >> 10) * 34 / 64, 12);
}

static void play(const su_input *in) {
    if (leaning && in->tilt == SU_TILT_STEADY) return;              // the clock waits too
    if (leaning && in->tilt == SU_TILT_OFF) { leaning = false; gave_up = true; lost_tilt++; go(PAUSE); say(SU_T("体感断开，换按键", "Use buttons now")); return; }
    if (leaning && wheel) su_awake();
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

static void settings_open(void) { came_from = now; now = SETTINGS; steer_by = saved.tilt; su_settings_open(&steering, 1); }
static void settings(const su_input *in) {
    steering.count = in->can_tilt ? 2 : 1;                          // a Standard model has only the buttons to choose from
    if (!su_settings_tick(in)) return;
    if (steer_by != saved.tilt) { saved.tilt = (uint8_t)steer_by; su_save(2, &saved, sizeof saved); }
    if (in->can_tilt) gave_up = false;                              // the sensor is back: try it again
    now = came_from;                                                // the menu is still where it was
}

static bool at_home(void) { return now == TITLE || (now == SETTINGS && came_from == TITLE); }
// The title: it turns by itself, and once there is a hand to follow it stands still and leans with that.
static void show(const su_input *in) {
    su_sway_tick(&hand, in);
    if (in->tilt == SU_TILT_READY) { turntable = (su_ang)(turntable + su_turn_to(turntable, FACING) / 12); shown++; }
    else turntable += SU_DEG(0.6);
    su_pose p = { 0 }; su_sway_pose(&hand, &p);
    if (su_abs(p.roll) > most_lean) most_lean = su_abs(p.roll);
    if (su_abs((int16_t)p.heading) > most_turn) most_turn = su_abs((int16_t)p.heading);
    traffic_tick();
}

static void tick(const su_input *in) {
    if (notice_left > 0) notice_left--;
    steady = leaning && in->tilt == SU_TILT_STEADY; can_lean = in->can_tilt;
    if (now == PLAY) play(in);
    else {
        if (in->hit[SU_UP] || in->hit[SU_DOWN] || in->click[SU_OK]) SU_PLAY(sfx_move);
        const page was = now;
        int pick = now == SETTINGS ? -1 : su_menu_tick(&menu, in);
        if (now == SETTINGS) settings(in);
        else if (now == OVER) {
            if (pick == 0) { begin(); song(true); drive_on(); }
            if (pick == 1) { begin(); song(true); go(TITLE); }
        } else {
            if (pick == 0) drive_on();
            if (pick == 1) settings_open();
            if (pick == 2) { begin(); song(true); go(TITLE); }
            if (was == TITLE && now == TITLE) show(in);
        }
    }
    // The camera looks ahead of the van, and takes its time to get there.
    const fx ahead = now == PLAY ? 22 : 0;
    su_cam.x += (van.x + su_ahead_x(van.heading, van.speed * ahead) - su_cam.x) / 14; su_cam.y += (van.y + su_ahead_y(van.heading, van.speed * ahead) * 3 / 2 - su_cam.y) / 14;
    su_cam.clear = now == PLAY; su_cam.ay = !at_home() ? 88 : SU_EN ? 85 : 82;
    if (light_at < delivered * 64 && su_ticks() % 6 == 0) light_at += 4;
    // Leaves and petals come off the trees near by.
    if (su_ticks() % 10 == 0) for (int i = 0; i < 3; i++) {
        const su_thing *t = su_thing_at(su_range(0, su_thing_count() - 1));
        if ((t->obj == OBJ_CHERRY || t->obj == OBJ_MAPLE) && su_touch(su_fx(t->x), su_fx(t->y), su_cam.x, su_cam.y, 130)) su_puff(su_fx(t->x), su_fx(t->y), 26, 2, t->obj == OBJ_CHERRY ? COLOR_PETAL : COLOR_LEAF, FX(0.35), 150, 0);
    }
}

// A golden afternoon turns to dusk and to night as the letters go out.
static int evening(void) {
    static const struct { uint8_t bright; uint32_t shade, light; } hour[LIGHTS] = { { 15, 0x8a6a90, 0xfff8ea }, { 15, 0x8a6a90, 0xffe6bc }, { 12, 0x6a4468, 0xffc890 }, { 8, 0x44346c, 0xffc88e }, { 5, 0x2c2c6c, 0xffd49e }, { 3, 0x202a62, 0xffdcaa }, { 2, 0x1c285c, 0xffe0b0 } };
    const int i = light_at / 64 < LETTERS ? light_at / 64 : LETTERS - 1, t = light_at - i * 64;
    uint32_t mixed[2]; const uint32_t from[2] = { hour[i].shade, hour[i].light }, to[2] = { hour[i + 1].shade, hour[i + 1].light };
    for (int k = 0; k < 2; k++) { mixed[k] = 0; for (int s = 0; s < 24; s += 8) mixed[k] |= (uint32_t)(((int)(from[k] >> s & 255) * (64 - t) + (int)(to[k] >> s & 255) * t) / 64) << s; }
    const int bright = (hour[i].bright * (64 - t) + hour[i + 1].bright * t + 32) / 64;
    su_sky(bright, mixed[0], mixed[1]);
    return 15 - bright;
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
        su_ang way = su_toward(su_fx(van_target_x) - van.x, (su_fx(van_target_y) - van.y) / 3 * 2);
        su_project(van.x, van.y, 10, &sx, &sy);
        int ax = su_clamp(sx + (su_sin14(way) * 40 >> 14), 14, 105), ay = su_clamp(sy - (su_cos14(way) * 36 >> 14), 32, 130);
        su_arrow(ax, ay, 8, way, SU_BLACK); su_arrow(ax, ay, 6, way, SU_GOLD);
        snprintf(text, sizeof text, "%d", su_int(su_len(su_fx(van_target_x) - van.x, su_fx(van_target_y) - van.y)) / 10);
        su_small(ax - su_small_w(text) / 2 + 1, ay + 11, SU_BLACK, text); su_small(ax - su_small_w(text) / 2, ay + 10, SU_WHITE, text);
    }
    if (leaning && !steady) {                                        // how far the wheel is turned
        su_rect(SU_W / 2 - 18, 151, 37, 3, SU_INK); su_rect(SU_W / 2, 150, 1, 5, SU_SILVER); su_rect(SU_W / 2 - 1 + wheel * 16 / 100, 150, 3, 5, SU_GOLD);
    }
    const char *tip = steady ? SU_T("拿稳，别动", "Hold still") : notice_left ? notice : said < 300 ? said++, leaning ? SU_T("左右倾斜转弯", "Tilt to steer") : SU_T("上键左 下键右", "UP: L  DOWN: R") : NULL;
    if (tip) su_label((SU_W - su_text_w(tip)) / 2, 138, SU_WHITE, tip);
}

static void draw(void) {
    const int dark = evening();
    su_world();
    su_pose p = { van.x, van.y, van.h - su_ground(van.x, van.y), van.heading, van.pitch, van.roll };
    if (at_home()) {
        p = (su_pose){ van.x, van.y, 0, turntable, 0, 0 };
        su_sway_pose(&hand, &p);
        p.alt = su_abs(su_sin14((su_ang)p.pitch)) * 68 + su_abs(su_sin14((su_ang)p.roll)) * 36;     // up, until the lowest wheel is on the road again
    }
    if (p.alt < 0) p.alt = 0;
    su_draw_pose(OBJ_VAN, 0, &p, 0, SU_PLAIN);
    traffic_draw(dark);
    if (dark) su_beam(van.x + su_ahead_x(p.heading, FX(19)), van.y + su_ahead_y(p.heading, FX(19)), p.heading, 130, dark * 22);
    if (dark) su_glow(van.x, van.y, 10, 34, dark * 7);
    if (now == PLAY) {
        su_glow(su_fx(van_target_x), su_fx(van_target_y), 0, 40 + su_sin14((su_ang)(su_ticks() * 700)) / 3000, 220);
        hud();
        return;
    }

    char text[32];
    if (now != TITLE) su_dim(0, 0, SU_W, SU_H);
    if (now == SETTINGS) { su_settings_draw(); return; }
    if (now == TITLE) {
        if (SU_EN) { su_title(4, SU_WHITE, SU_RED, "Night"); su_title(27, SU_WHITE, SU_RED, "Post"); }
        else {
            su_title(11, SU_WHITE, SU_RED, SU_T("夜班邮差", ""));
            su_rect(16, 45, 11, 1, SU_GOLD); su_rect(93, 45, 11, 1, SU_GOLD); su_small(31, 42, SU_BLACK, "NIGHT POST"); su_small(30, 41, SU_GOLD, "NIGHT POST");
        }
        su_battery_draw(94, 3);
        snprintf(text, sizeof text, SU_T("最好：剩%d秒", "Best: %ds left"), saved.best);
        su_strip(142, SU_GOLD, shown && shown < 360 ? SU_T("歪一歪，车会动", "Tilt me!") : saved.best ? text : SU_T("午夜前送完六封信", "Six by midnight"));
        su_menu_draw(&menu, 107, (const char *const[]){ SU_T("开始送信", "Start"), SU_T("系统设置", "Settings") });
    } else if (now == PAUSE) {
        su_window(30, 84, SU_T("暂停", "Paused"));
        su_menu_draw(&menu, 60, (const char *const[]){ SU_T("继续送信", "Resume"), SU_T("系统设置", "Settings"), SU_T("回到标题", "Title") });
        if (notice_left) su_strip(130, SU_WHITE, notice);
    } else {
        su_window(24, 100, won ? SU_T("全部送达", "All done!") : SU_T("午夜到了", "Midnight!"));
        if (won) snprintf(text, sizeof text, new_best ? SU_T("新纪录：剩%d秒", "Record: %ds left") : SU_T("还剩%d秒", "%ds left"), secs_left); else snprintf(text, sizeof text, SU_T("送到了%d封", "%d of 6 sent"), delivered);
        su_text_mid(58, won ? SU_GOLD : SU_SKY, text);
        su_menu_draw(&menu, 84, (const char *const[]){ SU_T("再送一晚", "Play again"), SU_T("回到标题", "Title") });
    }
}

// ---- the stand-in player ----------------------------------------------------------------------------------------
// Scene 8: opens the settings, volume up twice, brightness down three times, the other way to steer, and a long press to leave.
static const uint8_t settings_keys[] = { SU_DOWN, SU_OK, SU_OK, SU_UP, SU_UP, SU_OK, SU_DOWN, SU_OK, SU_DOWN, SU_DOWN, SU_DOWN, SU_OK, SU_DOWN, SU_DOWN, SU_OK, SU_UP, SU_OK, SU_OK };
static void autoplay(bool key[SU_KEYS], int tilt[2]) {
    const unsigned t = su_ticks();
    if (scene == 7) { tilt[0] = t < 90 ? 0 : t < 180 ? 60 : t < 270 ? -60 : 0; tilt[1] = t < 90 || t >= 360 ? 0 : t < 270 ? 0 : 60; return; }
    if (scene == 8) {
        const unsigned n = t / 30, last = sizeof settings_keys - 1;
        if (n < last) key[settings_keys[n]] = t % 30 < 12; else key[settings_keys[last]] = t < last * 30 + 45;
        return;
    }
    if (now == TITLE || (now == PAUSE && scene != 3)) key[SU_OK] = su_ticks() % 40 < 12;
    else if (now == PLAY && scene != 2) drive_for_me(key);
    // It holds still while the grip is learned: a lean at that moment would become the middle.
    if (leaning) { tilt[0] = steady ? 0 : key[SU_DOWN] ? 50 : key[SU_UP] ? -50 : 0; key[SU_UP] = key[SU_DOWN] = false; }
    if (scene == 5 && delivered >= 2) tilt[0] = 999;
}
static bool done(void) { if (scene >= 7) return su_ticks() > 660; return scene != 1 && scene != 3 ? now == OVER : su_ticks() > 60; }
static void report(void) {
    printf("%d letters, %d s left, %d bumps, %d jumps\n", delivered, secs_left, bumps, jumps);
    if (scene == 0 || (scene >= 4 && scene <= 6)) { su_check("all six letters arrive in time", won && delivered == LETTERS); su_check("the streets can be driven without many bumps", bumps <= 6); }
    if (scene == 5) su_check("a sensor that fails pauses the game, and the buttons finish it", lost_tilt == 1 && !leaning);
    if (scene == 1) { record r; su_check("the best time is saved", su_load(2, &r, sizeof r) && r.best == 31); }
    if (scene == 7) {
        su_check("the van on the title leans and turns with the hand", most_lean > SU_DEG(8) && most_turn > SU_DEG(20));
        su_pose p = { 0 }; su_sway_pose(&hand, &p); su_check("and stands still again when the hand does", su_abs(p.roll) < SU_DEG(2) && su_abs(p.pitch) < SU_DEG(2));
    }
    if (scene == 8) {
        su_check("the settings change volume and brightness", su_volume_now() == 90 && su_light_now() == 50);
        su_check("and how it is steered, where there is a choice", now == TITLE && saved.tilt == !can_lean);
    }
    if (scene == 2) su_check("midnight ends the run", now == OVER && !won);
}

const su_game game = { .id = "nightpost", .title = SU_T("夜班邮差 Night Post", "Night Post"), .idle_secs = 120, .start = start, .tick = tick, .draw = draw, .autoplay = autoplay, .done = done, .report = report };
