// Machines that have run wild, what they shoot, what the keeper shoots, and what can be picked up.
#include <string.h>
#include <stdio.h>
#include "rivet.h"

foe foes[FOES]; shot shots[SHOTS]; shell shells[SHELLS]; sweep sweeps[SWEEPS]; drop drops[DROPS];
static blast blasts[BLASTS];
static int next_spawn;
static const uint8_t toughness[] = { [CRAB] = 3, [GUNNER] = 4, [DRONE] = 3, [ROLLER] = 4, [TURRET] = 10, [BEAMER] = 13, [GATE] = 34, [MINE] = 1, [CART] = 9, [ITEM] = 1 };
static const uint8_t width[] = { [CRAB] = 12, [GUNNER] = 10, [DRONE] = 12, [ROLLER] = 13, [TURRET] = 12, [BEAMER] = 11, [GATE] = 44, [MINE] = 7, [CART] = 16, [ITEM] = 12 };

SFX(sfx_gun, { SU_NOISE, 15, 3200, 900, 34, 0, 0 });
SFX(sfx_spread, { SU_NOISE, 22, 2400, 500, 60, 0, 0 });
SFX(sfx_heavy, { SU_NOISE, 30, 900, 200, 120, 0, 0 }, { SU_TRIANGLE, 40, 240, 90, 120, 0, 0 });
SFX(sfx_zap, { SU_PULSE, 18, 1800, 700, 70, 0, 0 });
SFX(sfx_tick, { SU_SQUARE, 14, 1500, 1100, 24, 0, 0 });
SFX(sfx_boom, { SU_NOISE, 60, 800, 60, 300, 0, 0 }, { SU_TRIANGLE, 60, 160, 50, 260, 0, 0 });
SFX(sfx_huge, { SU_NOISE, 80, 600, 40, 900, 0, 0 }, { SU_TRIANGLE, 80, 120, 35, 800, 0, 40 });
SFX(sfx_take, { SU_PULSE, 36, 660, 0, 80, 2, 0 }, { SU_PULSE, 36, 988, 0, 80, 2, 70 }, { SU_PULSE, 36, 1319, 0, 180, 2, 140 });
SFX(sfx_fix, { SU_SQUARE, 34, 900, 900, 50, 0, 0 }, { SU_SQUARE, 34, 1100, 1100, 50, 0, 80 }, { SU_PULSE, 44, 784, 0, 120, 2, 170 }, { SU_PULSE, 44, 1175, 0, 320, 2, 270 });
SFX(sfx_aim, { SU_PULSE, 22, 1040, 0, 50, 0, 0 });
SFX(sfx_spit, { SU_SQUARE, 26, 620, 260, 90, 0, 0 });
SFX(sfx_charge, { SU_SINE, 40, 220, 1400, 760, 30, 0 });
SFX(sfx_sweep, { SU_NOISE, 50, 3000, 800, 420, 0, 0 }, { SU_PULSE, 34, 1500, 300, 360, 0, 0 });

void foes_open(void) {
    memset(foes, 0, sizeof foes); memset(shots, 0, sizeof shots); memset(shells, 0, sizeof shells); memset(sweeps, 0, sizeof sweeps); memset(drops, 0, sizeof drops); memset(blasts, 0, sizeof blasts);
    next_spawn = 0;
}

foe *foe_add(kind k, fx x, fx y, int arg) {
    for (int i = 0; i < FOES; i++) if (foes[i].kind == NOBODY) {
        foes[i] = (foe){ .x = x, .y = y, .kind = (uint8_t)k, .hp = toughness[k] + (k != MINE && k != ITEM ? stage * toughness[k] / 24 : 0), .arg = arg, .t = su_range(0, 40), .heading = SU_DEG(180) };
        foes[i].z = k == DRONE ? FX(26) : 0;
        return &foes[i];
    }
    return NULL;
}

