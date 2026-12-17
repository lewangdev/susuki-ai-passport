// The smallest whole game: walk round a meadow at dusk and stand by every lantern. Copy it with ./susuki new NAME.
#include <stdio.h>
#include "pack.h"
#include "susuki.h"

static struct { fx x, y; su_ang heading; bool walking; } hero;
static bool seen[32], asked;
static int found, lanterns;

static void start(int scene) {
    (void)scene;
    su_level_open(LEVEL_MEADOW);
    su_mark at;
    su_mark_find(MARK_START, 0, &at);
    hero.x = su_fx(at.x); hero.y = su_fx(at.y); hero.heading = at.heading; hero.walking = true;
    found = lanterns = 0; asked = false;
    for (int i = 0; i < su_thing_count(); i++) if (su_thing_at(i)->obj == OBJ_LANTERN && lanterns < 32) seen[lanterns++] = false;
    su_sky(9, 0x54489a, 0xffe0b0);
    su_music("t92 l8 v34 w2 o4 e4 g a b4. a g4 e4 d2 e4 g a b4 > d4 < b1", "t92 v26 w3 o2 e1 c1 e1 g1", NULL);
}

static void tick(const su_input *in) {
    if (in->down[SU_UP]) hero.heading -= SU_DEG(2.4);         // turn left
    if (in->down[SU_DOWN]) hero.heading += SU_DEG(2.4);       // turn right
    if (in->hit[SU_OK]) hero.walking = !hero.walking;
    // A Motion model can be tilted as well. It learns how it is held at the start, and whenever OK is pressed.
    if (in->can_tilt && (!asked || in->hit[SU_OK])) asked = su_tilt_center();
    if (su_abs(in->tilt_x) > 6) hero.heading += SU_DEG(2.4) * in->tilt_x / 50;       // 0 without a sensor
    if (hero.walking) {
        hero.x += su_ahead_x(hero.heading, FX(0.6)); hero.y += su_ahead_y(hero.heading, FX(0.6));
        su_slide(&hero.x, &hero.y, 6);
    }
    for (int i = 0, n = 0; i < su_thing_count(); i++) {
        const su_thing *t = su_thing_at(i);
        if (t->obj != OBJ_LANTERN || n >= lanterns) continue;
        if (!seen[n] && su_touch(hero.x, hero.y, su_fx(t->x), su_fx(t->y), 24)) {
            static const su_sfx chime[] = { { SU_SINE, 60, 880, 0, 260, 4, 0 }, { SU_SINE, 50, 1320, 0, 420, 4, 90 } };
            seen[n] = true; found++; SU_PLAY(chime);
            su_puff(su_fx(t->x), su_fx(t->y), 20, 12, SU_GOLD, FX(0.7), 50, 4);
        }
        n++;
    }
    su_cam.x = hero.x; su_cam.y = hero.y; su_cam.clear = 1;
}

static void draw(void) {
    su_world();
    su_draw(OBJ_HERO, 0, hero.x, hero.y, 0, hero.heading, hero.walking ? su_frame(OBJ_HERO) : 0, SU_PLAIN);
    char text[16];
    snprintf(text, sizeof text, "%d/%d", found, lanterns);
    su_label(12, 10, SU_GOLD, SU_T("石灯", "Lamps")); su_label(SU_EN ? 48 : 40, 10, SU_WHITE, text);
    if (found == lanterns) su_label(30, 60, SU_WHITE, SU_T("都找到了", "All found"));
}

// The stand-in player: turn toward the nearest lantern not seen yet.
static void autoplay(bool key[SU_KEYS], int tilt[2]) {
    (void)tilt;
    fx best = INT32_MAX; su_ang want = hero.heading;
    for (int i = 0, n = 0; i < su_thing_count(); i++) {
        const su_thing *t = su_thing_at(i);
        if (t->obj != OBJ_LANTERN) continue;
        fx dx = su_fx(t->x) - hero.x, dy = su_fx(t->y) - hero.y, far = su_len(dx, dy);
        if (!seen[n++] && far < best) { best = far; want = su_toward(dx, dy); }
    }
    int turn = su_turn_to(hero.heading, want);
    key[SU_UP] = turn < -SU_DEG(9); key[SU_DOWN] = turn > SU_DEG(9);
}
static bool done(void) { return found == lanterns; }
static void report(void) { su_check("every lantern can be reached", found == lanterns && lanterns > 0); }

const su_game game = { .id = "template", .title = "Template", .idle_secs = 120, .start = start, .tick = tick, .draw = draw, .autoplay = autoplay, .done = done, .report = report };
