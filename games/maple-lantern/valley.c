// The valley: the hero, the bandits and the Shadow Chief, the people, and the task that leads from one to the next.
#include <string.h>
#include "maple.h"

enum { WIDE = 16, HIGH = 28, CUT = 24, CUT_LANDS = 9, HURT_TICKS = 18, SAFE = 54, BURN = 660, FOLKS = 3 };
enum { ELDER, GRANNY, CHILD };

body hero;
foe foes[FOES];
int foe_count, lamps_lit, kills, parries, hearts_lost, revived;
step quest;
bool walking, fallen, dawn;
const char *note; int note_left;
const char *says[3];

static beacon fires[BEACONS];
static int fire_count, last_lamp, chest[2], thorns, again, lost_in_round, bright, ended;
static su_mark folk[FOLKS], gate, coffer;
static bool blocked[WIDE * HIGH];
static uint16_t far_to[WIDE * HIGH];
static const char *const (*pages)[3]; static int page_at, page_count;
static bool tea_drunk, told_dark;

#define SFX(name, ...) static const su_sfx name[] = { __VA_ARGS__ }
SFX(sfx_swing, { SU_NOISE, 34, 2600, 700, 90, 6, 0 });
SFX(sfx_hit, { SU_NOISE, 64, 900, 120, 110, 0, 0 }, { SU_SQUARE, 40, 260, 90, 120, 0, 0 });
SFX(sfx_kill, { SU_NOISE, 60, 700, 60, 260, 0, 0 }, { SU_PULSE, 44, 330, 80, 300, 0, 20 });
SFX(sfx_clang, { SU_SQUARE, 34, 1900, 1500, 120, 0, 0 }, { SU_PULSE, 30, 2700, 2500, 200, 0, 10 });
SFX(sfx_parry, { SU_SQUARE, 44, 2300, 2300, 90, 0, 0 }, { SU_SINE, 60, 1568, 0, 420, 2, 40 }, { SU_SINE, 46, 2093, 0, 500, 2, 110 });
SFX(sfx_ouch, { SU_TRIANGLE, 80, 420, 110, 220, 0, 0 }, { SU_NOISE, 50, 500, 100, 120, 0, 0 });
SFX(sfx_alert, { SU_PULSE, 34, 880, 0, 70, 0, 0 }, { SU_PULSE, 34, 1175, 0, 120, 0, 80 });
SFX(sfx_raise, { SU_TRIANGLE, 44, 300, 620, 260, 10, 0 });
SFX(sfx_flame, { SU_NOISE, 56, 300, 1500, 520, 60, 0 }, { SU_SINE, 50, 659, 0, 300, 4, 120 }, { SU_SINE, 50, 988, 0, 300, 4, 240 }, { SU_SINE, 50, 1319, 0, 700, 4, 360 });
SFX(sfx_chest, { SU_PULSE, 40, 523, 0, 130, 2, 0 }, { SU_PULSE, 40, 659, 0, 130, 2, 120 }, { SU_PULSE, 40, 784, 0, 130, 2, 240 }, { SU_PULSE, 46, 1047, 0, 700, 2, 360 });
SFX(sfx_burn, { SU_NOISE, 70, 1800, 200, 1100, 30, 0 }, { SU_TRIANGLE, 60, 90, 50, 900, 10, 0 });
SFX(sfx_roar, { SU_NOISE, 70, 220, 90, 700, 40, 0 }, { SU_SQUARE, 44, 110, 62, 700, 30, 0 });
SFX(sfx_word, { SU_SQUARE, 20, 440, 520, 50, 0, 0 });
SFX(sfx_heal, { SU_SINE, 50, 784, 0, 160, 4, 0 }, { SU_SINE, 50, 1175, 0, 320, 4, 120 });

// ---- what is said: who, and two lines of at most eight letters. English: 96 and 87 dots wide ---------------------------------------------------
static const char *const elder_asks[][3] = { { SU_T("村长", "Elder"), SU_T("山贼抢走了火种，", "Bandits took"), SU_T("石灯全都灭了。", "our ember.") }, { SU_T("村长", "Elder"), SU_T("火种在西边山寨，", "Win it back from"), SU_T("请你夺回来！", "the west camp!") } };
static const char *const elder_waits[][3] = { { SU_T("村长", "Elder"), SU_T("跟着金色箭头走，", "Follow the arrow"), SU_T("去西边山寨吧。", "to their camp.") } };
static const char *const elder_lamps[][3] = { { SU_T("村长", "Elder"), SU_T("点亮三座石灯，", "Light 3 lamps to"), SU_T("北边荆棘会烧开。", "clear the path.") } };
static const char *const granny_tea[][3] = { { SU_T("茶婆婆", "Granny"), SU_T("来，喝口热茶，", "Drink some tea,"), SU_T("伤马上就好。", "feel better!") } };
static const char *const granny_done[][3] = { { SU_T("茶婆婆", "Granny"), SU_T("茶喝完啦。", "The tea is gone."), SU_T("当心，别硬拼。", "Take care!") } };
static const char *const child_tip[][3] = { { SU_T("小樵", "Little Qiao"), SU_T("影首最怕火光！", "The Chief fears"), SU_T("黑地里砍不动他。", "light. Use fire!") } };
static const char *const ember_found[][3] = { { SU_T("火种", "The ember"), SU_T("剑上燃起了火！", "The sword burns!"), SU_T("去点亮三座石灯。", "Light 3 lamps.") } };
static const char *const chief_speaks[][3] = { { SU_T("影首", "The Chief"), SU_T("黑夜是我的铠甲，", "Night guards me."), SU_T("你伤不了我！", "You can't win!") } };
#define SPEAK(p) speak(p, (int)(sizeof(p) / sizeof *(p)))
static void turn_page(void) { for (int i = 0; i < 3; i++) says[i] = pages[page_at][i]; SU_PLAY(sfx_word); }
static void speak(const char *const (*what)[3], int n) { pages = what; page_count = n; page_at = 0; turn_page(); }
static void tell(const char *what) { note = what; note_left = 240; }