void shoot(fx x, fx y, fx vx, fx vy, int paint) {
    for (int i = 0; i < SHELLS; i++) if (shells[i].life <= 0) { shells[i] = (shell){ x, y, FX(12), vx, vy, 260, (uint8_t)paint }; return; }
}
void shoot_at(fx x, fx y, fx speed, int off, int paint) {
    const su_ang way = (su_ang)(su_toward(me.x - x, me.y - y) + SU_DEG(off));
    shoot(x, y, su_ahead_x(way, speed), su_ahead_y(way, speed), paint);
}
void sweep_add(fx y, fx speed, bool high) {
    for (int i = 0; i < SWEEPS; i++) if (!sweeps[i].on) { sweeps[i] = (sweep){ y, speed, true, high }; SU_PLAY(sfx_sweep); return; }
}
void drop_add(fx x, fx y, int radius, int warn, int obj, int what) {
    for (int i = 0; i < DROPS; i++) if (!drops[i].t) { drops[i] = (drop){ su_clamp(x, su_fx(LEFT - 4), su_fx(RIGHT + 4)), y, 1, (int16_t)warn, obj == OBJ_BOMB ? 1 : 26, (uint8_t)radius, (uint8_t)obj, (uint8_t)what }; return; }
}
void boom(fx x, fx y, int big) {
    static int n; blasts[n] = (blast){ x, y, 1, (uint8_t)big }; n = (n + 1) % BLASTS;
    su_puff(x, y, 10, big ? 24 : 12, SU_ORANGE, big ? FX(1.9) : FX(1.3), big ? 46 : 30, 8); su_puff(x, y, 12, big ? 14 : 6, COLOR_SMOKE, big ? FX(1.0) : FX(0.7), 50, 0); su_puff(x, y, 14, 5, SU_GOLD, FX(1.8), 24, 10);
    if (big) { SU_PLAY(sfx_huge); su_cam.shake = 7; } else SU_PLAY(sfx_boom);
}

bool gate_shut(fx *y) {
    for (int i = 0; i < FOES; i++) if (foes[i].kind == GATE && foes[i].state == 0) { *y = foes[i].y; return true; }
    return false;
}

// ---- the keeper's gun --------------------------------------------------------------------------------------------
static void shot_add(fx x, fx y, su_ang way, fx speed, int power, bool ours) {
    for (int i = 0; i < SHOTS; i++) if (shots[i].life <= 0) {
        shots[i] = (shot){ x, y, su_ahead_x(way, speed), su_ahead_y(way, speed), (int16_t)(FX(172) / speed), ours ? RIVETS : (uint8_t)me.gun, (uint8_t)power, 0, ours }; return;
    }
}
void fire(void) {
    if (me.cool > 0) { me.cool--; return; }
    if (me.stun || me.dying || boss.dead) return;
    static const uint8_t wait[] = { 9, 5, 12, 13, 22, 10 };
    const su_ang way = (su_ang)(su_clamp(me.vx / 16, -4600, 4600));
    const fx x = me.x + su_ahead_x(way, FX(14)), y = me.y + su_ahead_y(way, FX(14));
    const bool two = me.level > 1;
    me.cool = wait[me.gun] - (two ? wait[me.gun] / 4 : 0);
    switch (me.gun) {
    case SPREAD: for (int i = two ? -2 : -1; i <= (two ? 2 : 1); i++) shot_add(x, y, (su_ang)(way + SU_DEG(11) * i), FX(4.6), 1, false); SU_PLAY(sfx_spread); break;
    case PIERCE: shot_add(x, y, way, FX(6), 2, false); SU_PLAY(sfx_zap); break;
    case BLAST: shot_add(x, y, way, FX(3.8), 3, false); SU_PLAY(sfx_heavy); break;
    case SEEKER: shot_add(x, y, way, FX(3.9), 1, false); SU_PLAY(sfx_zap); break;
    default: shot_add(x, y, way, FX(5), 1, false); SU_PLAY(sfx_gun);
    }
}

