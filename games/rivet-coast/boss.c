// Eight machines too big to run past. Each has a list of things it does when calm and one for when half of it is gone.
#include <string.h>
#include "rivet.h"

typedef enum { END, REST, AIM, FAN, WAVES, BEAM, SLAM, TWO, RINGS, CRABS, DRONES, ROLL, CARTS, CHARGE, NODES, POUR } act;
enum { DYING = 150, TURRET_SECS = 9 };
boss_t boss;
static int ladle; static fx ladle_y;                                  // the last boss's ladle swings from side to side

typedef struct { uint8_t obj, part; int16_t hp; uint8_t wide, deep, swing, pace; int8_t weak_y; uint8_t calm[8], angry[8]; } plan;
static const plan plans[STAGES] = {
    { OBJ_CRANE, OBJ_CLAW, 160, 40, 17, 22, 2, 12, { SLAM, AIM, SLAM, CRABS }, { SLAM, SLAM, AIM, CRABS, TWO } },
    { OBJ_PROW, OBJ_ANCHOR, 180, 32, 22, 12, 1, 18, { FAN, TWO, WAVES, ROLL }, { TWO, WAVES, FAN, TWO, ROLL } },
    { OBJ_SPIDER, OBJ_BOMB, 195, 37, 26, 34, 5, 4, { RINGS, FAN, DRONES, RINGS }, { RINGS, AIM, RINGS, FAN, DRONES } },
    { OBJ_LOCO, OBJ_CART, 210, 24, 29, 30, 2, 28, { CHARGE, CARTS, AIM, WAVES }, { CHARGE, CHARGE, CARTS, WAVES, AIM } },
    { OBJ_COIL, OBJ_NODE, 220, 28, 22, 0, 0, 6, { NODES, BEAM, FAN, DRONES }, { NODES, BEAM, AIM, NODES, FAN } },
    { OBJ_EEL, OBJ_LINK, 220, 20, 22, 0, 0, 20, { FAN, CHARGE, WAVES, AIM }, { CHARGE, FAN, CHARGE, WAVES, CRABS } },
    { OBJ_STAMPER, OBJ_FIST, 250, 37, 20, 14, 2, 14, { SLAM, TWO, BEAM, CRABS }, { TWO, SLAM, BEAM, TWO, ROLL } },
    { OBJ_FURNACE, OBJ_LADLE, 330, 45, 25, 0, 0, 22, { RINGS, POUR, FAN, WAVES, BEAM }, { POUR, RINGS, BEAM, WAVES, FAN, DRONES } },
};
static const uint8_t lasts[] = { [REST] = 46, [AIM] = 92, [FAN] = 96, [WAVES] = 112, [BEAM] = 138, [SLAM] = 96, [TWO] = 116, [RINGS] = 110, [CRABS] = 70, [DRONES] = 80, [ROLL] = 96, [CARTS] = 110, [CHARGE] = 170, [NODES] = 150, [POUR] = 150 };

SFX(sfx_roar, { SU_TRIANGLE, 90, 70, 130, 600, 60, 0 }, { SU_NOISE, 50, 160, 420, 600, 60, 0 });
SFX(sfx_hit, { SU_SQUARE, 16, 900, 600, 30, 0, 0 });
SFX(sfx_clank, { SU_SQUARE, 14, 2400, 2000, 30, 0, 0 });
SFX(sfx_weak, { SU_SQUARE, 22, 500, 1300, 40, 0, 0 });
SFX(sfx_ready, { SU_PULSE, 30, 700, 700, 60, 0, 0 }, { SU_PULSE, 30, 930, 930, 90, 0, 90 });
SFX(sfx_spit, { SU_SQUARE, 30, 520, 200, 110, 0, 0 });
SFX(sfx_charge, { SU_SINE, 44, 180, 1500, 900, 30, 0 });
SFX(sfx_steam, { SU_NOISE, 60, 400, 1800, 700, 120, 0 });

void boss_open(void) {
    su_mark m = { 0 }; su_mark_find(MARK_BOSS, 0, &m);
    const plan *p = &plans[stage];
    boss = (boss_t){ .id = stage, .x = su_fx(m.x), .y = su_fx(m.y), .hp = p->hp, .full = p->hp, .act = REST };
    boss.down = stage == LEVEL_TUNNEL; boss.open = stage != LEVEL_MELT; ladle = 0;
}

int boss_lane(void) { return boss.here && !boss.dead && boss.act == CHARGE && boss.beat < 112 ? su_int(boss.aim) : 0; }

