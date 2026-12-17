// From the motion sensor to a tilt a game can trust. The ports feed samples and games read su_input.
// The gyroscope says at once how fast the device turns, but what it adds up to drifts away. The accelerometer says where
// up is, but every push of a hand shakes it. So the gyroscope turns a remembered "up", and the accelerometer pulls it
// back, slowly: there is no lag and no drift. Believe the sensor only after several good samples, learn the grip and
// what the gyroscope shows at rest only while it is steady, and say so at once when the samples stop.
#include "su_internal.h"

enum { G = 8192, DPS = 64, LIVE = 3, GAP_MS = 120, STALE = SU_TICK_HZ / 2, TRY = 4 * SU_TICK_HZ, NEED = 8, SPAN_MS = 224, SPREAD = 890 /* 4.9 degrees */, FULL = 5461 /* 30 degrees */,
       REST = 14 * DPS /* more is a hand that moves, or a broken sensor */, PULL_MS = 500, ALONE_MS = 40 /* how soon the accelerometer is believed, with and without a gyroscope */, END = 32000 /* of the gyroscope's range */ };
typedef struct { int from, low, high, sum; } axis;       // one window of readings, counted from its first
static axis grip[2];
static int good, quiet_for, tries, count, odd, angle[2], centre[2], state, spun[3], rest[3];
static int32_t up[3];                                    // where up is, 16 * 8192 long: the screen's right, top and front
static uint32_t last_ms, began_ms;

void su_tilt_reset(void) { good = quiet_for = count = odd = 0; state = SU_TILT_OFF; }
void su_tilt_off(void) { state = SU_TILT_OFF; }
bool su_tilt_center(void) {
    count = odd = tries = 0;
    state = good >= LIVE ? SU_TILT_STEADY : SU_TILT_OFF;
    return state == SU_TILT_STEADY;
}

// Angles and not plain readings, so a full lean is the same lying flat and nearly upright.
static void lean_of(const int32_t v[3], int out[2]) {
    out[0] = (int16_t)su_toward(-v[0], -su_len(v[1], v[2])); out[1] = (int16_t)su_toward(-v[1], -v[2]);
}

static void learn(uint32_t ms, const int now[2], const int spin[3]) {
    bool fits = true;
    int d[2] = { 0, 0 };
    if (count) for (int k = 0; k < 2; k++) {
        d[k] = (int16_t)(now[k] - grip[k].from);
        int low = d[k] < grip[k].low ? d[k] : grip[k].low, high = d[k] > grip[k].high ? d[k] : grip[k].high;
        fits &= high - low <= SPREAD;
    }
    for (int k = 0; k < 3; k++) fits &= su_abs(spin[k]) <= REST;
    if (!fits && !odd) { odd = 1; return; }              // one jolt, such as the key press itself, is skipped
    if (!fits || !count) {                               // it moved: start again from here
        for (int k = 0; k < 2; k++) grip[k] = (axis){ .from = now[k] };
        for (int k = 0; k < 3; k++) spun[k] = spin[k];
        count = fits || !odd; odd = 0; began_ms = ms;
        return;
    }
    for (int k = 0; k < 2; k++) {
        if (d[k] < grip[k].low) grip[k].low = d[k];
        if (d[k] > grip[k].high) grip[k].high = d[k];
        grip[k].sum += d[k];
    }
    for (int k = 0; k < 3; k++) spun[k] += spin[k];
    count++;
    if (count < NEED || ms - began_ms < SPAN_MS) return;
    for (int k = 0; k < 2; k++) angle[k] = centre[k] = (int16_t)(grip[k].from + (grip[k].sum - grip[k].low - grip[k].high) / (count - 2));
    for (int k = 0; k < 3; k++) rest[k] = spun[k] / count;
    state = SU_TILT_READY;
}

void su_feel(uint32_t ms, const int pull[3], const int spin[3]) {
    static const int none[3];
    const int size = (int)su_len(pull[0], su_len(pull[1], pull[2]));
    const uint32_t gap = ms - last_ms;
    const bool sound = size >= G * 83 / 100 && size <= G * 118 / 100;      // shaken or falling it says nothing about up
    if (good && !gap) return;
    if (!sound && !(spin && state == SU_TILT_READY)) return;
    const int dt = !good || gap > 100 ? 100 : (int)gap;
    last_ms = ms;
    if (sound) { good = good && gap <= GAP_MS ? good + (good < LIVE) : 1; quiet_for = 0; }
    if (state == SU_TILT_READY && spin) {
        // What does not move in the world turns the other way in the hand: up x spin. 293 / 2^30 is a count for a millisecond.
        const int64_t a = spin[0] - rest[0], b = spin[1] - rest[1], c = spin[2] - rest[2], r = up[0], t = up[1], f = up[2];
        up[0] += (int32_t)((t * c - f * b) * dt * 293 >> 30); up[1] += (int32_t)((f * a - r * c) * dt * 293 >> 30); up[2] += (int32_t)((r * b - t * a) * dt * 293 >> 30);
    }
    const bool lost = spin && (su_abs(spin[0]) > END || su_abs(spin[1]) > END || su_abs(spin[2]) > END);      // it turned faster than that can say
    const int slow = spin && !lost ? PULL_MS : ALONE_MS;
    if (sound) for (int k = 0; k < 3; k++) up[k] = state == SU_TILT_READY ? up[k] + (pull[k] * 16 - up[k]) * dt / (dt + slow) : pull[k] * 16;
    int now[2]; lean_of(up, now);
    if (state == SU_TILT_STEADY) learn(ms, now, spin ? spin : none);
    else if (state == SU_TILT_READY) { angle[0] = now[0]; angle[1] = now[1]; }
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

// ---- something that follows the hand -----------------------------------------------------------------------------
// A damped spring: it goes a little too far and comes back, which is what makes it feel like a thing and not a needle.
// The angles are su_ang times 16, so that a slow spring does not stop short of where it is going.
void su_sway_tick(su_sway *s, const su_input *in) {
    enum { STIFF = 480, DAMP = 29, LEAN = 4005 * 16 /* 22 degrees */, TURN = 8192 * 16 /* 45 */ };
    if (in->can_tilt && (!s->begun || (in->tilt == SU_TILT_OFF && --s->wait <= 0))) { s->begun = su_tilt_center(); s->wait = SU_TICK_HZ; }
    int want[3] = { 0 };
    if (in->tilt == SU_TILT_READY && s->begun) {
        int v[2] = { in->tilt_x, in->tilt_y };
        for (int k = 0; k < 2; k++) { v[k] -= su_clamp(v[k], -3, 3); want[k] = su_clamp(v[k] * FULL * 16 / 100, -LEAN, LEAN); }      // a hand is never quite still
        want[2] = su_clamp(v[0] * TURN / 70, -TURN, TURN);
    }
    for (int k = 0; k < 3; k++) {
        s->speed[k] += ((want[k] - s->at[k]) * STIFF - s->speed[k] * DAMP) / SU_TICK_HZ;
        s->at[k] += s->speed[k] / SU_TICK_HZ;
    }
}

// It stands as on a tray. The lean is across and along the screen, and is shared out between nose and side by the heading.
void su_sway_pose(const su_sway *s, su_pose *p) {
    p->heading = (su_ang)(p->heading + s->at[2] / 16);
    const int x = s->at[0] / 16, y = s->at[1] / 16, across = su_sin14(p->heading), along = su_cos14(p->heading);
    p->pitch -= (x * across + y * along) >> 14;
    p->roll += (x * along - y * across) >> 14;
}
