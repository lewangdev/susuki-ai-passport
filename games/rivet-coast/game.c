// Rivet Coast: a lighthouse keeper with a rivet gun runs through eight places full of machines that have gone wild.
// The keeper runs and fires alone. UP and DOWN move across the way, OK jumps, and OK held down lies flat.
#include <stdio.h>
#include <string.h>
#include "rivet.h"

enum { FACING = SU_DEG(150), PAUSE_AFTER = 170 };
typedef enum { TITLE, PICK, PLAY, PAUSE, CLEAR, OVER, ENDING, SETTINGS } page;
typedef struct { uint8_t cleared, tilt, finished, spare; uint16_t best[STAGES]; } record;      // cleared: levels, from the first; best: seconds, 0 none
static page now, came_from;
static record saved;
static su_menu menu;
static su_sway hand;
static su_ang turntable;
static int scene, shown, most_lean, most_turn, steer_by, lost_tilt, secs, level_at, retries, wins, total_hurts, seen_fixed, page_ticks;
static bool leaning, steady, gave_up, new_best, can_lean;
static const char *const steer_names[] = { SU_T("按键", "Keys"), SU_T("体感", "Tilt") };
static su_choice steering = { SU_T("操作", "Steer"), steer_names, 2, &steer_by };

SFX(sfx_move, { SU_SQUARE, 18, 520, 0, 40, 0, 0 });
SFX(sfx_won, { SU_PULSE, 40, 587, 0, 160, 2, 0 }, { SU_PULSE, 40, 740, 0, 160, 2, 130 }, { SU_PULSE, 40, 880, 0, 160, 2, 260 }, { SU_PULSE, 45, 1175, 0, 800, 2, 390 });
SFX(sfx_lost, { SU_TRIANGLE, 70, 392, 370, 260, 4, 0 }, { SU_TRIANGLE, 70, 294, 220, 600, 4, 260 });

static void go(page to) {
    now = to; page_ticks = 0; menu = (su_menu){ .at = 0, .count = to == PAUSE || to == TITLE ? 3 : 2 };
    if (to == TITLE) { hand = (su_sway){ 0 }; shown = 0; }
}
// Tilting first learns how the device is held, so it starts again after every stop.
static void run_on(void) { steady = leaning = saved.tilt && !gave_up && su_tilt_center(); go(PLAY); }
static int next_level(void) { return saved.cleared < STAGES ? saved.cleared : STAGES - 1; }
static void home(void) { run_open(next_level()); me.y -= FX(112); me.z = low(me.x, me.y);      // away from the edge of the map, where the camera cannot put the keeper above the menu
    song_title(); turntable = FACING; go(TITLE); }
static void begin(int which) { level_at = which; run_open(which); song_stage(which); run_on(); }

static void finish(void) {
    secs = stage_ticks / SU_TICK_HZ; total_hurts += hurts; seen_fixed += repaired;
    if (how == BEATEN) { SU_PLAY(sfx_lost); song_stop(); retries++; go(OVER); return; }
    wins++; new_best = !saved.best[stage] || secs < saved.best[stage];
    if (new_best) saved.best[stage] = (uint16_t)secs;
    if (saved.cleared < stage + 1) saved.cleared = (uint8_t)(stage + 1);
    if (stage == STAGES - 1) saved.finished = 1;
    su_save(1, &saved, sizeof saved);
    if (stage == STAGES - 1) { song_end(); go(ENDING); } else { song_stop(); SU_PLAY(sfx_won); go(CLEAR); }
}

static void start(int which) {
    scene = which;
    if (!su_load(1, &saved, sizeof saved)) saved = (record){ .tilt = 1 };
    if (scene && scene != 16) saved = (record){ .tilt = 1 };
    gave_up = false; home();
    if (scene >= 1 && scene <= 8) begin(scene - 1);
    if (scene == 9 || scene == 13) begin(0);                         // 12 goes in by the title: at the very start the sensor has not spoken yet
    if (scene == 14) { run_open(STAGES - 1); how = CLEARED; stage_ticks = 95 * SU_TICK_HZ; finish(); }
    if (scene == 15) { saved.cleared = 4; saved.best[0] = 83; level_at = 4; go(PICK); }
    if (scene == 17) saved.tilt = 0;
}