// ---- the way -----------------------------------------------------------------------------------------------------
static fx mid(int cell) { return su_fx(cell * SU_TILE + SU_TILE / 2); }
static int cell_of(fx x, fx y) { return su_clamp(su_int(y) >> 5, 0, HIGH - 1) * WIDE + su_clamp(su_int(x) >> 5, 0, WIDE - 1); }
static fx apart(const body *a, fx x, fx y) { return su_len(x - a->x, y - a->y); }
// A cell is open when somebody standing in the middle of it is not pushed away.
static void survey_walls(void) {
    for (int i = 0; i < WIDE * HIGH; i++) {
        fx x = mid(i % WIDE), y = mid(i / WIDE); const fx ox = x, oy = y;
        su_slide(&x, &y, 7);
        blocked[i] = su_len(x - ox, y - oy) > FX(3);
    }
}
static void survey(void) {                                      // how many cells it is to the goal, from everywhere
    static uint16_t queue[WIDE * HIGH];
    memset(far_to, 0xff, sizeof far_to);
    fx gx, gy; if (!valley_goal(&gx, &gy)) return;
    int from = 0, to = 0; const int goal = cell_of(gx, gy);
    far_to[goal] = 0; queue[to++] = (uint16_t)goal;
    while (from < to) {
        const int c = queue[from++], x = c % WIDE, y = c / WIDE;
        for (int d = 0; d < 4; d++) {
            const int nx = x + (d == 0) - (d == 1), ny = y + (d == 2) - (d == 3), n = ny * WIDE + nx;
            if (nx < 0 || ny < 0 || nx >= WIDE || ny >= HIGH || blocked[n] || far_to[n] != 0xffff) continue;
            far_to[n] = (uint16_t)(far_to[c] + 1); queue[to++] = (uint16_t)n;
        }
    }
}

foe *valley_chief(void) { return &foes[foe_count - 1]; }
static beacon *nearest(bool court) {
    beacon *best = NULL; fx far = INT32_MAX;
    for (int i = 0; i < fire_count; i++) {
        beacon *f = &fires[i]; const fx d = apart(&hero, f->x, f->y);
        if (!f->lit && f->court == court && d < far) { far = d; best = f; }
    }
    return best;
}
bool chief_in_light(void) { for (int i = 0; i < fire_count; i++) if (fires[i].court && fires[i].lit) return true; return false; }
bool valley_goal(fx *x, fx *y) {
    const beacon *f = NULL;
    switch (quest) {
    case ASK: *x = su_fx(folk[ELDER].x); *y = su_fx(folk[ELDER].y); return true;
    case EMBER: *x = su_fx(coffer.x); *y = su_fx(coffer.y); return true;
    case LIGHT: f = nearest(false); break;
    case CLIMB: *x = su_fx(gate.x); *y = su_fx(gate.y) - FX(44); return true;
    case DUEL: if (!chief_in_light()) f = nearest(true); else { *x = valley_chief()->b.x; *y = valley_chief()->b.y; return true; } break;
    case DAWN: return false;
    }
    if (!f) return false;
    *x = f->x; *y = f->y; return true;
}
bool valley_way(fx *x, fx *y) {
    if (!valley_goal(x, y)) return false;
    if (quest == DUEL) return true;                             // an open court: straight there
    int at = cell_of(hero.x, hero.y), way = -1;
    if (far_to[at] == 0xffff) {                                 // pushed against a wall: out by the best cell beside it
        int best = 0xffff, to = at;
        for (int d = 0; d < 4; d++) { const int n = at + (d == 0) - (d == 1) + WIDE * ((d == 2) - (d == 3)); if (n >= 0 && n < WIDE * HIGH && far_to[n] < best) { best = far_to[n]; to = n; } }
        *x = mid(to % WIDE); *y = mid(to / WIDE); return true;
    }
    if (far_to[at] <= 1) return true;
    for (int go = 0; go < 2; go++) {                            // two cells on, but round a corner one at a time
        int best = far_to[at], to = -1;
        for (int d = 0; d < 4; d++) {
            const int nx = at % WIDE + (d == 0) - (d == 1), ny = at / WIDE + (d == 2) - (d == 3);
            if (nx < 0 || ny < 0 || nx >= WIDE || ny >= HIGH) continue;
            if (far_to[ny * WIDE + nx] < best || (far_to[ny * WIDE + nx] == best && d == way && to < 0)) { best = far_to[ny * WIDE + nx]; to = d; }
        }
        if (to < 0 || (go && to != way)) break;
        way = to; at += (to == 0) - (to == 1) + WIDE * ((to == 2) - (to == 3));
    }
    *x = mid(at % WIDE); *y = mid(at / WIDE); return true;
}