static const uint8_t worth[] = { [CRAB] = 10, [GUNNER] = 15, [DRONE] = 15, [ROLLER] = 10, [TURRET] = 20, [BEAMER] = 25, [GATE] = 50, [MINE] = 5, [CART] = 20, [ITEM] = 0 };
void damage(foe *f, int power) {
    if (f->kind == NOBODY || f->kind == ITEM || f->state) return;
    f->hp -= power; f->flash = 4;
    if (f->hp > 0) { if (su_ticks() % 3 == 0) SU_PLAY(sfx_tick); return; }
    score += worth[f->kind]; boom(f->x, f->y, f->kind == GATE); wrecked++;
    if (f->kind == TURRET) { f->state = 1; f->t = 0; if (stage == 0 && !repaired) tell(SU_T("碰一下，能修好", "Touch to repair"), 200); }
    else if (f->kind == GATE) { f->state = 1; tell(SU_T("闸门开了！", "Gate is open!"), 90); if (me.hearts < HEARTS) me.hearts++; }
    else f->kind = NOBODY;
}

static bool target(const foe *f) { return f->kind != NOBODY && f->kind != ITEM && f->state == 0; }
static foe *nearest(fx x, fx y, int reach) {
    foe *best = NULL; fx far = su_fx(reach);
    for (int i = 0; i < FOES; i++) if (target(&foes[i]) && foes[i].y < y) { const fx d = su_len(foes[i].x - x, foes[i].y - y); if (d < far) { far = d; best = &foes[i]; } }
    return best;
}

static void shots_tick(void) {
    for (int i = 0; i < SHOTS; i++) {
        shot *s = &shots[i];
        if (s->life <= 0) continue;
        s->life--;
        if (s->arm == SEEKER && !(s->life & 1)) {
            fx tx = 0, ty = 0; const foe *f = nearest(s->x, s->y, 130); bool some = f;
            if (f) { tx = f->x; ty = f->y; } else if (boss.here && !boss.dead) { tx = boss.x; ty = boss.y; some = true; }
            if (some) { const su_ang now = su_toward(s->vx, s->vy), want = su_toward(tx - s->x, ty - s->y), way = (su_ang)(now + su_clamp(su_turn_to(now, want), -SU_DEG(8), SU_DEG(8))); s->vx = su_ahead_x(way, FX(3.9)); s->vy = su_ahead_y(way, FX(3.9)); }
        }
        s->x += s->vx; s->y += s->vy;
        bool struck = false;
        for (int k = 0; k < FOES; k++) {
            foe *f = &foes[k]; const int w = width[f->kind];
            if (!target(f) || s->hit == k + 1) continue;
            if (su_abs(su_int(f->x - s->x)) > w || su_abs(su_int(f->y - s->y)) > (f->kind == GATE ? 12 : w)) continue;
            s->hit = (uint8_t)(k + 1); damage(f, s->power); struck = true; break;
        }
        if (!struck && boss.here && boss_hit(s->x, s->y, s->power)) { struck = true; s->life = s->arm == PIERCE ? 0 : s->life; }
        if (!struck) continue;
        su_puff(s->x, s->y, 12, 2, SU_GOLD, FX(1.1), 12, 4);
        if (s->arm == BLAST) {
            for (int k = 0; k < FOES; k++) if (target(&foes[k]) && k + 1 != s->hit && su_touch(foes[k].x, foes[k].y, s->x, s->y, 34)) damage(&foes[k], 2);
            su_puff(s->x, s->y, 10, 10, SU_ORANGE, FX(1.5), 22, 4);
        }
        if (s->arm != PIERCE) s->life = 0;
    }
}