static void play(const su_input *in) {
    if (leaning && in->tilt == SU_TILT_STEADY) return;
    if (leaning && in->tilt == SU_TILT_OFF) { leaning = false; gave_up = true; lost_tilt++; go(PAUSE); tell(SU_T("体感断开，换按键", "Use buttons now"), 200); return; }
    int steer = in->down[SU_DOWN] ? 100 : in->down[SU_UP] ? -100 : 0;
    if (leaning && !steer) { steer = su_abs(in->tilt_x) < 7 ? 0 : su_clamp((in->tilt_x - (in->tilt_x < 0 ? -7 : 7)) * 3, -100, 100); if (steer) su_awake(); }
    if (me.stopped || me.stun) su_awake();                           // a fight is not idling
    run_tick(in, steer);
    if (how != GOING) { finish(); return; }
    if (in->ticks[SU_OK] == PAUSE_AFTER && me.prone) go(PAUSE);
}

static void settings_open(void) { came_from = now; now = SETTINGS; steer_by = saved.tilt; su_settings_open(&steering, 1); }
static void settings(const su_input *in) {
    steering.count = in->can_tilt ? 2 : 1;
    if (!su_settings_tick(in)) return;
    if (steer_by != saved.tilt) { saved.tilt = (uint8_t)steer_by; su_save(1, &saved, sizeof saved); }
    if (in->can_tilt) gave_up = false;
    now = came_from;
}
static bool at_home(void) { return now == TITLE || now == PICK || (now == SETTINGS && came_from == TITLE); }
static void show(const su_input *in) {
    su_sway_tick(&hand, in);
    if (in->tilt == SU_TILT_READY) { turntable = (su_ang)(turntable + su_turn_to(turntable, FACING) / 12); shown++; } else turntable += SU_DEG(0.6);
    su_pose p = { 0 }; su_sway_pose(&hand, &p);
    if (su_abs(p.roll) > most_lean) most_lean = su_abs(p.roll);
    if (su_abs((int16_t)p.heading) > most_turn) most_turn = su_abs((int16_t)p.heading);
}

static void pick_level(const su_input *in) {
    const int top = next_level();
    if (in->hit[SU_UP] && level_at > 0) level_at--;
    if (in->hit[SU_DOWN] && level_at < top) level_at++;
    if (in->hold[SU_OK]) { go(TITLE); return; }
    if (in->click[SU_OK]) begin(level_at);
}

static void tick(const su_input *in) {
    steady = leaning && in->tilt == SU_TILT_STEADY; can_lean = in->can_tilt; page_ticks++;
    if (now == PLAY) { play(in); return; }
    if (tip_left > 0) tip_left--;
    if (in->hit[SU_UP] || in->hit[SU_DOWN] || in->click[SU_OK]) SU_PLAY(sfx_move);
    if (at_home()) { su_cam.ay = now == PICK ? 60 : SU_EN ? 80 : 76; su_cam.x = me.x; su_cam.y = me.y; su_cam.clear = 0; }
    if (now == SETTINGS) { settings(in); return; }
    if (now == PICK) { pick_level(in); return; }
    if (now == ENDING) { su_cam.ay = 92; if (page_ticks > 90 && in->click[SU_OK]) home(); return; }
    if (page_ticks < 30 && (now == CLEAR || now == OVER)) return;     // a key still held from the fight is no answer
    const page was = now; const int pick = su_menu_tick(&menu, in);
    if (now == TITLE) {
        if (pick == 0) begin(next_level());
        if (pick == 1) { level_at = next_level(); go(PICK); }
        if (pick == 2) settings_open();
        if (was == now) show(in);
    } else if (now == PAUSE) { if (pick == 0) run_on(); if (pick == 1) settings_open(); if (pick == 2) home(); }
    else if (now == CLEAR) { if (pick == 0) begin(stage + 1); if (pick == 1) home(); }
    else if (now == OVER) { if (pick == 0) begin(stage); if (pick == 1) home(); }
}

