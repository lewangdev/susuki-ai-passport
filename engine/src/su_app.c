// The loop both ports share: keys, ticks, the picture, idling and saves.
#include <stdio.h>
#include <string.h>
#include "su_internal.h"

enum { HOLD_TICKS = SU_TICK_HZ / 2, CONFIRM_MS = 40, RELEASE_MS = 120, SAVE_MAX = 512 };
static su_input in;
static uint32_t ticks, idle;
static int idle_secs, light = 80;
static bool asleep, waking;
static int battery = -1, failed;

uint32_t su_ticks(void) { return ticks; }
int su_battery(void) { return battery; }
void su_set_battery(int percent) { battery = percent; }
void su_awake(void) { idle = 0; }
void su_idle(int secs) { idle_secs = secs > 0 ? secs : 0; }
int su_idle_now(void) { return idle_secs; }
void su_light(int percent) { light = su_clamp(percent, 10, 100); }       // never dark: the way back must be seen
int su_light_now(void) { return light; }
int su_failed_checks(void) { return failed; }
void su_check(const char *name, bool ok) { printf("%s  %s\n", ok ? "PASS" : "FAIL", name); failed += !ok; }

// The same lock the board's key driver has: a new key counts after 40 ms, and a held one is let go after 120 ms.
int su_filter_tick(su_filter *f, int raw, int ms) {
    if (raw == f->locked) { f->candidate = raw; f->ms = 0; return f->locked; }
    if (raw != f->candidate) { f->candidate = raw; f->ms = 0; }
    f->ms += ms;
    if (f->ms >= (f->locked < 0 ? CONFIRM_MS : RELEASE_MS)) { f->locked = raw; f->ms = 0; }
    return f->locked;
}

void su_boot(uint32_t seed, int scene) {
    memset(&in, 0, sizeof in);
    ticks = idle = 0; asleep = waking = false; su_quiet(false); su_tilt_reset();
    su_seed(seed);
    su_settings_load();
    su_sky(15, 0x303050, 0xffffff);
    game.start(scene);
}

void su_step(const bool raw[SU_KEYS]) {
    bool any = false;
    for (int k = 0; k < SU_KEYS; k++) {
        bool was = in.down[k], now = raw[k];
        any |= now;
        in.hit[k] = now && !was;
        in.click[k] = was && !now && in.ticks[k] < HOLD_TICKS;
        in.ticks[k] = now ? (uint16_t)(was ? in.ticks[k] + (in.ticks[k] < 60000) : 1) : 0;
        in.hold[k] = in.ticks[k] == HOLD_TICKS && now;
        in.down[k] = now;
    }
    idle = any ? 0 : idle + 1;
    su_tilt_tick(&in);
    if (asleep) {
        if (!any) return;
        asleep = false; waking = true; su_quiet(false);                  // the press that wakes the screen does nothing else
    }
    if (waking) { if (!any) waking = false; memset(in.hit, 0, sizeof in.hit); memset(in.click, 0, sizeof in.click); memset(in.hold, 0, sizeof in.hold); memset(in.down, 0, sizeof in.down); return; }
    ticks++; su_wind_tick++;
    su_bits_tick();
    if (su_cam.shake > 0 && ticks % 4 == 0) su_cam.shake--;
    game.tick(&in);
    if (idle_secs > 0 && idle >= (uint32_t)idle_secs * SU_TICK_HZ) { asleep = true; su_quiet(true); }
}

bool su_render(void) {
    if (asleep) return false;
    game.draw();
    return true;
}

// ---- saves ------------------------------------------------------------------------------------------------------
typedef struct { uint32_t magic, version, size, sum; } save_head;
static uint32_t sum_of(const uint8_t *p, size_t n, uint32_t h) { while (n--) h = (h ^ *p++) * 16777619u; return h; }

bool su_store(const char *name, int version, const void *data, size_t size) {
    static uint8_t block[sizeof(save_head) + SAVE_MAX];
    if (size > SAVE_MAX) return false;
    save_head h = { 0x56535553u, (uint32_t)version, (uint32_t)size, 0 };
    h.sum = sum_of(data, size, sum_of((const uint8_t *)&h, 12, 2166136261u));
    memcpy(block, &h, sizeof h); memcpy(block + sizeof h, data, size);
    return su_port_store(name, block, sizeof h + size);
}

bool su_fetch_save(const char *name, int version, void *data, size_t size) {
    static uint8_t block[sizeof(save_head) + SAVE_MAX];
    save_head h;
    if (size > SAVE_MAX || su_port_fetch(name, block, sizeof block) != sizeof h + size) return false;
    memcpy(&h, block, sizeof h);
    if (h.magic != 0x56535553u || h.version != (uint32_t)version || h.size != size || h.sum != sum_of(block + sizeof h, size, sum_of((const uint8_t *)&h, 12, 2166136261u))) return false;
    memcpy(data, block + sizeof h, size);
    return true;
}
bool su_save(int version, const void *data, size_t size) { return su_store(game.id, version, data, size); }
bool su_load(int version, void *data, size_t size) { return su_fetch_save(game.id, version, data, size); }