// ---- opening -----------------------------------------------------------------------------------------------------
static void set_fire(beacon *f, bool on) { f->lit = on; f->left = on ? BURN : 0; su_thing_hide(f->cold, on); su_thing_hide(f->fire, !on); }
static void shut(bool closed) { su_thing_hide(thorns, !closed); survey_walls(); }
static void task(step to) { quest = to; survey(); }

void valley_open(void) {
    su_level_open(LEVEL_VALLEY);
    su_mark at = { 0 };
    su_mark_find(MARK_START, 0, &at);
    hero = (body){ .x = su_fx(at.x), .y = su_fx(at.y), .heading = at.heading, .hp = HEARTS };
    su_mark_find(MARK_ELDER, 0, &folk[ELDER]); su_mark_find(MARK_GRANNY, 0, &folk[GRANNY]); su_mark_find(MARK_CHILD, 0, &folk[CHILD]);
    su_mark_find(MARK_GATE, 0, &gate); su_mark_find(MARK_CHEST, 0, &coffer);
    fire_count = 0;
    for (int kind = 0; kind < 2; kind++) for (int n = 0; fire_count < BEACONS && su_mark_find(kind ? MARK_BRAZIER : MARK_LAMP, n, &at); n++)
        fires[fire_count++] = (beacon){ .x = su_fx(at.x), .y = su_fx(at.y), .court = kind };
    for (int i = 0; i < su_thing_count(); i++) {
        const su_thing *t = su_thing_at(i);
        if (t->obj == OBJ_THORNS) thorns = i;
        if (t->obj == OBJ_CHEST) chest[0] = i;
        if (t->obj == OBJ_CHEST_OPEN) { chest[1] = i; su_thing_hide(i, true); }
        for (int k = 0; k < fire_count; k++) if (su_fx(t->x) == fires[k].x && su_fx(t->y) == fires[k].y) { if (t->obj == OBJ_COLD) fires[k].cold = i; if (t->obj == OBJ_FIRE) { fires[k].fire = i; su_thing_hide(i, true); } }
    }
    foe_count = 0;
    for (int n = 0; foe_count < FOES - 1 && su_mark_find(MARK_BANDIT, n, &at); n++)
        foes[foe_count++] = (foe){ .b = { .x = su_fx(at.x), .y = su_fx(at.y), .heading = at.heading, .hp = 2 }, .hx = su_fx(at.x), .hy = su_fx(at.y), .facing = at.heading };
    su_mark_find(MARK_CHIEF, 0, &at);
    foes[foe_count++] = (foe){ .b = { .x = su_fx(at.x), .y = su_fx(at.y), .heading = at.heading, .hp = CHIEF_HP }, .hx = su_fx(at.x), .hy = su_fx(at.y), .facing = at.heading, .chief = true };
    lamps_lit = kills = parries = hearts_lost = revived = again = lost_in_round = ended = 0; last_lamp = -1; bright = 7;
    walking = fallen = dawn = tea_drunk = told_dark = false; says[0] = NULL; note_left = 0;
    su_cam.x = hero.x; su_cam.y = hero.y; su_cam.clear = 1;
    shut(true); task(ASK);
}

static void face_goal(void) { fx x, y; if (valley_way(&x, &y)) hero.heading = su_toward(x - hero.x, y - hero.y); }

void valley_rise(void) {
    const fx x = last_lamp < 0 ? hero.x : fires[last_lamp].x, y = last_lamp < 0 ? hero.y : fires[last_lamp].y + FX(26);
    const int lost = hearts_lost, seen = revived + 1;
    hero = (body){ .x = x, .y = y, .hp = HEARTS, .safe = 120 };
    if (last_lamp < 0) { su_mark at; su_mark_find(MARK_START, 0, &at); hero.x = su_fx(at.x); hero.y = su_fx(at.y); }
    for (int i = 0; i < foe_count; i++) {
        foe *f = &foes[i];
        if (f->b.hp <= 0) continue;
        f->b = (body){ .x = f->hx, .y = f->hy, .heading = f->facing, .hp = f->chief ? CHIEF_HP : 2 }; f->awake = false; f->cool = 0;
    }
    for (int i = 0; i < fire_count; i++) if (fires[i].court) set_fire(&fires[i], false);
    hearts_lost = lost; revived = seen; fallen = false; again = lost_in_round = 0;
    if (quest >= CLIMB) { shut(false); task(CLIMB); } else survey();
    face_goal(); walking = false; su_cam.x = hero.x; su_cam.y = hero.y;
}