// ---- what comes at the keeper ------------------------------------------------------------------------------------
static int above(void) { return su_int(me.z - low(me.x, me.y)); }       // units over the ground
static void shells_tick(void) {
    for (int i = 0; i < SHELLS; i++) {
        shell *s = &shells[i];
        if (s->life <= 0) continue;
        s->life--; s->x += s->vx; s->y += s->vy;
        if (s->y > me.y + FX(60) || s->x < 0 || s->x > su_fx(160)) { s->life = 0; continue; }
        if (!me.prone && above() < 14 && su_touch(s->x, s->y, me.x, me.y, 8)) { s->life = 0; hurt(); }      // it flies at chest height: over somebody who lies, under somebody who jumps
    }
    for (int i = 0; i < SWEEPS; i++) {
        sweep *s = &sweeps[i];
        if (!s->on) continue;
        s->y += s->vy;
        if (s->y > me.y + FX(70)) { s->on = false; continue; }
        if (su_abs(s->y - me.y) < FX(5) && (s->high ? !me.prone : above() < 7)) hurt();
    }
    for (int i = 0; i < DROPS; i++) {
        drop *d = &drops[i];
        if (!d->t) continue;
        if (++d->t == d->warn) {
            SU_PLAY(sfx_boom); su_cam.shake = 4; su_puff(d->x, d->y, 2, 12, COLOR_DUST, FX(1.4), 26, 5);
            if (su_touch(d->x, d->y, me.x, me.y, d->radius) && above() < 18) hurt();
            if (d->obj == OBJ_BOMB) boom(d->x, d->y, 0);
            if (d->what == 1) sweep_add(d->y, FX(1.5), false);
        }
        if (d->t > d->warn + d->stay + 20) d->t = 0;
    }
}

static void take(foe *f) {
    SU_PLAY(sfx_take); su_puff(f->x, f->y, 14, 14, SU_GOLD, FX(1.0), 34, 4); score += 10;
    static const char *const names[] = { SU_T("连铆：打得更快", "Rapid rivets"), SU_T("散钉：三路齐发", "Spread nails"), SU_T("穿钢：一穿到底", "Piercing bolt"), SU_T("爆铆：炸一片", "Blast rivet"), SU_T("寻铁：自己会拐", "Seeker rivet"), SU_T("护盾：挡几下", "Shield"), SU_T("飞靴：走位更快", "Quick boots"), SU_T("加油：补一格血", "One heart back") };
    tell(names[f->arg], 110);
    if (f->arg == SHIELD_BOX) me.shield = 540; else if (f->arg == BOOTS) me.quick = 900; else if (f->arg == CAN) { if (me.hearts < HEARTS) me.hearts++; }
    else { const arm a = (arm)(f->arg + 1); me.level = a == me.gun ? 2 : 1; me.gun = a; me.cool = 0; }
    f->kind = NOBODY;
}

