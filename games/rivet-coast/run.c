// The keeper and the way: running, jumping, lying down, holes, belts, jets, presses and trams.
#include <string.h>
#include "rivet.h"

enum { JUMP_TICKS = 42, DIVE_AFTER = 17, CYCLE = 168, TRAM_WARN = 62, TRAM_LONG = 112 };
keeper_t me; trap traps[TRAPS]; int trap_count, stage, score, stage_ticks, hurts, lost_lives, repaired, wrecked; fx start_y;
const char *tip; int tip_left; state how;
static int gust, gust_left, told; static fx arena_y;

SFX(sfx_jump, { SU_SQUARE, 26, 320, 720, 130, 0, 0 });
SFX(sfx_land, { SU_NOISE, 30, 420, 100, 70, 0, 0 });
SFX(sfx_ouch, { SU_TRIANGLE, 80, 480, 110, 240, 0, 0 }, { SU_NOISE, 50, 700, 100, 130, 0, 0 });
SFX(sfx_block, { SU_PULSE, 40, 1400, 900, 140, 0, 0 });
SFX(sfx_fall, { SU_TRIANGLE, 60, 700, 90, 420, 0, 0 }, { SU_NOISE, 60, 900, 200, 260, 4, 260 });
SFX(sfx_die, { SU_TRIANGLE, 80, 420, 60, 700, 0, 0 }, { SU_NOISE, 60, 500, 60, 420, 0, 60 });
SFX(sfx_jet, { SU_NOISE, 30, 500, 2200, 420, 30, 0 });
SFX(sfx_press, { SU_NOISE, 60, 260, 60, 200, 0, 0 }, { SU_TRIANGLE, 80, 110, 45, 220, 0, 0 });
SFX(sfx_bell, { SU_PULSE, 30, 1568, 0, 120, 0, 0 }, { SU_PULSE, 30, 1175, 0, 120, 0, 150 }, { SU_PULSE, 30, 1568, 0, 120, 0, 300 });

void tell(const char *what, int ticks) { tip = what; tip_left = ticks; }
bool pit_at(fx x, fx y) { return su_cell(su_int(x) >> 5, su_int(y) >> 5) == '~'; }
int push_at(fx x, fx y) { const int c = su_cell(su_int(x) >> 5, su_int(y) >> 5); return c == '<' ? -1 : c == '>' ? 1 : 0; }

static void aim_camera(bool at_once) {
    const fx x = su_fx(MIDDLE) + (me.x - su_fx(MIDDLE)) * 30 / 100;
    const int low_down = boss.here ? 132 : 122;                       // a boss needs room above
    su_cam.clear = 1;
    if (at_once) su_cam.ay = low_down; else if (su_ticks() % 4 == 0) su_cam.ay += su_clamp(low_down - su_cam.ay, -1, 1);
    if (at_once) { su_cam.x = x; su_cam.y = me.y; return; }
    su_cam.x += (x - su_cam.x) / 9; su_cam.y += (me.y - su_cam.y) / 6;
}

void run_open(int which) {
    stage = which; su_level_open(which);
    start_y = su_fx(su_level_h() * 32 - 48);
    me = (keeper_t){ .x = su_fx(MIDDLE), .y = start_y, .hearts = HEARTS, .lives = LIVES, .level = 1 };
    me.z = low(me.x, me.y);
    su_mark m = { 0 }; su_mark_find(MARK_BOSS, 0, &m); arena_y = su_fx(m.y + LINE);
    trap_count = 0;
    static const uint8_t kinds[] = { MARK_JET, MARK_STAMP, MARK_TRAM };
    for (unsigned k = 0; k < sizeof kinds; k++) for (int i = 0; trap_count < TRAPS && su_mark_find(kinds[k], i, &m); i++) traps[trap_count++] = (trap){ m.x, m.y, kinds[k], kinds[k] == MARK_TRAM ? 0 : (int16_t)((m.x * 2 + i * 37) % CYCLE) };
    score = stage_ticks = hurts = lost_lives = repaired = wrecked = 0; how = GOING; tip_left = 0; gust = 0; gust_left = 200; told = 0;
    foes_open(); boss_open(); aim_camera(true); su_rain(0);
}

