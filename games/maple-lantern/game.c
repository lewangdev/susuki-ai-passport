// Maple Lantern: a swordsman, a valley that has lost its light, and a Chief who can only be hurt beside a fire.
// He walks by himself; UP and DOWN turn him, OK does what is at hand. valley.c has the world, this file has the pages.
#include <stdio.h>
#include <string.h>
#include "maple.h"

enum { FACING = SU_DEG(150) };
typedef enum { TITLE, PLAY, PAUSE, OVER, SETTINGS } page;
typedef struct { uint16_t best; uint8_t tilt, spare; } record;      // best: seconds, 0 none yet
static page now, came_from;
static record saved;
static su_menu menu;
static su_sway hand;
static int scene, shown, taught, lost_tilt, steer_by;
static int32_t clock_ticks;
static bool won, new_best, leaning, steady, gave_up, done_once;
static const char *const steer_names[] = { SU_T("按键", "Keys"), SU_T("体感", "Tilt") };
static su_choice steering = { SU_T("操作", "Steer"), steer_names, 2, &steer_by };

static const su_sfx sfx_move[] = { { SU_SQUARE, 18, 520, 0, 40, 0, 0 } };
static const su_sfx sfx_won[] = { { SU_PULSE, 40, 523, 0, 200, 2, 0 }, { SU_PULSE, 40, 659, 0, 200, 2, 140 }, { SU_PULSE, 40, 784, 0, 200, 2, 280 }, { SU_PULSE, 45, 1047, 0, 700, 2, 420 } };
static const su_sfx sfx_lost[] = { { SU_TRIANGLE, 70, 392, 370, 260, 4, 0 }, { SU_TRIANGLE, 70, 294, 220, 600, 4, 260 } };

static void song(void) {
    su_music("t96 l8 v26 w1 o4 a4 > c d e4 d c < a4 g a > c2 < a4 g e g4 a4 e2. r4 a4 > c d e4 g4 e4 d c d4 < a4 g4 a > c < a4 g e a2. r4",
             "t96 l4 v34 w2 o2 a > e < a > e < f > c < f > c < g > d < g > d < e b e b a > e < a > e < d a d a e b e b a > e < a > e <", NULL);
}
static void go(page to) {
    now = to; menu = (su_menu){ .at = 0, .count = to == PAUSE ? 3 : 2 };
    if (to == TITLE) { hand = (su_sway){ 0 }; shown = 0; }
}
// Tilting first learns how the device is held, so it starts again after every stop.
static void walk_on(void) { steady = leaning = saved.tilt && !gave_up && su_tilt_center(); go(PLAY); }
static void begin(void) { valley_open(); clock_ticks = 0; taught = 0; won = new_best = done_once = false; song(); }
static void finish(bool good) {
    won = good;
    const int secs = (int)(clock_ticks / SU_TICK_HZ);
    if (good && (!saved.best || secs < saved.best)) { saved.best = (uint16_t)secs; new_best = true; su_save(1, &saved, sizeof saved); }
    su_music(NULL, NULL, NULL);
    if (good) SU_PLAY(sfx_won); else SU_PLAY(sfx_lost);
    go(OVER);
}

// Scenes: 0 the game. 1 won at once, for the save. 2 he never draws his sword, so he loses. 3 pause. 4 steered by tilting.
// 5 the same, and the sensor fails on the way. 6 straight to the Chief. 7 the settings. 8 loses once, and goes on from the lamp.
static void start(int which) {
    scene = which;
    if (!su_load(1, &saved, sizeof saved)) saved = (record){ 0 };
    if (scene == 4 || scene == 5) saved.tilt = 1;
    gave_up = false; lost_tilt = 0;
    begin(); go(TITLE);
    if (scene == 1) { clock_ticks = 95 * SU_TICK_HZ; finish(true); }
    if (scene == 3) { go(PLAY); go(PAUSE); }
    if (scene == 6) { valley_court(); go(PLAY); }
}