static void think(foe *f) {
    const fx dx = me.x - f->x, dy = me.y - f->y; const bool near = dy < FX(185);
    f->t++; if (f->flash) f->flash--;
    if (f->y > me.y + FX(64) || (f->kind == DRONE && f->y < me.y - FX(260))) { f->kind = NOBODY; return; }
    switch (f->kind) {
    case CRAB: {
        // Straight for the keeper, over holes with a hop.
        const bool hole = pit_at(f->x, f->y + FX(8)) || pit_at(f->x, f->y);
        f->z = hole ? su_clamp(f->z + FX(1.6), 0, FX(14)) : su_clamp(f->z - FX(1.4), 0, FX(14));
        if (near) { f->y += FX(0.62) + stage * FX(0.03); f->x += su_clamp(dx / 40, -FX(0.55), FX(0.55)); f->heading = su_toward(dx, dy); }
        break; }
    case GUNNER: {
        if (!near) break;
        const int n = f->t % (stage < 3 ? 130 : 112);
        f->heading = su_toward(dx, dy);
        if (n < 70) { const fx step = f->arg & 1 ? -FX(0.5) : FX(0.5); if (!pit_at(f->x + step * 16, f->y) && f->x + step > su_fx(LEFT) && f->x + step < su_fx(RIGHT)) f->x += step; else f->arg ^= 1; }
        if (n == 76) SU_PLAY(sfx_aim);
        if (n >= 76 && n < 104) f->flash = n % 8 < 3 ? 2 : 0;       // half a second before it shoots
        if (n == 104 && dy > FX(24)) { SU_PLAY(sfx_spit); if (stage < 5) shoot_at(f->x, f->y, FX(1.35), 0, 0); else { shoot_at(f->x, f->y, FX(1.4), -11, 0); shoot_at(f->x, f->y, FX(1.4), 11, 0); } }
        break; }
    case DRONE: {
        // It keeps ahead, swings from side to side, shoots three times and then goes.
        const int n = f->t % 96; const bool leaving = f->t > 420;
        if (!near && !leaving && dy > FX(190)) break;
        const fx want = me.y - FX(112) - su_fx(f->arg * 7);
        f->y += leaving ? -FX(2) : su_clamp((want - f->y) / 20, -FX(1.7), FX(1.7));
        f->x = su_fx(MIDDLE) + su_sin14((su_ang)(f->t * 420 + f->arg * 21000)) * 150; f->heading = su_toward(dx, dy);
        if (n == 50) SU_PLAY(sfx_aim);
        if (n > 50 && n < 78) f->flash = n % 8 < 3 ? 2 : 0;
        if (n == 78 && !leaving) { SU_PLAY(sfx_spit); if (stage > 1 && f->arg & 1) drop_add(me.x, me.y - (me.stopped ? 0 : FX(50)), 15, 54, OBJ_BOMB, 0); else shoot_at(f->x, f->y, FX(1.45), 0, 1); }
        break; }
    case ROLLER: if (near) { f->y += FX(1.15); if (pit_at(f->x, f->y)) { f->kind = NOBODY; su_puff(f->x, f->y, 2, 12, COLOR_WATERY, FX(1.0), 26, 6); return; } if (f->t % 10 == 0) su_puff(f->x, f->y, 1, 1, COLOR_DUST, FX(0.4), 16, 2); } break;
    case CART: if (near) { f->y += FX(1.7); if (f->t % 6 == 0) su_puff(f->x, f->y - FX(12), 14, 1, SU_ORANGE, FX(0.5), 20, 0); } break;
    case TURRET: {
        if (f->state == 1) {                                        // a wreck: touching it is enough
            if (f->t % 14 == 0) su_puff(f->x, f->y, 14, 1, COLOR_SMOKE, FX(0.3), 46, 0);
            if (su_touch(me.x, me.y, f->x, f->y, 19) && !me.dying && f->t > 20) { f->state = 2; f->t = 0; repaired++; score += 30; SU_PLAY(sfx_fix); su_puff(f->x, f->y, 16, 20, SU_LIME, FX(1.0), 40, 3); tell(SU_T("修好了，帮你打", "Fixed! It helps"), 110); }
            return;
        }
        if (f->state == 2) {
            const foe *g = nearest(f->x, f->y, 200); fx tx, ty;
            if (g) { tx = g->x; ty = g->y; } else if (boss.here && !boss.dead) { tx = boss.x; ty = boss.y; } else { f->heading = (su_ang)(f->heading - (su_turn_to(0, f->heading) >> 4)); return; }
            const su_ang want = su_toward(tx - f->x, ty - f->y); f->heading = (su_ang)(f->heading + su_turn_to(f->heading, want) / 5);
            if (f->t % 15 == 0) { shot_add(f->x + su_ahead_x(want, FX(14)), f->y + su_ahead_y(want, FX(14)), want, FX(4.6), 1, true); SU_PLAY(sfx_gun); }
            return;
        }
        if (!near) break;
        const int n = f->t % (stage < 2 ? 124 : 104);
        f->heading = su_toward(dx, dy);
        if (n == 60) SU_PLAY(sfx_aim);
        if (n > 60 && n < 90) f->flash = n % 8 < 3 ? 2 : 0;
        if ((n == 90 || (n == 102 && stage > 0)) && dy > FX(20)) { SU_PLAY(sfx_spit); shoot_at(f->x, f->y, FX(1.45), 0, 0); }
        break; }
    case BEAMER: {
        if (!near) { f->t = 60; break; }
        const int n = f->t % 190;
        if (n == 100) SU_PLAY(sfx_charge);
        if (n >= 100 && dy < FX(40) && n < 150) f->t -= n;           // too near to be fair
        if (n == 152) { sweep_add(f->y + FX(8), FX(1.9), true); if (stage == 1 && f->arg) tell(SU_T("长按确定：趴下", "Hold OK: lie low"), 120); }
        if (n == 60 && stage < 2) tell(SU_T("长按确定：趴下", "Hold OK: lie low"), 150);
        break; }
    case GATE: if (f->state == 0 && near && f->t % 150 == 149 && stage > 0) { foe_add(su_range(0, 2) ? CRAB : ROLLER, su_fx(su_range(56, 104)), f->y + FX(16), 0); } return;
    case MINE: break;
    case ITEM: f->heading += SU_DEG(2.2); if (su_touch(me.x, me.y, f->x, f->y, 18) && !me.dying) take(f); return;
    default: break;
    }
    const int height = f->kind == CRAB ? 13 : f->kind == ROLLER ? 14 : f->kind == MINE ? 8 : 24;       // what can be jumped
    if (f->kind == DRONE) return;
    static const uint8_t body[] = { [CRAB] = 9, [GUNNER] = 10, [ROLLER] = 10, [TURRET] = 0, [BEAMER] = 12, [GATE] = 0, [MINE] = 9, [CART] = 17 };      // kinder than it looks
    if (su_touch(me.x, me.y, f->x, f->y, body[f->kind]) && above() < height && !me.dying) {
#ifdef RC_LOG
        if (!me.safe) printf("  body of %d\n", f->kind);
#endif
        hurt(); if (f->kind == CRAB || f->kind == MINE) damage(f, 99); }
}