// ---- pictures ----------------------------------------------------------------------------------------------------
static void heart(int x, int y, int colour) {
    static const uint8_t rows[6] = { 0x36, 0x7f, 0x7f, 0x3e, 0x1c, 0x08 };
    for (int j = -1; j < 7; j++) for (int i = -1; i < 8; i++) {
        bool in = j >= 0 && j < 6 && i >= 0 && i < 7 && rows[j] >> (6 - i) & 1, near = false;
        for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { const int q = j + b, p = i + a; near = near || (q >= 0 && q < 6 && p >= 0 && p < 7 && rows[q] >> (6 - p) & 1); }
        if (in) su_pixel(x + i, y + j, colour); else if (near) su_pixel(x + i, y + j, SU_BLACK);
    }
}
static void arm_icon(int x, int y) {                                  // what the gun is loaded with
    static const uint8_t colours[] = { SU_SILVER, SU_GOLD, SU_ORANGE, SU_SKY, SU_RED, SU_PURPLE }; const int c = colours[me.gun];
    su_rect(x, y, 13, 11, SU_BLACK); su_rect(x + 1, y + 1, 11, 9, SU_INK);
    switch (me.gun) {
    case RAPID: for (int i = 0; i < 3; i++) su_rect(x + 3 + i * 3, y + 3, 1, 5, c); break;
    case SPREAD: for (int i = 0; i < 5; i++) { su_pixel(x + 6, y + 7 - i, c); su_pixel(x + 6 - i, y + 7 - i, c); su_pixel(x + 6 + i, y + 7 - i, c); } break;
    case PIERCE: su_rect(x + 6, y + 2, 1, 7, c); su_rect(x + 5, y + 3, 3, 1, c); su_rect(x + 4, y + 4, 5, 1, c); break;
    case BLAST: su_rect(x + 4, y + 3, 5, 5, c); su_rect(x + 5, y + 2, 3, 7, c); su_pixel(x + 6, y + 5, SU_GOLD); break;
    case SEEKER: su_rect(x + 3, y + 3, 2, 5, c); su_rect(x + 8, y + 3, 2, 5, c); su_rect(x + 4, y + 7, 5, 2, c); su_rect(x + 3, y + 2, 2, 2, SU_WHITE); su_rect(x + 8, y + 2, 2, 2, SU_WHITE); break;
    default: su_rect(x + 6, y + 3, 1, 5, c); su_rect(x + 5, y + 7, 3, 1, c);
    }
    if (me.level > 1) su_rect(x + 2, y + 11, 9, 1, c);
}

static void hud(void) {
    char text[24];
    for (int i = 0; i < HEARTS; i++) heart(12 + i * 10, 9, i < me.hearts ? SU_RED : SU_SLATE);
    snprintf(text, sizeof text, "x%d", me.lives > 0 ? me.lives - 1 : 0); su_small(44, 10, SU_BLACK, text); su_small(43, 9, SU_WHITE, text);
    arm_icon(95, 7);
    if (me.shield) su_bar(60, 10, 30, 4, me.shield, 540, SU_SKY); else if (me.quick) su_bar(60, 10, 30, 4, me.quick, 900, SU_LIME);
    if (boss.here || boss.dead) { su_bar(14, 148, 92, 6, boss.hp, boss.full, boss.rage ? SU_RED : SU_ORANGE); }
    else {                                                            // how far it still is
        const int far = su_level_h() * 32 - 128 - LINE, at = su_clamp(gone(), 0, far);
        su_rect(112, 40, 3, 72, SU_BLACK); su_rect(113, 41, 1, 70, SU_SLATE); su_rect(113, 111 - at * 70 / far, 1, at * 70 / far, SU_GOLD); su_rect(111, 110 - at * 70 / far, 5, 3, SU_WHITE);
    }
    if (stage_ticks < 130) { snprintf(text, sizeof text, "%d %s", stage + 1, stage_names[stage]); su_strip(46, SU_GOLD, text); }
    const char *line = steady ? SU_T("拿稳，别动", "Hold still") : tip_left ? tip : NULL;
    if (stage == 0 && !steady && stage_ticks < 170) line = leaning ? SU_T("左右倾斜走位", "Tilt to move") : SU_T("上键左 下键右", "UP: L  DOWN: R");
    if (line) su_label((SU_W - su_text_w(line)) / 2, boss.here ? 133 : 138, SU_WHITE, line);
}

static void keeper_show(void) {
    su_pose p = { me.x, me.y, 0, turntable, 0, 0 };
    if (now == TITLE || now == SETTINGS) su_sway_pose(&hand, &p);
    p.alt = su_abs(su_sin14((su_ang)p.pitch)) * 42 + su_abs(su_sin14((su_ang)p.roll)) * 40;
    su_draw_pose(OBJ_IDLE, 0, &p, su_frame(OBJ_IDLE), SU_PLAIN);
    if (stage >= LEVEL_TUNNEL) su_glow(me.x, me.y, 12, 70, 200);
}