static fx front(void) { return boss.y + su_fx(plans[boss.id].deep); }
bool boss_hit(fx x, fx y, int power) {
    const plan *p = &plans[boss.id];
    if (boss.dead || boss.down || su_abs(x - boss.x) > su_fx(p->wide) || y > front() || y < boss.y - su_fx(p->deep)) return false;
    const bool weak = su_abs(x - boss.x) < FX(13);
    if (!boss.open) { if (su_ticks() % 2) SU_PLAY(sfx_clank); return true; }      // the furnace door is shut
    boss.hp -= weak ? power * 2 : power; boss.hits = 4; score += 1;
    if (su_ticks() % 3 == 0) { if (weak) SU_PLAY(sfx_weak); else SU_PLAY(sfx_hit); }
    if (!boss.rage && boss.hp < boss.full / 2) { boss.rage = 1; SU_PLAY(sfx_roar); su_cam.shake = 5; boss.act = REST; boss.beat = boss.step = 0; tell(SU_T("它发火了！", "It is angry!"), 90); boom(boss.x - FX(16), boss.y, 0); }
    if (boss.hp > 0) return true;
    boss.hp = 0; boss.dead = 1; score += 200 + stage * 50; SU_PLAY(sfx_roar); song_stop();
    memset(shells, 0, sizeof shells); memset(sweeps, 0, sizeof sweeps); memset(drops, 0, sizeof drops); ladle = 0;
    for (int i = 0; i < FOES; i++) if (foes[i].kind != NOBODY && foes[i].kind != TURRET && foes[i].kind != GATE) { boom(foes[i].x, foes[i].y, 0); foes[i].kind = NOBODY; }
    return true;
}

static const fx lanes[3] = { FX(50), FX(80), FX(110) };
static void next_act(void) {
    const plan *p = &plans[boss.id]; const uint8_t *list = boss.rage ? p->angry : p->calm;
    if (boss.act != REST) { boss.act = REST; boss.beat = 0; return; }
    int n = 0; while (n < 8 && list[n] != END) n++;
    boss.act = list[(boss.step + (su_range(0, 5) == 0)) % n]; boss.step = (boss.step + 1) % n; boss.beat = 0;
    if (boss.act == CHARGE) boss.aim = me.x;
}

static void act_tick(void) {
    const plan *p = &plans[boss.id]; const int n = boss.beat++; const bool mad = boss.rage;
    const fx y = front(), home = me.y - su_fx(LINE);
    switch (boss.act) {
    case AIM: if (n == 8) SU_PLAY(sfx_ready); if (n >= 40 && n <= 64 + mad * 12 && (n - 40) % 12 == 0) { SU_PLAY(sfx_spit); shoot_at(boss.x, y, FX(1.7), 0, 0); } break;
    case FAN:
        if (n == 8) SU_PLAY(sfx_ready);
        if (n == 38 || (mad && n == 66)) { SU_PLAY(sfx_spit); const int k = n == 38 ? 2 : 1; for (int i = -k; i <= k; i++) shoot_at(boss.x, y, FX(1.4), i * (n == 38 ? 24 : 34) + (n == 38 ? 0 : 17), 1); }
        break;
    case WAVES: if (n == 6) SU_PLAY(sfx_ready); if (n == 40 || (mad && n == 92)) sweep_add(y, FX(1.55), false); break;
    case BEAM: if (n == 4) SU_PLAY(sfx_charge); if (n == 62) sweep_add(y, FX(1.6), true); if (n == 124 && mad) sweep_add(y, FX(1.5), false); break;
    case SLAM: if (n == 10) { SU_PLAY(sfx_ready); drop_add(me.x, me.y, 17, 50, p->part, mad); } if (mad && n == 46) drop_add(me.x, me.y, 17, 50, p->part, 0); break;
    case TWO: if (n == 10) { SU_PLAY(sfx_ready); const int safe = su_range(0, 2); for (int i = 0; i < 3; i++) if (i != safe) drop_add(lanes[i], me.y, 17, 58, p->part, 0); } break;
    case RINGS: if (n % (mad ? 12 : 17) == 8 && n < 64) drop_add(n < 14 ? me.x : su_fx(su_range(LEFT, RIGHT)), me.y, 14, 56, OBJ_BOMB, 0); if (n == 8) SU_PLAY(sfx_ready); break;
    case CRABS: if (n == 20 || n == 44 || (mad && n == 62)) foe_add(CRAB, boss.x + su_fx(n == 20 ? -30 : 30), y, 0); break;
    case DRONES: if (n == 20 || (mad && n == 50)) { foe *f = foe_add(DRONE, boss.x, boss.y, n == 20 ? 0 : 2); if (f) f->t = 60; } break;
    case ROLL: if (n == 24 || n == 60) foe_add(ROLLER, n == 24 ? me.x : lanes[su_range(0, 2)], y + FX(6), 0); if (n == 8) SU_PLAY(sfx_ready); break;
    case CARTS: if (n == 8) SU_PLAY(sfx_ready); if (n == 30) { const int safe = su_range(0, 2); for (int i = 0; i < 3; i++) if (i != safe) foe_add(CART, lanes[i], y, 0); } break;
    case NODES: if (n == 10 || (mad && n == 84)) { SU_PLAY(sfx_ready); const int safe = su_range(0, 2); for (int i = 0; i < 3; i++) if (i != safe) drop_add(lanes[i], me.y, 15, 56, OBJ_NODE, 2); } break;
    case POUR: if (n == 8) SU_PLAY(sfx_ready); if (n == 56) { ladle = su_range(0, 1) ? 1 : -1; ladle_y = 0; } break;
    case CHARGE:
        // It lines up, shakes, and comes down that lane.
        if (n < 46) { boss.x += su_clamp((boss.aim - boss.x) / 8, -FX(3), FX(3)); if (n == 4) SU_PLAY(sfx_charge); if (n > 20) su_cam.shake = 1; }
        else if (n < 110) { boss.y += FX(3.6); if (n == 46) SU_PLAY(sfx_roar); if (boss.y > me.y + FX(16)) boss.y = me.y + FX(16); if (su_abs(me.x - boss.x) < su_fx(p->wide + 5) && me.y < boss.y + su_fx(p->deep) && me.y > boss.y - su_fx(p->deep)) hurt(); }
        else boss.y += su_clamp((home - boss.y) / 7, -FX(4.5), 0);
        if (n == 169) boss.y = home;
        break;
    default: break;
    }
    if (boss.act == REST && boss.id == LEVEL_MELT) boss.open = boss.hp < boss.full && n > 4;
    if (n + 1 >= lasts[boss.act] - (boss.act == REST && mad ? 18 : 0)) {
        if (boss.id == LEVEL_TUNNEL && boss.act == REST) { if (boss.down) { boss.down = false; boss.t = 0; } }
        else if (boss.id == LEVEL_TUNNEL) { boss.down = true; boss.t = 0; SU_PLAY(sfx_steam); boss.aim = lanes[su_range(0, 2)]; }
        next_act();
    }
}

