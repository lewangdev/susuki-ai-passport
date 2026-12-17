// The stand-in player. It presses the keys a person has, one at a time, sees only what is in the picture, and takes
// a moment to notice things.
#include "rivet.h"

static int wait_, want_x = MIDDLE, lie, jumpy;                        // lie: ticks to go on lying; jumpy: ticks to hold OK for a jump
static int goal(void) {
    // For each place across the way: what will hit there, and what is worth going to.
    int best = su_int(me.x), least = 1 << 30; const int hx = su_int(me.x), hy = su_int(me.y);
    for (int x = LEFT + 2; x <= RIGHT - 2; x += 4) {
        int bad = su_abs(x - hx) * 2 + su_abs(x - MIDDLE) / 4;
        for (int i = 0; i < SHELLS; i++) {
            const shell *s = &shells[i]; if (s->life <= 0) continue;
            const fx dy = me.y - s->y, pace = s->vy + (me.stopped ? 0 : FX(0.9)); if (dy < -FX(8) || pace <= 0) continue;
            const int t = (int)(dy / pace); if (t > 70) continue;
            const int at = su_int(s->x + s->vx * t), miss = su_abs(at - x); if (miss < 15) bad += 60 + (15 - miss) * (80 - t) / 3;
        }
        for (int i = 0; i < DROPS; i++) { const drop *d = &drops[i]; if (d->t && d->t < d->warn + 50 && su_abs(hy - su_int(d->y)) < 60) { const int miss = su_abs(su_int(d->x) - x); if (miss < d->radius + 6) bad += 500 + (d->radius + 6 - miss) * 8; } }
        for (int i = 0; i < FOES; i++) {
            const foe *f = &foes[i]; const int dy = hy - su_int(f->y), off = su_abs(su_int(f->x) - x);
            if (f->kind == NOBODY || dy < -14 || dy > 190) continue;
            if (f->kind == ITEM) { if (dy < 130) bad += off < 10 ? -260 : off < 40 ? -40 : 0; }
            else if (f->kind == TURRET && f->state == 1) { if (dy < 90) bad += off < 14 ? -190 : off < 30 ? -30 : 0; }
            else if (f->kind == TURRET && f->state == 2) continue;
            else if (f->kind == GATE) { if (!f->state) bad += off / 2; }
            else if (f->kind == TURRET) { if (dy > 12) bad += off < 10 ? -120 + dy / 3 : off < 40 ? -20 : 0; }
            else if (f->kind == CART) { if (off < 26) bad += 400; }
            else { const bool hop = f->kind == CRAB || f->kind == ROLLER; if (off < 20 && dy < 46) bad += hop ? 30 : 420 - dy * 3; if (dy > (hop ? 14 : 46)) bad += off < 10 ? -110 + dy / 3 : off < 40 ? -20 : 0; }
        }
        if (boss_lane() && su_abs(boss_lane() - x) < 36) bad += 900;
        for (int i = 0; i < trap_count; i++) {
            const trap *t = &traps[i]; const int dy = hy - t->y; if (t->what == MARK_TRAM || dy < -14 || dy > 80) continue;
            if (su_abs(t->x - x) < (t->what == MARK_JET ? 20 : 27)) bad += dy < 56 ? 380 : 120;
        }
        if (!me.stopped) { int deep = 0; for (int d = 4; d < 110; d += 8) if (pit_at(su_fx(x), me.y - su_fx(d))) deep++; bad += deep > 5 ? 700 : deep * 20; }      // a short one can be jumped, a long one cannot
        if (boss.here && !boss.dead) bad += su_abs(x - su_int(boss.x)) / 2;
        if (bad < least) { least = bad; best = x; }
    }
    return best;
}

void pilot(bool key[SU_KEYS]) {
    if (me.dying || how != GOING) { lie = jumpy = 0; return; }
    if (su_ticks() % 6 == 0 && --wait_ <= 0) { want_x = goal(); wait_ = su_range(0, 1); }
    // What has to be laid under, or jumped over.
    bool down = false, up = false;
    for (int i = 0; i < SWEEPS; i++) {
        const sweep *s = &sweeps[i]; if (!s->on || me.y < s->y - FX(6)) continue;
        const int t = (int)((me.y - s->y) / (s->vy + (me.stopped || me.prone ? 0 : FX(0.9))));
        if (s->high) { if (t < 52) down = true; } else if (t < 20 && t > 3) up = true;
    }
    if (boss.here && boss.act == 15 && boss.beat > 40 && boss.beat < 146) down = true;      // the ladle
    for (int i = 0; i < trap_count; i++) if (traps[i].what == MARK_TRAM && traps[i].t > 8 && traps[i].t < 108) { const int d = su_int(me.y) - traps[i].y; if (d > 22 && d < 78) down = true; }
    for (int i = 0; i < FOES; i++) {
        const foe *f = &foes[i]; if (f->kind != ROLLER && f->kind != CRAB && f->kind != MINE) continue;
        const int dy = su_int(me.y - f->y); if (dy > 6 && dy < (f->kind == ROLLER ? 34 : 24) && su_abs(su_int(f->x - me.x)) < 13) up = true;
    }
    if (!me.stopped && !me.air) { const int ahead = 13 + (int)(su_ticks() / 64 % 3); if (pit_at(me.x, me.y - su_fx(ahead))) up = true; }
    if (down) lie = 8;
    if (lie > 0) { lie--; jumpy = 0; key[SU_OK] = true; return; }
    if (jumpy > 0) { jumpy--; key[SU_OK] = true; return; }
    if (up && !me.air && !me.prone) { jumpy = su_range(4, 7); key[SU_OK] = true; return; }
    const int off = want_x - su_int(me.x);
    key[SU_UP] = off < -4; key[SU_DOWN] = off > 4;
}
