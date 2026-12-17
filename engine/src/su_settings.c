// The settings page every game has, and what the player chose on it. tools/pack.js adds the letters of this file to every game.
#include <stdio.h>
#include <string.h>
#include "su_internal.h"

enum { VERSION = 1, FIXED = 4, MORE = 2, STEP = 10 };
typedef struct { uint8_t volume, light; uint16_t idle; } chosen;
static const uint16_t sleeps[] = { 30, 60, 120, 300, 0 };
static const char *const sleep_names[] = { SU_T("30 秒", "30 sec"), SU_T("1 分钟", "1 min"), SU_T("2 分钟", "2 min"), SU_T("5 分钟", "5 min"), SU_T("常亮", "Never") };
enum { SLEEPS = sizeof sleeps / sizeof *sleeps };
static const su_choice *extra;
static int extras, at;
static bool editing;
static chosen before;

static chosen now(void) { return (chosen){ (uint8_t)su_volume_now(), (uint8_t)su_light_now(), (uint16_t)su_idle_now() }; }
static const char *place(void) { static char name[20]; snprintf(name, sizeof name, "%s.s", game.id); return name; }

void su_settings_load(void) {
    chosen c = { 70, 80, (uint16_t)game.idle_secs };
    (void)su_fetch_save(place(), VERSION, &c, sizeof c);             // as it is when there is none
    su_volume(c.volume); su_light(c.light); su_idle(c.idle);
}

void su_settings_open(const su_choice *more, int n) { extra = more; extras = su_clamp(n, 0, MORE); at = 0; editing = false; before = now(); }

// The shortest time that is not shorter than the one now: a game may start with one that is not in the list.
static int sleep_at(void) {
    const int secs = su_idle_now(); int i = SLEEPS - 1;
    if (secs) for (i = 0; i < SLEEPS - 2 && sleeps[i] < secs; i++) { }
    return i;
}
static int choice_at(const su_choice *c) { return su_clamp(*c->value, 0, c->count - 1); }

static void change(int up) {
    if (at == 0) su_volume((su_volume_now() / STEP + up) * STEP);
    else if (at == 1) su_light((su_light_now() / STEP + up) * STEP);
    else if (at == 2) su_idle(sleeps[su_clamp(sleep_at() + up, 0, SLEEPS - 1)]);
    else { const su_choice *c = &extra[at - 3]; if (c->count > 1) *c->value = (choice_at(c) + up + c->count) % c->count; }      // with nothing to choose, what was chosen stays
}

bool su_settings_tick(const su_input *in) {
    const int rows = FIXED + extras;
    int step = in->hit[SU_UP] ? 1 : in->hit[SU_DOWN] ? -1 : 0;
    // Held down, a value goes on by itself.
    if (editing && at < 2) for (int k = SU_UP; k <= SU_DOWN; k++) if (in->ticks[k] > SU_TICK_HZ / 2 && in->ticks[k] % 8 == 0) step = k == SU_UP ? 1 : -1;
    if (step && editing) change(step);
    else if (step) at = (at - step + rows) % rows;
    if (in->hold[SU_OK] || (in->click[SU_OK] && at == rows - 1)) {
        const chosen c = now();
        if (memcmp(&c, &before, sizeof c)) (void)su_store(place(), VERSION, &c, sizeof c);
        editing = false;
        return true;
    }
    if (in->click[SU_OK]) editing = !editing;
    return false;
}

void su_settings_draw(void) {
    enum { X = 12, W = SU_W - 2 * X, PITCH = 17, RIGHT = X + W - 4 };
    const int rows = FIXED + extras, high = 26 + rows * PITCH + 17, top = (SU_H - high) / 2;
    su_window(top, high, SU_T("设置", "Settings"));
    for (int i = 0; i < rows; i++) {
        const int y = top + 26 + i * PITCH; const bool here = i == at, back = i == rows - 1;
        const int base = !here ? SU_SLATE : editing ? SU_LIME : SU_GOLD, ink = here ? SU_INK : SU_WHITE;
        su_rect(X + 1, y, W - 2, 15, base); su_rect(X, y + 1, W, 13, base);
        su_text(X + 5, y + 1, ink, back ? SU_T("返回", "Back") : i == 0 ? SU_T("音量", "Vol") : i == 1 ? SU_T("亮度", "Light") : i == 2 ? SU_T("息屏", "Sleep") : extra[i - 3].name);
        if (back) continue;
        if (i < 2) {
            const int value = i ? su_light_now() : su_volume_now();
            for (int k = 0; k < 10; k++) su_rect(SU_EN ? 48 + k * 3 : 43 + k * 4, y + 4, SU_EN ? 2 : 3, 7, k * 10 < value ? here ? SU_INK : SU_LIME : here ? editing ? SU_GREEN : SU_ORANGE : SU_INK);
            char text[8]; snprintf(text, sizeof text, "%d%%", value);
            su_small(RIGHT - su_small_w(text), y + 4, ink, text);
            continue;
        }
        const char *value = i == 2 ? sleep_names[sleep_at()] : extra[i - 3].values[choice_at(&extra[i - 3])];
        const int w = su_text_w(value), mid = 80;
        su_text(mid - w / 2, y + 1, ink, value);
        if (here && editing) { su_chevron(mid - 25, y + 7, -1, ink); su_chevron(mid + 23, y + 7, 1, ink); }
    }
    su_text_mid(top + 26 + rows * PITCH + 1, SU_LIME, at == rows - 1 ? SU_T("确定返回", "OK: back") : !editing ? SU_T("上下选 确定改", "OK: change") : at < 2 ? SU_T("上加下减 确定好", "UP +  DOWN -") : SU_T("上下换 确定好", "UP/DOWN, OK"));
}