// A jet, or a press: at rest, about to, and then it does.
int trap_phase(const trap *t) { const int n = t->t % CYCLE; return n < 92 ? QUIET : n < 126 ? READY : BLOWS; }

#ifdef RC_LOG
#include <stdio.h>
void hurt_at(const char *f, int l) { if (!(me.safe || me.dying || how != GOING || boss.dead)) printf("  hit %s:%d at %d (%d) act %d %s\n", f, l, gone(), gone() / 256, boss.here ? boss.act : -1, me.shield ? "shield" : ""); (hurt)(); }
#endif
void (hurt)(void) {
    if (me.safe || me.dying || how != GOING || boss.dead) return;
    if (me.shield) { me.shield = me.shield > 90 ? me.shield - 90 : 1; me.safe = 30; SU_PLAY(sfx_block); su_puff(me.x, me.y, 14, 10, SU_SKY, FX(1.2), 22, 4); return; }
    hurts++; me.hearts--; me.safe = 100; me.stun = 14; su_cam.shake = 5; SU_PLAY(sfx_ouch);
    su_puff(me.x, me.y, 14, 12, SU_RED, FX(1.1), 26, 6);
    if (me.hearts > 0) return;
    me.dying = true; me.dead = 0; me.prone = false; lost_lives++; SU_PLAY(sfx_die);
}

static void reborn(void) {
    if (--me.lives <= 0) { how = BEATEN; return; }
    me.hearts = HEARTS; me.dying = false; me.safe = 150; me.gun = RIVETS; me.level = 1; me.stun = 0; me.shield = 0;
}

static void traps_tick(void) {
    for (int i = 0; i < trap_count; i++) {
        trap *t = &traps[i]; const fx x = su_fx(t->x), y = su_fx(t->y); const int ahead = su_int(me.y - y);
        if (t->what == MARK_TRAM) {
            // It rings when the keeper comes near, so that running on means running into it.
            if (t->t == 0) { if (ahead < 112 && ahead > 40) { t->t = 1; SU_PLAY(sfx_bell); } continue; }
            if (t->t < 400) t->t++;
            const int at = (t->t - TRAM_WARN) * 3 - 60;
            if (t->t > TRAM_WARN && su_abs(ahead) < 18 && su_abs(su_int(me.x) - at) < 34 && me.z - low(me.x, me.y) < FX(19)) hurt();
            continue;
        }
        t->t++;
        if (ahead > 240 || ahead < -70) continue;
        const int was = (t->t - 1) % CYCLE, now = trap_phase(t);
        if (was == 125) { if (t->what == MARK_JET) SU_PLAY(sfx_jet); else { SU_PLAY(sfx_press); if (ahead < 130) su_cam.shake = 2; su_puff(x, y, 2, 10, COLOR_DUST, FX(1.1), 24, 4); } }
        if (now == BLOWS && su_touch(me.x, me.y, x, y, t->what == MARK_JET ? 13 : 20) && me.z - low(me.x, me.y) < FX(30)) hurt();
    }
}

static void weather(void) {
    // In the canyon the wind comes in gusts, and says so first.
    if (stage == LEVEL_CANYON) {
        if (--gust_left <= 0) { gust_left = gust ? su_range(170, 300) : 150; gust = gust ? 0 : su_range(0, 1) ? 1 : -1; if (gust) tell(gust < 0 ? SU_T("风往左吹", "Wind: left") : SU_T("风往右吹", "Wind: right"), 90); }
        if (gust && gust_left < 120 && !me.prone) me.x += gust * FX(0.42);
    }
}