void boss_tick(void) {
    if (boss.hits) boss.hits--;
    if (boss.dead) {
        if (how != GOING) return;
        if (++boss.dead % 13 == 0 && boss.dead < DYING - 30) boom(boss.x + su_fx(su_range(-30, 30)), boss.y + su_fx(su_range(-12, 14)), boss.dead % 39 == 0);
        if (boss.dead == DYING - 30) { boom(boss.x, boss.y, 1); boom(boss.x - FX(20), boss.y, 1); boom(boss.x + FX(20), boss.y, 1); }
        if (boss.dead > DYING + 40) how = CLEARED;
        return;
    }
    if (!boss.here) return;
    if (boss.t++ == 0 && !boss.beat && boss.hp == boss.full && boss.act == REST && !boss.step) {
        song_boss(stage); SU_PLAY(sfx_roar); su_cam.shake = 4; tell(boss_names[stage], 130);
        for (int i = 0; i < 2; i++) { foe *f = foe_add(TURRET, su_fx(i ? RIGHT : LEFT), me.y - FX(5), 1); if (f) f->state = 1; }
    }
    if (me.dying) return;
    const plan *p = &plans[boss.id];
    if (p->swing && boss.act != CHARGE) { const fx want = su_fx(MIDDLE) + su_sin14((su_ang)(boss.t * p->pace * 90)) * 4 * p->swing; boss.x += su_clamp(want - boss.x, -FX(1.2), FX(1.2)); }
    if (boss.down && boss.beat > 14) boss.x = boss.aim ? boss.aim : boss.x;
    if (boss.id == LEVEL_MELT) boss.open = boss.act != REST || boss.beat > 22;      // the door opens for everything it does
    if (boss.here && !boss.down) for (int i = 0; i < FOES; i++) if (foes[i].kind == TURRET && foes[i].state == 2 && foes[i].arg == 1 && foes[i].t > TURRET_SECS * 60) { foes[i].state = 1; foes[i].t = 0; boom(foes[i].x, foes[i].y, 0); }
    act_tick();
    for (int i = 0; i < DROPS; i++) { const drop *d = &drops[i]; if (d->t > d->warn && d->what == 2 && d->t < d->warn + 48 && su_touch(d->x, d->y, me.x, me.y, d->radius)) hurt(); }
    if (ladle) {
        ladle_y += FX(2.1); const fx x = ladle > 0 ? ladle_y - FX(10) : FX(170) - ladle_y;
        if (su_abs(x - me.x) < FX(15) && !me.prone) hurt();
        if (ladle_y > FX(180)) ladle = 0;
    }
}