void foes_tick(void) {
    while (next_spawn < script_len[stage] && scripts[stage][next_spawn].at < gone() + 212) {
        const spawn *s = &scripts[stage][next_spawn]; const int n = s->kind == CRAB || s->kind == MINE ? s->arg : 0;      // so many behind each other
        foe_add((kind)s->kind, su_fx(s->x), start_y - su_fx(s->at), s->arg);
        for (int i = 1; i < n; i++) foe_add((kind)s->kind, su_fx(su_clamp(s->x + (i & 1 ? 26 : -26), LEFT + 4, RIGHT - 4)), start_y - su_fx(s->at + i * (s->kind == MINE ? 0 : 22)), s->arg);
        next_spawn++;
    }
    for (int i = 0; i < FOES; i++) if (foes[i].kind != NOBODY) think(&foes[i]);
    shots_tick(); shells_tick();
    for (int i = 0; i < BLASTS; i++) if (blasts[i].t && ++blasts[i].t > 22) blasts[i].t = 0;
}

// ---- pictures ----------------------------------------------------------------------------------------------------
static void ring(fx x, fx y, int r, int colour) {                    // a mark on the ground, where something will fall
    int cx, cy; if (!su_project(x, y, 0, &cx, &cy)) return;
    for (int a = 0; a < 64; a++) { const int c = su_cos14((su_ang)(a * 1024)), s = su_sin14((su_ang)(a * 1024)); const int px = cx + (r * s >> 14), py = cy - (r * c * 5 >> 17); su_pixel(px, py, (a >> 2) & 1 ? colour : SU_INK); su_pixel(px, py + 1, (a >> 2) & 1 ? colour : SU_INK); }
}