static void walk(const su_input *in, int steer) {
    const bool ice = stage == LEVEL_SNOW && !me.air;
    const fx top = me.quick ? FX(2.0) : FX(1.5), want = me.prone || me.stun ? 0 : top * steer / 100;
    if (!me.air) me.vx += (want - me.vx) * (ice ? 6 : 34) / 100;
    else if (steer) me.vx += (want - me.vx) * 14 / 100;             // in the air it keeps the way it had: one key at a time is enough
    me.x += me.vx;
    if (!me.air) me.x += push_at(me.x, me.y) * FX(0.55);
    if (me.x < su_fx(LEFT)) { me.x = su_fx(LEFT); if (me.vx < 0) me.vx = 0; }
    if (me.x > su_fx(RIGHT)) { me.x = su_fx(RIGHT); if (me.vx > 0) me.vx = 0; }

    // Forward, all by itself.
    fx gate; me.stopped = false;
    fx ahead = me.prone || me.stun ? 0 : me.air ? FX(1.3) : FX(0.92);
    if (boss.here || me.y - ahead < arena_y) { ahead = su_clamp(me.y - arena_y, 0, ahead); me.stopped = ahead == 0; }
    if (gate_shut(&gate) && me.y - ahead < gate + FX(72)) { ahead = su_clamp(me.y - gate - FX(72), 0, ahead); me.stopped = true; }
    me.y -= ahead;

    // Up at once. Still held in the air, it comes down again and lies flat for as long as it is held.
    if (in->hit[SU_OK] && !me.air && !me.stun) { me.air = true; me.prone = false; me.vz = FX(2.48); me.dive = 0; SU_PLAY(sfx_jump); su_puff(me.x, me.y, 1, 5, COLOR_DUST, FX(0.6), 18, 3); }
    const bool hole = pit_at(me.x, me.y); const fx floor = low(me.x, me.y);
    if (me.air) {
        if (in->down[SU_OK] && me.dive >= 0) me.dive++; else me.dive = -1;
        if (me.dive > DIVE_AFTER) me.vz = -FX(2.9); else me.vz -= FX(0.118);
        me.z += me.vz;
        if (!hole && me.z <= floor) { me.prone = me.dive > DIVE_AFTER; me.z = floor; me.air = false; me.vz = 0; SU_PLAY(sfx_land); su_puff(me.x, me.y, 1, me.prone ? 9 : 5, COLOR_DUST, FX(0.7), 20, 3); }
        else if (hole && me.vz < 0 && !pit_at(me.x, me.y - FX(9)) && me.z < low(me.x, me.y - FX(20)) + FX(2)) { me.y -= FX(9); me.z = low(me.x, me.y); me.air = me.prone = false; me.vz = 0; SU_PLAY(sfx_land); su_puff(me.x, me.y, 1, 6, COLOR_DUST, FX(0.7), 20, 3); }      // just short: up by the hands
    } else if (!hole) { me.z = floor; if (me.prone && !in->down[SU_OK]) me.prone = false; }
    else {
        // The edge forgives a little.
        const bool edge = !pit_at(me.x, me.y + FX(8)) || !pit_at(me.x, me.y - FX(6)) || !pit_at(me.x + FX(5), me.y) || !pit_at(me.x - FX(5), me.y);
        if (!edge) { me.air = true; me.vz = 0; me.dive = -1; }
    }
    if (hole && me.air && me.z < floor + FX(3)) {
        // Fallen in. The rope of the lantern pulls the keeper out on the far side.
        me.fell = true; SU_PLAY(sfx_fall); su_puff(me.x, me.y, 4, 18, stage == LEVEL_MELT ? SU_ORANGE : stage == LEVEL_DOCKS || stage == LEVEL_TUNNEL ? COLOR_WATERY : COLOR_DUST, FX(1.3), 34, 8);
        me.safe = 0; me.shield = 0; hurt();
        for (int i = 0; i < 100 && pit_at(me.x, me.y); i++) {
            me.y -= FX(1);
            if (i == 40) for (int d = 0; d < 100; d += 8) { if (!pit_at(me.x - su_fx(d), me.y) && me.x - su_fx(d) > su_fx(LEFT)) { me.x -= su_fx(d); break; } if (!pit_at(me.x + su_fx(d), me.y) && me.x + su_fx(d) < su_fx(RIGHT)) { me.x += su_fx(d); break; } }
        }
        me.y -= FX(5); me.z = low(me.x, me.y); me.air = false; me.vx = 0; me.vz = 0;
    }
    if (!me.stopped && !me.prone && !me.air) { me.run++; if (me.run % 16 == 0) su_puff(me.x, me.y + FX(4), 1, 1, COLOR_DUST, FX(0.4), 16, 2); }
}