static void play(const su_input *in) {
    if (leaning && in->tilt == SU_TILT_STEADY) return;               // the world waits
    if (leaning && in->tilt == SU_TILT_OFF) { leaning = false; gave_up = true; lost_tilt++; go(PAUSE); note = SU_T("体感断开，换按键", "Use buttons now"); note_left = 200; return; }
    if (in->hold[SU_OK] && !says[0] && hero.hp > 0 && quest != DAWN) { go(PAUSE); return; }
    int steer = in->down[SU_DOWN] ? 100 : in->down[SU_UP] ? -100 : 0;
    if (leaning) { steer = su_abs(in->tilt_x) < 8 ? 0 : su_clamp((in->tilt_x - (in->tilt_x < 0 ? -8 : 8)) * 5 / 2, -100, 100); if (steer) su_awake(); }
    if (!says[0] && quest != DAWN) { clock_ticks++; if (taught < 1200) taught++; }
    valley_tick(in, steer);
    if (fallen) finish(false); else if (dawn) finish(true);
}

static void tick(const su_input *in) {
    steady = leaning && in->tilt == SU_TILT_STEADY;
    if (now == PLAY) { play(in); return; }
    if (in->hit[SU_UP] || in->hit[SU_DOWN] || in->click[SU_OK]) SU_PLAY(sfx_move);
    if (now == SETTINGS) {
        steering.count = in->can_tilt ? 2 : 1;
        if (!su_settings_tick(in)) return;
        if (steer_by != saved.tilt) { saved.tilt = (uint8_t)steer_by; su_save(1, &saved, sizeof saved); }
        if (in->can_tilt) gave_up = false;
        now = came_from; return;
    }
    const int pick = su_menu_tick(&menu, in);
    if (now == OVER) {
        if (pick == 0) { if (won) { begin(); walk_on(); } else { valley_rise(); song(); walk_on(); } }
        if (pick == 1) { begin(); go(TITLE); }
        return;
    }
    if (pick == 0) { if (now == TITLE) walking = false; walk_on(); }
    if (pick == 1) { came_from = now; now = SETTINGS; steer_by = saved.tilt; su_settings_open(&steering, 1); }
    if (pick == 2) { begin(); go(TITLE); }
    if (now == TITLE) { su_sway_tick(&hand, in); if (in->tilt == SU_TILT_READY) shown++; su_cam.x = hero.x; su_cam.y = hero.y; su_cam.ay = 86; su_sky(8, 0x343070, 0xffdcb0); }
}

// ---- what is written over the world ------------------------------------------------------------------------------
static void heart(int x, int y, bool full) {
    static const uint8_t rows[] = { 0x36, 0x7f, 0x7f, 0x3e, 0x1c, 0x08 };
    for (int j = -1; j <= 6; j++) for (int i = -1; i <= 7; i++) {
        bool in = false; for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { const int r = j + b, c = i + a; if (r >= 0 && r < 6 && c >= 0 && c < 7 && rows[r] >> c & 1) in = true; }
        if (in) su_pixel(x + i, y + j, j >= 0 && j < 6 && i >= 0 && i < 7 && rows[j] >> i & 1 ? (full ? (i == 1 && j == 1 ? SU_WHITE : SU_RED) : SU_SLATE) : SU_BLACK);
    }
}
static void flame(int x, int y, bool lit) {
    static const uint8_t rows[] = { 0x04, 0x0c, 0x0e, 0x1e, 0x1f, 0x1f, 0x0e };
    for (int j = 0; j < 7; j++) for (int i = 0; i < 5; i++) if (rows[j] >> i & 1) { su_pixel(x + i + 1, y + j + 1, SU_BLACK); su_pixel(x + i, y + j, !lit ? SU_SLATE : j > 3 && i > 0 && i < 4 ? SU_GOLD : SU_ORANGE); }
}
static void middle(int y, int colour, const char *s) { su_label((SU_W - su_text_w(s)) / 2, y, colour, s); }