void valley_court(void) {
    for (int i = 0; i < fire_count; i++) if (!fires[i].court) { set_fire(&fires[i], true); lamps_lit++; }
    for (int i = 0; i < foe_count - 1; i++) foes[i].b.hp = 0, foes[i].b.mode = DIE, foes[i].b.t = 999;
    last_lamp = 0; shut(false); hero.x = su_fx(gate.x); hero.y = su_fx(gate.y) + FX(30); hero.heading = 0; su_cam.x = hero.x; su_cam.y = hero.y; task(CLIMB); walking = true;
}

// ---- blows -------------------------------------------------------------------------------------------------------
static void act(body *b, doing what) { b->mode = (uint8_t)what; b->t = 0; }
static void throw_back(body *b, fx from_x, fx from_y, fx speed) { const su_ang a = su_toward(b->x - from_x, b->y - from_y); b->kx = su_ahead_x(a, speed); b->ky = su_ahead_y(a, speed); }
static bool before(const body *b, fx x, fx y, int half) { return su_abs(su_turn_to(b->heading, su_toward(x - b->x, y - b->y))) < half; }
static int reach_to(const foe *f) { return f->chief ? 40 : 32; }
// The Chief has raised his blade and it glints: a cut that lands now throws it back.
static bool glinting(const foe *f) { return f->b.mode == SLASH && f->b.t >= f->raise - 24 && f->b.t < f->raise; }

static void put_out(void) {                                     // the Chief blows the fires out, and everybody away from him
    foe *c = valley_chief();
    for (int i = 0; i < fire_count; i++) if (fires[i].court && fires[i].lit) { set_fire(&fires[i], false); su_puff(fires[i].x, fires[i].y, 24, 12, SU_SILVER, FX(0.6), 60, -1); }
    throw_back(&hero, c->b.x, c->b.y, FX(3.2));
    if (hero.mode == SLASH) act(&hero, IDLE);
    su_cam.shake = 5; SU_PLAY(sfx_roar); su_puff(c->b.x, c->b.y, 14, 18, COLOR_VIOLET, FX(1.6), 46, 2);
    lost_in_round = 0; c->cool = 50; act(&c->b, IDLE);
    tell(SU_T("火盆灭了，再点！", "Relight the fire!"));
}

static void strike_lands(void) {
    for (int i = 0; i < foe_count; i++) {
        foe *f = &foes[i];
        if (f->b.hp <= 0 || f->b.safe || apart(&hero, f->b.x, f->b.y) > su_fx(reach_to(f)) || !before(&hero, f->b.x, f->b.y, SU_DEG(85))) continue;
        const fx mx = (f->b.x + hero.x) / 2, my = (f->b.y + hero.y) / 2;
        f->awake = true;
        if (f->chief && glinting(f)) {
            parries++; act(&f->b, HURT); f->b.t = -52; throw_back(&f->b, hero.x, hero.y, FX(1.4));
            SU_PLAY(sfx_parry); su_cam.shake = 3; su_puff(mx, my, 18, 16, SU_WHITE, FX(1.5), 24, 4); tell(SU_T("弹开了！快砍！", "Parried! Strike!"));
        }
        if (f->chief && !chief_in_light()) {
            if (f->b.mode != HURT) { SU_PLAY(sfx_clang); throw_back(&hero, f->b.x, f->b.y, FX(1.5)); if (!told_dark || !note_left) tell(SU_T("先去点亮火盆！", "Light the fire!")); told_dark = true; }
            su_puff(mx, my, 18, 8, COLOR_VIOLET, FX(1.0), 24, 4);
            continue;
        }
        f->b.hp--; f->glint = 7; su_cam.shake = 2;
        su_puff(mx, my, 16, 10, f->chief ? COLOR_VIOLET : SU_WHITE, FX(1.3), 22, 5); su_puff(mx, my, 16, 5, COLOR_FLAME, FX(1.0), 26, 3);
        if (f->b.hp <= 0) {
            act(&f->b, DIE); throw_back(&f->b, hero.x, hero.y, FX(1.6)); SU_PLAY(sfx_kill); kills++; su_cam.shake = f->chief ? 6 : 3;
            if (f->chief) { quest = DAWN; survey(); tell(SU_T("天，要亮了！", "Dawn is coming!")); su_music(NULL, NULL, NULL); walking = false; }
            continue;
        }
        SU_PLAY(sfx_hit);
        if (!f->chief) { act(&f->b, HURT); throw_back(&f->b, hero.x, hero.y, FX(2.2)); f->b.safe = 8; }
        else { throw_back(&f->b, hero.x, hero.y, FX(0.8)); if (++lost_in_round >= 3) put_out(); }
    }
}