void run_tick(const su_input *in, int steer) {
    if (tip_left > 0) tip_left--;
    if (how != GOING) return;
    stage_ticks++;
    if (me.safe > 0) me.safe--;
    if (me.stun > 0) me.stun--;
    if (me.shield > 0) me.shield--;
    if (me.quick > 0) me.quick--;
    if (me.dying) {
        me.vx = 0; if (me.air && !pit_at(me.x, me.y)) { me.vz -= FX(0.118); me.z += me.vz; if (me.z < low(me.x, me.y)) { me.z = low(me.x, me.y); me.air = false; } }
        if (++me.dead > 100) reborn();
    } else { walk(in, steer); weather(); fire(); }
    traps_tick(); foes_tick(); boss_tick();
    if (stage == 0) {                                                // the first level says what the keys do, each thing when it is needed
        const int far = gone();
        if (told == 0) { told = 1; tell(SU_T("自己会跑会开火", "You run and fire"), 170); }
        else if (told == 1 && far > 170) { told = 2; tell(SU_T("短按确定：跳", "Tap OK to jump"), 200); }
        else if (told == 2 && far > 470) { told = 3; tell(SU_T("前面断了，跳！", "A gap! Jump!"), 150); }
    }
    if (me.y <= arena_y + FX(2) && !boss.here && !boss.dead) boss.here = true;
    aim_camera(false);
}

// ---- pictures ----------------------------------------------------------------------------------------------------
void run_sky(void) {
    static const struct { uint8_t bright; uint32_t shade, light; } sky[STAGES] = {
        { 15, 0x6c6a98, 0xfff0d8 }, { 14, 0x5c6484, 0xf4f4f0 }, { 15, 0x7a5070, 0xffe6c0 }, { 11, 0x5a4470, 0xffc898 }, { 14, 0x5c70a8, 0xe8f2ff }, { 5, 0x24385c, 0xdcf2d4 }, { 9, 0x50406c, 0xffe0b4 }, { 9, 0x64305a, 0xffd0a8 } };
    su_sky(sky[stage].bright, sky[stage].shade, sky[stage].light);
}

static void keeper_draw(void) {
    if (me.safe && !me.dying && me.safe % 8 < 3) return;
    su_pose p = { me.x, me.y, me.z - low(me.x, me.y), (su_ang)(me.vx / 12), 0, 0 };      // the gun goes round with the way it runs
    if (p.alt < 0) p.alt = 0;
    p.heading = (su_ang)su_clamp(me.vx / 13, -7300, 7300); p.roll = su_clamp(me.vx / 60, -1600, 1600);
    if (!me.stopped && !me.air && !me.prone) { const int swing = su_sin14((su_ang)(me.run * 2048)); p.heading = (su_ang)(p.heading + swing / 12); p.pitch = 500; }   // shoulders turn with the steps, so both sides show
    int obj = OBJ_RUN, frame = me.run / 4;
    if (me.dying) { obj = OBJ_DIE; frame = su_clamp(me.dead / 9, 0, su_def_of(OBJ_DIE)->frames - 1); p.heading = 0; p.roll = 0; }
    else if (me.stun) { obj = OBJ_HURT; frame = 0; }
    else if (me.air) { obj = OBJ_JUMP; frame = me.vz < 0; p.pitch = me.dive > DIVE_AFTER ? -3600 : me.vz > 0 ? 900 : -700; }
    else if (me.prone) { obj = OBJ_PRONE; frame = su_frame(OBJ_PRONE); p.roll = 0; }
    else if (me.stopped) { if (su_abs(me.vx) < FX(0.25)) { obj = OBJ_IDLE; frame = su_frame(OBJ_IDLE); } else frame = (int)su_ticks() / 4; }
    su_draw_pose(obj, 0, &p, frame, SU_PLAIN);
    if (stage >= LEVEL_TUNNEL) su_glow(me.x, me.y, 12, 60, stage == LEVEL_TUNNEL ? 190 : 120);
    if (me.shield) su_glow(me.x, me.y, 12, 26, me.shield > 90 || me.shield % 16 < 8 ? 200 : 60);
}