static void hud(void) {
    // English lines are longer: they stand higher, and the arrow stays below them.
    const int tip_y = SU_EN ? 20 : 34, note_y = SU_EN && quest != DUEL ? 20 : 34, highest = !SU_EN ? 42 : quest == DUEL ? 58 : 43;
    for (int i = 0; i < HEARTS; i++) heart(12 + i * 9, 10, i < hero.hp);
    if (quest >= LIGHT) for (int i = 0; i < LAMPS; i++) flame(87 + i * 8, 9, i < lamps_lit);
    const foe *c = valley_chief();
    if (quest == DUEL) {
        const int x = SU_EN ? 46 : 38;
        su_label(12, 18, SU_PINK, SU_T("影首", "Chief")); su_rect(x, 23, 108 - x, 6, SU_BLACK); su_bar(x + 1, 24, 106 - x, 4, c->b.hp, CHIEF_HP, chief_in_light() ? SU_GOLD : SU_PURPLE);
    }

    fx gx, gy; int sx, sy;
    if (valley_goal(&gx, &gy) && !(quest == DUEL && chief_in_light())) {
        su_project(gx, gy, 0, &sx, &sy);
        if (sx > 10 && sx < SU_W - 10 && sy > 98 && sy < SU_H - 14) { const int y = sy - 46 + su_sin14((su_ang)(su_ticks() * 900)) / 5000; su_arrow(sx, y, 7, SU_DEG(180), SU_BLACK); su_arrow(sx, y, 5, SU_DEG(180), SU_GOLD); }
        else if (valley_way(&gx, &gy)) {                             // the way round the woods, not the way the crow flies
            const su_ang way = su_toward(gx - hero.x, (gy - hero.y) / 3 * 2);
            su_project(hero.x, hero.y, 12, &sx, &sy);
            const int ax = su_clamp(sx + (su_sin14(way) * 36 >> 14), 14, 105), ay = su_clamp(sy - (su_cos14(way) * 34 >> 14), highest, 126);
            su_arrow(ax, ay, 8, way, SU_BLACK); su_arrow(ax, ay, 6, way, SU_GOLD);
        }
    }
    for (int i = 0; i < foe_count; i++) if (foes[i].awake && foes[i].b.hp > 0 && !foes[i].chief && su_project(foes[i].b.x, foes[i].b.y, 36, &sx, &sy)) for (int k = 0; k < 2; k++) su_rect(sx - 4 + k * 5, sy, 4, 2, k < foes[i].b.hp ? SU_RED : SU_INK);

    if (says[0]) {
        su_window(96, 54, says[0]);
        su_text(12, 120, SU_WHITE, says[1]); su_text(12, 134, SU_WHITE, says[2]);
        if (su_ticks() / 20 % 2) su_arrow(104, 145, 3, SU_DEG(180), SU_GOLD);
        return;
    }
    if (steady) { middle(tip_y, SU_WHITE, SU_T("拿稳，别动", "Hold still")); return; }
    if (note_left && (note_left > 30 || note_left / 4 % 2)) su_strip(note_y, SU_GOLD, note);
    else if (taught < 420 && quest != DUEL) middle(tip_y, SU_WHITE, leaning ? SU_T("左右倾斜转身", "Tilt to turn") : taught < 210 ? SU_T("上键：向左转", "UP: turn left") : SU_T("下键：向右转", "DOWN: turn right"));
    if (hero.hp <= 0 || quest == DAWN) return;
    static const char *const deeds[] = { "", SU_T("确定：出剑", "OK: strike"), SU_T("确定：说话", "OK: talk"), SU_T("确定：打开", "OK: open"), SU_T("确定：点火", "OK: light") };
    const deed d = valley_deed();
    if (d != WALK) su_strip(140, SU_GOLD, deeds[d]);
    else if (!walking) su_strip(140, SU_WHITE, SU_T("确定：往前走", "OK: walk on"));
    else if (taught < 900 && quest != DUEL) su_strip(140, SU_SILVER, taught < 600 ? SU_T("确定：停下", "OK: stop") : SU_T("长按确定：暂停", "Hold OK: pause"));
}