void foes_draw(void) {
    for (int i = 0; i < FOES; i++) {
        const foe *f = &foes[i]; const int look = f->flash ? SU_FLASH : SU_PLAIN;
        if (f->kind == NOBODY || f->y < me.y - FX(230)) continue;
        switch (f->kind) {
        case CRAB: su_draw(OBJ_CRAB, 0, f->x, f->y, f->z, f->heading, f->t / 6, look); break;
        case GUNNER: su_draw(OBJ_GUNNER, 0, f->x, f->y, 0, f->heading, f->t % 130 < 70 ? f->t / 6 : 0, look); break;
        case DRONE: { su_pose p = { f->x, f->y, f->z + su_sin14((su_ang)(f->t * 900)) * 8, f->heading, -1200, 0 }; su_draw_pose(OBJ_DRONE, 0, &p, f->t / 2, look); break; }
        case ROLLER: su_draw(OBJ_ROLLER, 0, f->x, f->y, 0, SU_DEG(180), f->t / 4, look); break;
        case CART: su_draw(OBJ_CART, 0, f->x, f->y, 0, SU_DEG(180), 0, look); su_glow(f->x, f->y, 14, 30, 190); break;
        case TURRET: su_draw(OBJ_TURRET, f->state, f->x, f->y, 0, f->heading, 0, look); if (f->state == 2) su_glow(f->x, f->y, 20, 24, 170); break;
        case BEAMER: { const int n = f->t % 190; su_draw(OBJ_BEAMER, n >= 100 && n < 156, f->x, f->y, 0, SU_DEG(180), 0, look); if (n >= 100 && n < 156) su_glow(f->x, f->y, 18, 14 + (n - 100) / 2, 220); break; }
        case GATE: su_draw(OBJ_GATE, f->state, f->x, f->y, 0, SU_DEG(180), 0, look); if (!f->state) su_glow(f->x, f->y + FX(8), 14, 30, 190); break;
        case MINE: su_draw(OBJ_BOMB, 0, f->x, f->y, 0, SU_DEG(180), f->t / 12, look); break;
        case ITEM: {
            const fx up = FX(5) + su_sin14((su_ang)(f->t * 800)) * 10; const int obj = f->arg == BOOTS ? OBJ_BOOTS : f->arg == CAN ? OBJ_CAN : OBJ_TOOLBOX;
            su_draw(obj, obj == OBJ_TOOLBOX ? f->arg : 0, f->x, f->y, up, f->heading, 0, SU_PLAIN); su_glow(f->x, f->y, 8, 26, 170); break; }
        default: break;
        }
    }
    for (int i = 0; i < DROPS; i++) {
        const drop *d = &drops[i]; if (!d->t) continue;
        const int left = d->warn - d->t;
        if (left > 0) { ring(d->x, d->y, d->radius, d->t % 10 < 5 ? SU_RED : SU_GOLD); if (left < 14) su_draw(d->obj, 0, d->x, d->y, su_fx(left * 8), SU_DEG(180), 0, SU_PLAIN); }
        else if (d->obj != OBJ_BOMB) su_draw(d->obj, 0, d->x, d->y, -left > d->stay ? su_fx((-left - d->stay) * 8) : 0, SU_DEG(180), 0, SU_PLAIN);
    }
    for (int i = 0; i < SHELLS; i++) if (shells[i].life > 0) su_draw(OBJ_SHELL, shells[i].paint, shells[i].x, shells[i].y, shells[i].z - FX(3), 0, 0, SU_NO_SHADOW);
    for (int i = 0; i < SHOTS; i++) if (shots[i].life > 0) {
        const shot *s = &shots[i]; const su_pose p = { s->x, s->y, FX(9), su_toward(s->vx, s->vy), 0, 0 };
        su_draw_pose(OBJ_RIVET, s->arm == PIERCE ? 1 : s->arm == SEEKER ? 2 : 0, &p, 0, SU_NO_SHADOW);
    }
    for (int i = 0; i < SWEEPS; i++) {
        const sweep *s = &sweeps[i]; if (!s->on) continue;
        if (!s->high) { for (int k = 0; k < 4; k++) su_draw(OBJ_WAVE, 0, su_fx(38 + k * 28), s->y, 0, SU_DEG(180), 0, SU_NO_SHADOW); su_glow(su_fx(MIDDLE), s->y, 4, 60, 150); }
        else {
            int x0, x1, y; su_project(su_fx(30), s->y, 11, &x0, &y); su_project(su_fx(130), s->y, 11, &x1, &y);
            int gx, gy; su_project(su_fx(30), s->y, 0, &gx, &gy); su_dim(x0, gy, x1 - x0, 2);                  // its shadow says that it is up in the air
            su_rect(x0, y - 2, x1 - x0, 1, SU_ORANGE); su_rect(x0, y - 1, x1 - x0, 2, SU_WHITE); su_rect(x0, y + 1, x1 - x0, 1, SU_ORANGE);
            su_glow(su_fx(56), s->y, 12, 40, 200); su_glow(su_fx(104), s->y, 12, 40, 200);
        }
    }
    for (int i = 0; i < BLASTS; i++) if (blasts[i].t) { const blast *b = &blasts[i]; if (b->t < 14) su_draw(OBJ_FLAME, 0, b->x, b->y, 0, SU_DEG(180), b->t / 4, SU_NO_SHADOW); su_glow(b->x, b->y, 12, b->big ? 100 : 60, 240 - b->t * 10); }
}