static void hero_hurt(const body *by) {
    if (hero.safe || hero.hp <= 0) return;
    hero.hp--; hearts_lost++; hero.safe = SAFE; again = 0;
    SU_PLAY(sfx_ouch); su_cam.shake = 4; su_puff(hero.x, hero.y, 14, 10, SU_RED, FX(1.2), 28, 5);
    throw_back(&hero, by->x, by->y, FX(2.4)); act(&hero, hero.hp > 0 ? HURT : DIE);
}

// ---- the deed OK does now ----------------------------------------------------------------------------------------
static foe *nearest_foe(int within) {
    foe *best = NULL; fx far = su_fx(within);
    for (int i = 0; i < foe_count; i++) { const fx d = apart(&hero, foes[i].b.x, foes[i].b.y) - (foes[i].chief ? FX(8) : 0); if (foes[i].b.hp > 0 && d < far && (!foes[i].chief || quest == DUEL)) { far = d; best = &foes[i]; } }
    return best;
}
static int near_folk(void) { for (int i = 0; i < FOLKS; i++) if (su_touch(hero.x, hero.y, su_fx(folk[i].x), su_fx(folk[i].y), 30)) return i; return -1; }
static beacon *near_fire(void) { beacon *f = quest >= LIGHT ? nearest(quest == DUEL) : NULL; return f && apart(&hero, f->x, f->y) < FX(32) ? f : NULL; }
deed valley_deed(void) {
    if (quest == DAWN) return WALK;
    const beacon *f = near_fire();
    if (f && f->court && !chief_in_light()) return KINDLE;       // in the duel the fire comes before the sword
    if (nearest_foe(46)) return STRIKE;
    if (f) return f->court ? WALK : KINDLE;
    if (quest == EMBER && su_touch(hero.x, hero.y, su_fx(coffer.x), su_fx(coffer.y), 32)) return OPEN;
    return near_folk() >= 0 ? TALK : WALK;
}

static void cut(void) {                                         // he turns to who is nearest, and steps into the blow
    const foe *f = nearest_foe(60);
    if (f) hero.heading = su_toward(f->b.x - hero.x, f->b.y - hero.y);
    act(&hero, SLASH); again = 0; SU_PLAY(sfx_swing);
}

static void kindle(beacon *f) {
    set_fire(f, true); SU_PLAY(sfx_flame); su_cam.shake = 2;
    hero.heading = su_toward(f->x - hero.x, f->y - hero.y); cut(); hero.heading = su_toward(f->x - hero.x, f->y - hero.y);
    su_puff(f->x, f->y, 22, 24, COLOR_FLAME, FX(1.3), 56, 2); su_puff(f->x, f->y, 22, 10, SU_GOLD, FX(1.0), 70, 1);
    if (f->court) {                                             // the light blinds him: that is the moment to strike
        foe *c = valley_chief(); act(&c->b, HURT); c->b.t = -66; c->cool = 0; lost_in_round = 0; tell(SU_T("他怕光！快砍！", "Dazzled! Strike!")); survey(); return;
    }
    last_lamp = (int)(f - fires); lamps_lit++; hero.hp = su_clamp(hero.hp + 2, 0, HEARTS);
    if (lamps_lit < LAMPS) { tell(lamps_lit == 1 ? SU_T("还剩两座石灯", "2 lamps to go") : SU_T("还剩一座石灯", "1 lamp to go")); survey(); return; }
    shut(false); SU_PLAY(sfx_burn); task(CLIMB); tell(SU_T("北边荆棘烧开了！", "The thorns burn!"));
}

static void talk(int who) {
    hero.heading = su_toward(su_fx(folk[who].x) - hero.x, su_fx(folk[who].y) - hero.y); act(&hero, IDLE);
    if (who == ELDER) { if (quest == ASK) SPEAK(elder_asks); else if (quest == EMBER) SPEAK(elder_waits); else SPEAK(elder_lamps); }
    else if (who == CHILD) SPEAK(child_tip);
    else if (hero.hp < HEARTS && !tea_drunk) { SPEAK(granny_tea); tea_drunk = true; hero.hp = HEARTS; SU_PLAY(sfx_heal); su_puff(hero.x, hero.y, 18, 12, SU_PINK, FX(0.7), 50, 0); }
    else if (tea_drunk) SPEAK(granny_done); else SPEAK(child_tip);
}
static void talked(void) {                                      // the last page is read: off to the next thing
    if (pages == elder_asks) { task(EMBER); tell(SU_T("去西边山寨！", "Go to the camp!")); }
    if (pages == ember_found) tell(SU_T("跟着箭头去点灯", "Follow the arrow"));
    if (pages == chief_speaks) return;
    face_goal(); walking = true;
}