static void draw(void) {
    const bool home = now == TITLE || (now == SETTINGS && came_from == TITLE);
    su_world();
    if (home) {
        su_pose p = { hero.x, hero.y, 0, FACING, 0, 0 };
        su_sway_pose(&hand, &p);
        su_draw_pose(OBJ_HERO_IDLE, 0, &p, su_frame(OBJ_HERO_IDLE), SU_PLAIN);
        su_glow(hero.x, hero.y, 14, 56, 200);
    } else valley_draw();
    if (now == PLAY) { hud(); return; }
    char text[32];
    if (now != TITLE && !(now == OVER && won)) su_dim(0, 0, SU_W, SU_H);
    if (now == SETTINGS) { su_settings_draw(); return; }
    if (now == TITLE) {
        if (SU_EN) { su_title(4, SU_WHITE, SU_RED, "Maple"); su_title(27, SU_WHITE, SU_RED, "Lantern"); }
        else { su_title(11, SU_WHITE, SU_RED, SU_T("枫灯剑客", "")); su_small(22, 42, SU_BLACK, "MAPLE LANTERN"); su_small(21, 41, SU_GOLD, "MAPLE LANTERN"); }
        su_battery_draw(94, 3);
        snprintf(text, sizeof text, SU_T("最快：%d分%02d秒", "Best: %dm %02ds"), saved.best / 60, saved.best % 60);
        su_strip(142, SU_GOLD, shown && shown < 360 ? SU_T("歪一歪，他会动", "Tilt me!") : saved.best ? text : SU_T("把天亮抢回来", "Bring back dawn"));
        su_menu_draw(&menu, 107, (const char *const[]){ SU_T("开始冒险", "Start"), SU_T("系统设置", "Settings") });
    } else if (now == PAUSE) {
        su_window(30, 84, SU_T("暂停", "Paused"));
        su_menu_draw(&menu, 60, (const char *const[]){ SU_T("继续冒险", "Resume"), SU_T("系统设置", "Settings"), SU_T("回到标题", "Title") });
        if (note_left) su_strip(130, SU_WHITE, note);
    } else {
        su_window(won ? 12 : 24, 100, won ? SU_T("天亮了", "It's dawn!") : SU_T("灯火熄了", "Lights out"));
        const int secs = (int)(clock_ticks / SU_TICK_HZ);
        if (won) snprintf(text, sizeof text, new_best ? SU_T("新纪录%d分%02d秒", "Record: %dm %02ds") : SU_T("用了%d分%02d秒", "Time: %dm %02ds"), secs / 60, secs % 60);
        else snprintf(text, sizeof text, quest == DUEL ? SU_T("影首还剩%d格", "Chief HP left: %d") : SU_T("点亮了%d座石灯", "Lamps lit: %d"), quest == DUEL ? valley_chief()->b.hp : lamps_lit);
        su_text_mid(won ? 46 : 58, won ? SU_GOLD : SU_SKY, text);
        su_menu_draw(&menu, won ? 72 : 84, won ? (const char *const[]){ SU_T("再来一次", "Play again"), SU_T("回到标题", "Title") } : (const char *const[]){ lamps_lit ? SU_T("从灯下再起", "Continue") : SU_T("再试一次", "Try again"), SU_T("回到标题", "Title") });
    }
}