static void traps_draw(void) {
    for (int i = 0; i < trap_count; i++) {
        const trap *t = &traps[i]; const fx x = su_fx(t->x), y = su_fx(t->y); const int ahead = su_int(me.y - y), phase = trap_phase(t), n = t->t % CYCLE;
        if (ahead > 215 || ahead < -60) continue;
        if (t->what == MARK_TRAM) {
            if (t->t > 0 && t->t < TRAM_WARN && t->t % 16 < 9) { su_glow(su_fx(34), y, 10, 26, 220); su_glow(su_fx(126), y, 10, 26, 220); }
            const int at = (t->t - TRAM_WARN) * 3 - 60;
            if (t->t > TRAM_WARN && at < 230) { su_draw(OBJ_TRAM, 0, su_fx(at), y, 0, TURNED, 0, SU_STIFF); su_glow(su_fx(at + 30), y, 8, 46, 200); }
        } else if (t->what == MARK_JET) {
            su_draw(OBJ_JET, phase != QUIET, x, y, 0, TURNED, 0, SU_NO_SHADOW);
            if (phase == READY && n % 8 < 4) su_glow(x, y, 4, 26, 190);
            if (phase == BLOWS) {
                const int obj = stage == LEVEL_SNOW ? OBJ_SPARK : stage == LEVEL_TUNNEL ? OBJ_STEAM : OBJ_FLAME;
                su_draw(obj, 0, x, y, 0, TURNED, n / 4, SU_NO_SHADOW); if (obj != OBJ_STEAM) su_glow(x, y, 16, 52, 220);
            }
        } else {
            const int up = phase == QUIET ? (n < 30 ? n * 60 / 30 : 60) : phase == READY ? 60 + (n % 6 < 3) : n < 130 ? (130 - n) * 15 : 0;
            su_draw(OBJ_STAMP, 0, x, y, su_fx(up), TURNED, 0, SU_STIFF);
            if (phase == READY) su_glow(x, y, 2, 30, n % 10 < 5 ? 210 : 90);
        }
    }
}

static void air_draw(void) {                                          // snow, wind, embers
    const int t = (int)su_ticks();
    if (stage == LEVEL_SNOW) for (int i = 0; i < 26; i++) { const unsigned h = (unsigned)i * 2654435761u; su_pixel((int)((h >> 9) % SU_W + (unsigned)(su_sin14((su_ang)(t * 200 + (int)h)) / 4000 + 4)) % SU_W, (int)((h >> 17) + (unsigned)t * (1 + (h & 1)) / 2) % SU_H, COLOR_SNOWFLAKE); }
    if (stage == LEVEL_MELT) for (int i = 0; i < 14; i++) { const unsigned h = (unsigned)i * 2654435761u; su_pixel((int)((h >> 9) % SU_W), SU_H - 1 - (int)((h >> 17) + (unsigned)t * (1 + (h & 1)) / 2) % SU_H, i & 1 ? SU_ORANGE : SU_GOLD); }
    if (stage == LEVEL_CANYON && gust) for (int i = 0; i < 12; i++) {
        const unsigned h = (unsigned)i * 2654435761u; const int x = (int)((h >> 9) + (unsigned)t * 3) % (SU_W + 20) - 10, y = (int)(h >> 17) % SU_H;
        if (gust_left < 130) su_rect(gust > 0 ? x : SU_W - x, y, 5, 1, SU_SILVER);
    }
}

void run_draw(void) { traps_draw(); foes_draw(); boss_draw(); keeper_draw(); air_draw(); }