// ---- one tick ----------------------------------------------------------------------------------------------------
static void glide(body *b, int radius) {                        // thrown back, and out of the walls
    b->x += b->kx; b->y += b->ky; b->kx -= b->kx / 8; b->ky -= b->ky / 8;
    su_slide(&b->x, &b->y, radius);
}
static void keep_apart(body *a, fx x, fx y, fx need, bool walls) {
    const fx d = apart(a, x, y);
    if (d >= need) return;
    const su_ang out = d ? su_toward(a->x - x, a->y - y) : 0;
    a->x = x + su_ahead_x(out, need); a->y = y + su_ahead_y(out, need);
    if (walls) su_slide(&a->x, &a->y, 6);
}

static void hero_tick(const su_input *in, int steer) {
    static bool to_step;                                        // OK went down with nothing at hand: letting go stops him or sends him on
    if (hero.safe > 0) hero.safe--;
    hero.t++;
    if (hero.mode == DIE) { glide(&hero, 6); if (hero.t > 90) fallen = true; return; }
    if (hero.mode == HURT) { if (hero.t > HURT_TICKS) act(&hero, IDLE); glide(&hero, 6); return; }
    if (hero.mode == SLASH) {
        if (in->hit[SU_OK] && hero.t > 8) again = 1;            // pressed a little early: it counts after this one
        if (hero.t < 8 && valley_deed() == STRIKE) { const foe *f = nearest_foe(60); if (f && apart(&hero, f->b.x, f->b.y) > su_fx(f->chief ? 28 : 20)) { hero.x += su_ahead_x(hero.heading, FX(1.6)); hero.y += su_ahead_y(hero.heading, FX(1.6)); } }
        if (hero.t == CUT_LANDS) strike_lands();
        if (hero.mode == SLASH && hero.t >= CUT) { if (again && valley_deed() == STRIKE) cut(); else act(&hero, IDLE); }
        glide(&hero, 6); return;
    }
    hero.heading = (su_ang)(hero.heading + (int)((int64_t)SU_DEG(2.8) * steer / 100));
    if (in->hit[SU_OK]) to_step = valley_deed() == WALK;
    if (in->hit[SU_OK] && quest != DAWN) switch (valley_deed()) {
    case STRIKE: cut(); return;
    case KINDLE: kindle(near_fire()); return;
    case TALK: talk(near_folk()); return;
    case OPEN:
        su_thing_hide(chest[0], true); su_thing_hide(chest[1], false); SU_PLAY(sfx_chest);
        su_puff(su_fx(coffer.x), su_fx(coffer.y), 14, 26, COLOR_FLAME, FX(1.2), 70, 1); act(&hero, IDLE); task(LIGHT); SPEAK(ember_found); return;
    case WALK: break;
    }
    if (in->click[SU_OK] && to_step && quest != DAWN) { walking = !walking; to_step = false; }
    const doing want = walking ? RUN : IDLE;
    if (hero.mode != want) act(&hero, want);
    if (walking) { hero.x += su_ahead_x(hero.heading, FX(0.8)); hero.y += su_ahead_y(hero.heading, FX(0.8)); if (hero.t % 16 == 0) su_puff(hero.x, hero.y, 0, 2, COLOR_DUST, FX(0.3), 22, 1); }
    glide(&hero, 6);
}