static void draw(void) {
    char text[40];
    run_sky(); su_world();
    if (at_home()) keeper_show(); else run_draw();
    if (now == PLAY) { hud(); return; }
    if (now != TITLE) su_dim(0, 0, SU_W, SU_H);
    if (now == SETTINGS) { su_settings_draw(); return; }
    if (now == TITLE) {
        if (SU_EN) { su_title(4, SU_WHITE, SU_RED, "Rivet"); su_title(27, SU_WHITE, SU_RED, "Coast"); }
        else { su_title(11, SU_WHITE, SU_RED, SU_T("铆钉海岸", "")); su_rect(13, 45, 11, 1, SU_GOLD); su_rect(96, 45, 11, 1, SU_GOLD); su_small(28, 42, SU_BLACK, "RIVET COAST"); su_small(27, 41, SU_GOLD, "RIVET COAST"); }
        su_battery_draw(94, 3);
        snprintf(text, sizeof text, saved.cleared ? SU_T("继续 第%d关", "Level %d") : SU_T("出发", "Start"), next_level() + 1);
        su_menu_draw(&menu, 101, (const char *const[]){ text, SU_T("选关", "Levels"), SU_T("系统设置", "Settings") });
    } else if (now == PICK) {
        su_window(22, 116, SU_T("选关", "Levels"));
        snprintf(text, sizeof text, SU_T("第%d关", "Level %d"), level_at + 1); su_text_mid(52, SU_GOLD, text);
        su_text_mid(70, SU_WHITE, stage_names[level_at]);
        if (saved.best[level_at]) snprintf(text, sizeof text, SU_T("最快%d秒", "Best %d s"), saved.best[level_at]); else snprintf(text, sizeof text, SU_T("还没通过", "Not cleared"));
        su_text_mid(88, SU_SILVER, text);
        for (int i = 0; i < STAGES; i++) su_rect(24 + i * 9, 109, 6, 6, i == level_at ? SU_GOLD : i < saved.cleared ? SU_GREEN : i == next_level() ? SU_SILVER : SU_SLATE);
        su_text_mid(119, SU_GREY, SU_T("长按返回", "Hold OK: back"));
    } else if (now == PAUSE) {
        su_window(30, 84, SU_T("暂停", "Paused"));
        su_menu_draw(&menu, 60, (const char *const[]){ SU_T("继续", "Resume"), SU_T("系统设置", "Settings"), SU_T("回到标题", "Title") });
        if (tip_left) su_strip(130, SU_WHITE, tip);
    } else if (now == CLEAR) {
        su_window(20, 112, SU_T("这关过了！", "Cleared!"));
        snprintf(text, sizeof text, new_best ? SU_T("新纪录 %d秒", "Record: %d s") : SU_T("用时 %d秒", "Time: %d s"), secs); su_text_mid(50, SU_GOLD, text);
        snprintf(text, sizeof text, SU_T("得分 %d", "Score %d"), score); su_text_mid(67, SU_WHITE, text);
        su_menu_draw(&menu, 90, (const char *const[]){ SU_T("下一关", "Next level"), SU_T("回到标题", "Title") });
    } else if (now == OVER) {
        su_window(24, 100, SU_T("灯灭了……", "Lights out..."));
        const int far = su_level_h() * 32 - 128 - LINE; snprintf(text, sizeof text, boss.here ? SU_T("首领还剩%d%%", "Boss: %d%% left") : SU_T("走了%d%%", "%d%% of the way"), boss.here ? boss.hp * 100 / boss.full : su_clamp(gone(), 0, far) * 100 / far);
        su_text_mid(54, SU_SKY, text);
        su_menu_draw(&menu, 82, (const char *const[]){ SU_T("再试这关", "Try again"), SU_T("回到标题", "Title") });
    } else {
        su_window(16, 124, SU_T("灯塔又亮了", "It shines!"));
        su_text_mid(46, SU_WHITE, SU_T("熔炉停下来", "The furnace")); su_text_mid(61, SU_WHITE, SU_T("机器安静了", "has gone cold."));
        su_text_mid(76, SU_WHITE, SU_T("船看得见岸", "Ships see home."));
        int all = 0; bool whole = true; for (int i = 0; i < STAGES; i++) { all += saved.best[i]; whole = whole && saved.best[i]; }
        if (whole) { snprintf(text, sizeof text, SU_T("八关共%d秒", "8 levels: %d s"), all); su_text_mid(97, SU_GOLD, text); }
        else su_text_mid(97, SU_GOLD, SU_T("谢谢你，守灯人", "Thank you!"));
        if (page_ticks > 90) su_text_mid(118, SU_SILVER, SU_T("按确定回标题", "OK: title"));
    }
}