// ---- pictures ----------------------------------------------------------------------------------------------------
void boss_draw(void) {
    if (boss.y < me.y - FX(250) || boss.dead > DYING - 24) return;
    const plan *p = &plans[boss.id]; const int t = (int)su_ticks(), look = (boss.hits > 2 || (boss.dead && boss.dead % 10 < 3)) ? SU_FLASH : SU_PLAIN;
    su_pose q = { boss.x, boss.y, 0, SU_DEG(180), 0, 0 };
    int paint = boss.rage || boss.dead;
    if (boss.id == LEVEL_MELT) paint = !boss.open ? 0 : boss.rage || boss.dead ? 2 : 1;
    const int n = boss.beat;
    if (boss.here && !boss.dead) {
        q.roll = su_sin14((su_ang)(t * 700)) / 60; q.pitch = su_sin14((su_ang)(t * 500)) / 70;
        if (boss.act == WAVES && n > 12 && n < 46) q.pitch = n < 40 ? (n - 12) * 60 : -900;
        if (boss.act == CHARGE && n < 46) { q.roll = n & 2 ? 260 : -260; q.pitch = 500; }
        if (boss.act == CHARGE && n >= 46 && n < 110) q.pitch = -500;
        if ((boss.act == AIM || boss.act == FAN) && n > 10 && n < 40) q.heading = (su_ang)(q.heading + (n & 4 ? 300 : -300));
    }
    if (boss.dead) { q.roll = boss.dead * 14; q.alt = 0; }
    if (boss.id == LEVEL_TUNNEL) {
        static int rise; const int want = boss.down && boss.here ? 0 : 60; rise += su_clamp(want - rise, -3, 3);
        if (!boss.here) rise = 0;
        for (int i = 5; i > 0; i--) {                                  // the rest of it, loop after loop
            const int up = su_sin14((su_ang)(i * 9000 + t * 260)) / 900 + rise * (6 - i) / 9 - 14;
            su_pose l = { boss.x + su_sin14((su_ang)(i * 8000 + t * 300)) * 3 * i, boss.y - su_fx(8 + i * 11), su_fx(up - 8), SU_DEG(180), 0, 0 };
            if (rise > 6) su_draw_pose(OBJ_LINK, 0, &l, 0, look | SU_NO_SHADOW);
        }
        q.alt = su_fx(rise / 2 - 32 + (boss.act == CHARGE && n > 40 && n < 120 ? 0 : 4)); if (q.alt > 0) q.alt = 0;
        if (rise < 4) { if (t % 6 == 0) su_puff(boss.aim ? boss.aim : boss.x, boss.y, 1, 2, COLOR_WATERY, FX(0.8), 24, 5); return; }
    }
    su_draw_pose(p->obj, paint, &q, 0, look);
    if (boss.open && !boss.down) su_glow(boss.x, front(), 14, boss.act == BEAM && n < 62 ? 20 + n : 30, 200);
    if (boss.id == LEVEL_DOCKS && !boss.dead) { bool out = false; for (int i = 0; i < DROPS; i++) out = out || drops[i].t; if (!out) su_draw(OBJ_CLAW, 0, boss.x + FX(26), boss.y + FX(14), FX(22) + su_sin14((su_ang)(t * 500)) * 8, SU_DEG(180), 0, SU_PLAIN); }
    if (boss.act == CHARGE && n < 46 && !boss.dead && boss.here) for (int i = 0; i < 4; i++) { int sx, sy; if (su_project(boss.aim, front() + su_fx(12 + i * 20), 0, &sx, &sy)) su_arrow(sx, sy, 6, SU_DEG(180), (n + i * 3) % 12 < 6 ? SU_RED : SU_GOLD); }
    if (boss.act == POUR && n > 8 && n < 56) { su_glow(ladle >= 0 ? su_fx(30) : su_fx(130), me.y, 14, 30, n % 12 < 6 ? 220 : 90); }
    if (ladle) { const fx x = ladle > 0 ? ladle_y - FX(10) : FX(170) - ladle_y; su_pose l = { x, me.y, FX(10), SU_DEG(180), 0, (ladle > 0 ? 1 : -1) * 1200 }; su_draw_pose(OBJ_LADLE, 0, &l, 0, SU_PLAIN); su_glow(x, me.y, 16, 40, 210); }
}