static bool somebody_strikes(const foe *but) { for (int i = 0; i < foe_count; i++) if (&foes[i] != but && foes[i].b.mode == SLASH && foes[i].b.t < 40) return true; return false; }
static void foe_tick(foe *f) {
    body *b = &f->b;
    const int raised = f->raise, whole = raised + 20, radius = f->chief ? 11 : 7;
    const fx d = apart(b, hero.x, hero.y);
    b->t++;
    if (b->safe > 0) b->safe--;
    if (f->glint > 0) f->glint--;
    if (f->cool > 0) f->cool--;
    if (b->mode == DIE) { if (b->t < 60) glide(b, radius); return; }
    if (b->mode == HURT) { if (b->t > HURT_TICKS) act(b, IDLE); glide(b, radius); return; }
    if (!f->awake) {
        if (f->chief) return;
        if (quest == ASK || d > FX(76) || hero.hp <= 0) {           // it walks up and down where it lives
            if (--f->stroll <= 0) { f->stroll = su_range(50, 150); act(b, b->mode == IDLE ? RUN : IDLE); f->facing = (su_ang)su_rand(); }
            if (apart(b, f->hx, f->hy) > FX(26)) f->facing = su_toward(f->hx - b->x, f->hy - b->y);
            if (b->mode == RUN) { b->heading += su_turn_to(b->heading, f->facing) / 10; b->x += su_ahead_x(b->heading, FX(0.25)); b->y += su_ahead_y(b->heading, FX(0.25)); }
            glide(b, radius); return;
        }
        f->awake = true; f->cool = 30; SU_PLAY(sfx_alert); b->heading = su_toward(hero.x - b->x, hero.y - b->y); return;
    }
    const su_ang to = su_toward(hero.x - b->x, hero.y - b->y);
    if (b->mode == SLASH) {
        if (b->t < raised - 14) b->heading += su_turn_to(b->heading, to) / 8;      // then the blow is set: a step to the side gets out of it
        if (b->t == raised) {
            SU_PLAY(sfx_swing);
            if (d < su_fx(f->chief ? 43 : 31) && before(b, hero.x, hero.y, SU_DEG(62))) hero_hurt(b);
            else su_puff(b->x + su_ahead_x(b->heading, FX(20)), b->y + su_ahead_y(b->heading, FX(20)), 1, 6, COLOR_DUST, FX(0.7), 24, 3);
        }
        if (b->t >= whole) { act(b, IDLE); f->cool = f->chief ? (b->hp <= 3 ? su_range(26, 44) : su_range(40, 66)) : su_range(46, 80); }
        glide(b, radius); return;
    }
    if (hero.hp <= 0) { if (b->mode != IDLE) act(b, IDLE); return; }
    const bool home = !f->chief && apart(b, f->hx, f->hy) > FX(120);
    if (home || (!f->chief && d > FX(130))) { f->awake = false; f->stroll = 0; }
    if (d < su_fx(f->chief ? 36 : 25) && f->cool == 0 && !somebody_strikes(f)) { act(b, SLASH); f->raise = f->chief ? su_range(34, 46) - (b->hp <= 3 ? 4 : 0) : su_range(32, 42); b->heading = to; SU_PLAY(sfx_raise); return; }
    const bool go = d > su_fx(f->chief ? 30 : 22) && (f->cool < 24 || d > FX(60));
    b->heading += su_turn_to(b->heading, to) / 6;
    if ((b->mode == RUN) != go) act(b, go ? RUN : IDLE);
    if (go) { const fx v = f->chief ? (b->hp <= 3 ? FX(0.66) : FX(0.52)) : FX(0.5); b->x += su_ahead_x(b->heading, v); b->y += su_ahead_y(b->heading, v); }
    glide(b, radius);
}

static void light_of_day(void) {
    static const uint8_t day[] = { 7, 8, 10, 12 };
    const int want = quest == DAWN ? 15 : quest == DUEL ? (chief_in_light() ? 10 : 4) : day[lamps_lit];
    if (bright != want && su_ticks() % (quest == DAWN ? 14 : 8) == 0) bright += bright < want ? 1 : -1;
    const int warm = quest == DAWN ? 3 : quest == DUEL ? 4 : lamps_lit;
    static const uint32_t shade[] = { 0x2a2c66, 0x343070, 0x4a3a78, 0x7a5a86, 0x30205e }, light[] = { 0xffd8a8, 0xffd8a8, 0xffdcb0, 0xfff0d0, 0xffcf9c };
    su_sky(bright, shade[warm], light[warm]);
}

void valley_tick(const su_input *in, int steer) {
    if (note_left > 0) note_left--;
    light_of_day();
    if (says[0]) {                                              // somebody talks: the world waits
        if (in->click[SU_OK]) { if (++page_at < page_count) turn_page(); else { says[0] = NULL; talked(); } }
        return;
    }
    hero_tick(in, steer);
    for (int i = 0; i < foe_count; i++) {
        foe *f = &foes[i];
        if (says[0]) break;
        foe_tick(f);
        if (f->b.hp > 0 && hero.hp > 0) { const fx need = f->chief ? FX(20) : FX(14); if (apart(&hero, f->b.x, f->b.y) < need) keep_apart(&f->b, hero.x, hero.y, need, true); }
        if (f->b.hp > 0) for (int k = i + 1; k < foe_count; k++) if (foes[k].b.hp > 0) keep_apart(&foes[k].b, f->b.x, f->b.y, FX(17), true);
    }
    for (int i = 0; i < FOLKS; i++) keep_apart(&hero, su_fx(folk[i].x), su_fx(folk[i].y), FX(14), true);
    for (int i = 0; i < fire_count; i++) {
        beacon *f = &fires[i];
        if (!f->lit) continue;
        if (su_ticks() % 9 == 0 && su_touch(f->x, f->y, hero.x, hero.y, 130)) su_puff(f->x, f->y, 30, 1, COLOR_FLAME, FX(0.5), 50, -1);
        if (f->court && quest == DUEL && --f->left <= 0) put_out();
    }
    if (quest == CLIMB && hero.y < su_fx(gate.y) - FX(40)) {     // into the court, and the thorns close behind
        shut(true); su_puff(su_fx(gate.x), su_fx(gate.y), 10, 20, COLOR_VIOLET, FX(1.2), 40, 4);
        task(DUEL); valley_chief()->awake = true; valley_chief()->cool = 60; act(&hero, IDLE); SU_PLAY(sfx_roar);
        su_music("t150 l8 v28 w1 o5 e2 d4 c4 < a2. > c4 d2 c4 < b4 > e1 e2 d4 c4 < a2. > c4 < b2 g+2 a1", "t150 l8 v40 w0 o2 a a > c < a a > d < a g a a > c < a a > d < a g f f a f f > c < f e e e g+ e e b e e", "t150 l8 v12 w4 o4 c r c16 c16 r c r c16 c16 r");
        SPEAK(chief_speaks); return;
    }
    if (quest == DAWN) { if (++ended > 200) dawn = true; if (ended % 16 == 0) su_puff(hero.x + su_fx(su_range(-50, 50)), hero.y + su_fx(su_range(-50, 30)), 30, 8, ended % 32 ? SU_GOLD : COLOR_LEAF, FX(0.8), 60, 1); }
    // The camera looks a little ahead.
    const fx ahead = walking && hero.mode == RUN ? FX(16) : 0;
    fx cx = hero.x + su_ahead_x(hero.heading, ahead), cy = hero.y + su_ahead_y(hero.heading, ahead);
    if (quest == DUEL) { cx = (hero.x * 3 + valley_chief()->b.x) / 4; cy = (hero.y * 3 + valley_chief()->b.y) / 4; }
    su_cam.x += (cx - su_cam.x) / 14; su_cam.y += (cy - su_cam.y) / 14; su_cam.clear = 1; su_cam.ay = 90;
    if (su_ticks() % 14 == 0) {                                  // leaves come off the maples near by
        const su_thing *t = su_thing_at(su_range(0, su_thing_count() - 1));
        if ((t->obj == OBJ_MAPLE || t->obj == OBJ_WOODM) && su_touch(su_fx(t->x), su_fx(t->y), su_cam.x, su_cam.y, 130)) su_puff(su_fx(t->x), su_fx(t->y), 26, 2, COLOR_LEAF, FX(0.35), 150, 0);
    }
}