// ---- the stand-in player ------------------------------------------------------------------------------------------
static const uint8_t settings_keys[] = { SU_DOWN, SU_DOWN, SU_OK, SU_OK, SU_UP, SU_UP, SU_OK, SU_DOWN, SU_OK, SU_DOWN, SU_DOWN, SU_DOWN, SU_OK, SU_DOWN, SU_DOWN, SU_OK, SU_UP, SU_OK, SU_OK };
static void autoplay(bool key[SU_KEYS], int tilt[2]) {
    const unsigned t = su_ticks();
    if (scene == 11) { tilt[0] = t < 90 ? 0 : t < 180 ? 60 : t < 270 ? -60 : 0; tilt[1] = t < 90 || t >= 360 ? 0 : t < 270 ? 0 : 60; return; }
    if (scene == 10) { const unsigned n = t / 30, last = sizeof settings_keys - 1; if (n < last) key[settings_keys[n]] = t % 30 < 12; else key[settings_keys[last]] = t < last * 30 + 45; return; }
    if (scene == 9 && now == PLAY) return;                            // somebody who does nothing
    if (scene == 13) { key[SU_OK] = now == PLAY && t > 200; return; }
    if (scene == 14 || scene == 15) return;
    if (now != PLAY) { key[SU_OK] = t % 40 < 12; return; }
    pilot(key);
    if (leaning) { tilt[0] = steady ? 0 : key[SU_DOWN] ? 50 : key[SU_UP] ? -50 : 0; key[SU_UP] = key[SU_DOWN] = false; }
    if (scene == 12 && gone() > 500) tilt[0] = 999;
}
static bool done(void) {
    if (scene == 10 || scene == 11) return su_ticks() > 690;
    if (scene == 13) return (now == PAUSE && page_ticks > 20) || su_ticks() > 900;
    if (scene == 14 || scene == 15) return su_ticks() > 120;
    if (scene == 0 || scene == 17) return now == ENDING || retries > 6;
    return (now == CLEAR || now == OVER || now == ENDING) && page_ticks > 20;
}
static void report(void) {
    if (scene <= 8 || scene == 17) {
        printf("level %d: %d levels won, %d tries lost, %d s, %d hits, %d lives lost, %d repaired, %d wrecked, score %d, boss %d of %d, %d of the way\n", stage + 1, wins, retries, secs, total_hurts, lost_lives, seen_fixed, wrecked, score, boss.hp, boss.full, gone());
        for (int l = 0; l < STAGES; l++) { run_open(l); bool good = true; for (int i = 0; i < script_len[l]; i++) { const spawn *s = &scripts[l][i]; if (s->kind != DRONE && pit_at(su_fx(s->x), start_y - su_fx(s->at))) { good = false; printf("level %d: entry %d stands in a hole\n", l + 1, i); } if (i && s->at + 110 < scripts[l][i - 1].at) { good = false; printf("level %d: entry %d is out of order\n", l + 1, i); } } su_check("nothing waits in a hole", good); }
    }
    if (scene >= 1 && scene <= 8) { su_check("the level can be won", wins == 1); su_check("in one to three minutes", secs >= 60 && secs <= 180); su_check("a turret was repaired", seen_fixed > 0); }
    if (scene == 0 || scene == 17) { su_check("all eight levels can be won", wins == STAGES && now == ENDING); su_check("with few tries lost", retries <= 2); record r; su_check("and that is saved", su_load(1, &r, sizeof r) && r.cleared == STAGES && r.finished); }
    if (scene == 9) su_check("doing nothing loses", now == OVER);
    if (scene == 10) { su_check("the settings change volume and brightness", su_volume_now() == 90 && su_light_now() == 50); su_check("and how it is steered, where there is a choice", now == TITLE && saved.tilt == !can_lean); }
    if (scene == 11) { su_check("the keeper on the title leans and turns with the hand", most_lean > SU_DEG(8) && most_turn > SU_DEG(20)); }
    if (scene == 12) su_check("a sensor that fails pauses the game, and the buttons finish it", lost_tilt == 1 && !leaning && wins == 1);
    if (scene == 13) su_check("lying down for long pauses", now == PAUSE);
}

const su_game game = { .id = "rivetcoast", .title = SU_T("铆钉海岸 Rivet Coast", "Rivet Coast"), .idle_secs = 120, .start = start, .tick = tick, .draw = draw, .autoplay = autoplay, .done = done, .report = report };