// ---- the stand-in player -----------------------------------------------------------------------------------------
// It sees what the screen shows: the arrow, what OK does now, and who is near. It takes 0.15 to 0.4 s to answer.
static const uint8_t settings_keys[] = { SU_DOWN, SU_OK, SU_OK, SU_UP, SU_UP, SU_OK, SU_DOWN, SU_OK, SU_DOWN, SU_DOWN, SU_DOWN, SU_OK, SU_OK };
static void autoplay(bool key[SU_KEYS], int tilt[2]) {
    static int noticed, finger, slow = 12; static deed last;
    const unsigned t = su_ticks();
    if (scene == 7) { const unsigned n = t / 30, end = sizeof settings_keys - 1; if (n < end) key[settings_keys[n]] = t % 30 < 12; else key[settings_keys[end]] = t < end * 30 + 45; return; }
    const bool timid = scene == 2 || (scene == 8 && !revived);
    if (now != PLAY || says[0]) { if (scene != 3 && !(now == OVER && scene != 8)) key[SU_OK] = t % 40 < 12; noticed = finger = 0; return; }
    const deed d = valley_deed();
    noticed = d == last ? noticed + 1 : 0; last = d;
    const bool dark_chief = quest == DUEL && !chief_in_light();
    bool press = d == TALK ? quest == ASK : d == WALK ? !walking : d == STRIKE ? !timid && !dark_chief : true;
    if (finger > 0) { finger--; key[SU_OK] = finger > 12; if (finger > 0) return; }
    if (press && noticed >= slow && hero.mode != HURT) { finger = 20; slow = su_range(9, 24); return; }
    fx x, y;
    if (!valley_way(&x, &y)) return;
    for (int i = 0; i < foe_count; i++) if (!timid && !dark_chief && foes[i].awake && foes[i].b.hp > 0 && su_touch(hero.x, hero.y, foes[i].b.x, foes[i].b.y, 80)) { x = foes[i].b.x; y = foes[i].b.y; }
    const int turn = su_turn_to(hero.heading, su_toward(x - hero.x, y - hero.y));
    // Wedged somewhere it turns to the side for a moment, as anybody would.
    static fx at_x, at_y; static int stuck;
    if (su_len(hero.x - at_x, hero.y - at_y) > FX(16) || hero.mode != RUN) { at_x = hero.x; at_y = hero.y; stuck = 0; }
    if (++stuck > 100) { key[SU_DOWN] = true; if (stuck > 130) stuck = 0; return; }
    if (turn < -SU_DEG(11)) key[SU_UP] = true; else if (turn > SU_DEG(11)) key[SU_DOWN] = true;
    if (leaning) { tilt[0] = steady ? 0 : key[SU_DOWN] ? 50 : key[SU_UP] ? -50 : 0; key[SU_UP] = key[SU_DOWN] = false; }
    if (scene == 5 && quest >= LIGHT) tilt[0] = 999;
}
static bool done(void) {
    if (scene == 1 || scene == 3) return su_ticks() > 60;
    if (scene == 7) return su_ticks() > 480;
    return now == OVER && (scene != 8 || won);
}
static void report(void) {
    printf("%d s, %d of %d hearts left, %d lost in all, %d bandits down, %d parried, stood up %d times\n", (int)(clock_ticks / SU_TICK_HZ), hero.hp, HEARTS, hearts_lost, kills - (quest == DAWN), parries, revived);
    if (scene == 0 || scene == 4 || scene == 5 || scene == 6 || scene == 8) su_check("the Chief falls and the sun comes up", won && quest == DAWN);
    if (scene == 0 || scene == 4 || scene == 5) {
        su_check("without dying once", revived == 0);
        su_check("with two hearts to spare", hero.hp >= 2);
        su_check("in one to three and a half minutes", clock_ticks > 60 * SU_TICK_HZ && clock_ticks < 210 * SU_TICK_HZ);
    }
    if (scene == 5) su_check("a sensor that fails pauses the game, and the buttons finish it", lost_tilt == 1 && !leaning);
    if (scene == 1) { record r; su_check("the best time is saved", su_load(1, &r, sizeof r) && r.best == 95); }
    if (scene == 2) su_check("somebody who never strikes loses", now == OVER && !won && hero.hp <= 0);
    if (scene == 7) su_check("the settings change volume and brightness", now == TITLE && su_volume_now() == 90 && su_light_now() == 50);
    if (scene == 8) su_check("after a defeat it goes on from the lamp", revived == 1);
}

const su_game game = { .id = "maplelantern", .title = SU_T("枫灯剑客 Maple Lantern", "Maple Lantern"), .idle_secs = 120, .start = start, .tick = tick, .draw = draw, .autoplay = autoplay, .done = done, .report = report };