// ---- the picture -------------------------------------------------------------------------------------------------
static int once(int t, int ticks, int frames) { return su_clamp(t * frames / ticks, 0, frames - 1); }
static void draw_foe(const foe *f) {
    static const uint8_t sets[2][5] = { { OBJ_BANDIT_IDLE, OBJ_BANDIT_RUN, OBJ_BANDIT_SLASH, OBJ_BANDIT_HURT, OBJ_BANDIT_DIE }, { OBJ_CHIEF_IDLE, OBJ_CHIEF_RUN, OBJ_CHIEF_SLASH, OBJ_CHIEF_HURT, OBJ_CHIEF_DIE } };
    const body *b = &f->b; const int obj = sets[f->chief][b->mode], raised = f->raise;
    int frame = su_frame(obj), look = f->glint ? SU_FLASH : SU_PLAIN;
    if (b->mode == SLASH) { frame = b->t < raised ? once(b->t, 18, 4) : 4 + once(b->t - raised, 20, 4); if (glinting(f) && b->t / 3 % 2) look = SU_FLASH; }
    if (b->mode == HURT) frame = b->t < 0 ? 1 : once(b->t, HURT_TICKS, 3);
    if (b->mode == DIE) { if (b->t > 150 && !f->chief) return; frame = once(b->t, 36, 6); if (b->t > 110 && !f->chief && b->t / 4 % 2) return; }
    su_draw(obj, 0, b->x, b->y, 0, b->heading, frame, look);
}
void valley_draw(void) {
    for (int i = 0; i < FOLKS; i++) su_draw(OBJ_FOLK, i, su_fx(folk[i].x), su_fx(folk[i].y), 0, su_touch(hero.x, hero.y, su_fx(folk[i].x), su_fx(folk[i].y), 60) ? su_toward(hero.x - su_fx(folk[i].x), hero.y - su_fx(folk[i].y)) : folk[i].heading, su_frame(OBJ_FOLK), SU_PLAIN);
    for (int i = 0; i < foe_count; i++) draw_foe(&foes[i]);
    static const uint8_t set[] = { OBJ_HERO_IDLE, OBJ_HERO_RUN, OBJ_HERO_SLASH, OBJ_HERO_HURT, OBJ_HERO_DIE };
    const int frame = hero.mode == SLASH ? once(hero.t, CUT, 8) : hero.mode == HURT ? once(hero.t, HURT_TICKS, 3) : hero.mode == DIE ? once(hero.t, 40, 6) : su_frame(set[hero.mode]);
    if (!(hero.safe && hero.mode != DIE && hero.safe / 3 % 2)) su_draw(set[hero.mode], 0, hero.x, hero.y, 0, hero.heading, frame, SU_PLAIN);
    su_glow(hero.x, hero.y, 12, quest >= LIGHT ? 66 : 56, quest >= LIGHT ? 195 : 165);          // the ember on his sword
    if (quest == DUEL) su_glow(valley_chief()->b.x, valley_chief()->b.y, 14, 34, chief_in_light() ? 90 : 60);
    if (!su_thing_hidden(thorns)) su_glow(su_fx(gate.x), su_fx(gate.y), 12, 40, 110);
}
