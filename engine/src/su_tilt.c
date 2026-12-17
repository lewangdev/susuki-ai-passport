// From accelerometer samples to a tilt a game can trust. The ports feed samples and games read su_input.
// The rules come from the AI Passport notes on motion games: believe the sensor only after several good samples,
// learn the grip only while it is steady, and say so at once when the samples stop.
#include "su_internal.h"

enum { G = 8192, LIVE = 3, GAP_MS = 120, STALE = SU_TICK_HZ / 2, TRY = 4 * SU_TICK_HZ, NEED = 8, SPAN_MS = 224, SPREAD = 890 /* 4.9 degrees */, FULL = 5461 /* 30 degrees */ };
typedef struct { int from, low, high, sum; } axis;       // one window of readings, counted from its first
static axis grip[2];
static int good, quiet_for, tries, count, odd, angle[2], centre[2], state;
static uint32_t last_ms, began_ms;

void su_tilt_reset(void) { good = quiet_for = count = odd = 0; state = SU_TILT_OFF; }
void su_tilt_off(void) { state = SU_TILT_OFF; }
bool su_tilt_center(void) {
    count = odd = tries = 0;
    state = good >= LIVE ? SU_TILT_STEADY : SU_TILT_OFF;
    return state == SU_TILT_STEADY;
}

static void learn(uint32_t ms, const int now[2]) {
    bool fits = true;
    int d[2] = { 0, 0 };
    if (count) for (int k = 0; k < 2; k++) {
        d[k] = (int16_t)(now[k] - grip[k].from);
        int low = d[k] < grip[k].low ? d[k] : grip[k].low, high = d[k] > grip[k].high ? d[k] : grip[k].high;
        fits &= high - low <= SPREAD;
    }
    if (!fits && !odd) { odd = 1; return; }              // one jolt, such as the key press itself, is skipped
    if (!fits || !count) {                               // it moved: start again from here
        for (int k = 0; k < 2; k++) grip[k] = (axis){ .from = now[k] };
        count = 1; odd = 0; began_ms = ms;
        return;
    }
    for (int k = 0; k < 2; k++) {
        if (d[k] < grip[k].low) grip[k].low = d[k];
        if (d[k] > grip[k].high) grip[k].high = d[k];
        grip[k].sum += d[k];
    }
    count++;
    if (count < NEED || ms - began_ms < SPAN_MS) return;
    for (int k = 0; k < 2; k++) angle[k] = centre[k] = (int16_t)(grip[k].from + (grip[k].sum - grip[k].low - grip[k].high) / (count - 2));
    state = SU_TILT_READY;
}

void su_feel(uint32_t ms, int right, int top, int front) {
    int size = (int)su_len(right, su_len(top, front));
    uint32_t gap = ms - last_ms;
    if (size < G * 83 / 100 || size > G * 118 / 100) return;      // shaken or falling: this says nothing about the grip
    if (good && !gap) return;
    good = good && gap <= GAP_MS ? good + (good < LIVE) : 1;
    last_ms = ms; quiet_for = 0;
    // Angles and not plain readings, so a full lean is the same lying flat and nearly upright.
    const int now[2] = { (int16_t)su_toward(right * 4, -su_len(top * 4, front * 4)), (int16_t)su_toward(top * 4, -front * 4) };
    if (state == SU_TILT_STEADY) learn(ms, now);
    else if (state == SU_TILT_READY) {
        int dt = gap > 100 ? 100 : (int)gap;
        for (int k = 0; k < 2; k++) angle[k] = (int16_t)(angle[k] + (int16_t)(now[k] - angle[k]) * dt / (dt + 40));
    }
}

void su_tilt_tick(su_input *in) {
    if (quiet_for < STALE) quiet_for++; else good = 0;
    if (state != SU_TILT_OFF && !good) state = SU_TILT_OFF;
    if (state == SU_TILT_STEADY && ++tries >= TRY) state = SU_TILT_OFF;
    in->can_tilt = good >= LIVE; in->tilt = (uint8_t)state;
    in->tilt_x = in->tilt_y = 0;
    if (state != SU_TILT_READY) return;
    in->tilt_x = (int8_t)su_clamp((int16_t)(angle[0] - centre[0]) * 100 / FULL, -100, 100);
    in->tilt_y = (int8_t)su_clamp((int16_t)(angle[1] - centre[1]) * 100 / FULL, -100, 100);
}
