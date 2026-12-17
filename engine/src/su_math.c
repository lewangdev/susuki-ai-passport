#include "su_internal.h"

static const SU_NEAR int16_t quarter[257] = {
#include "sine.inc"
};

int SU_HOT su_sin14(su_ang a) {
    unsigned i = ((unsigned)a + 32) >> 6 & 1023, q = i >> 8, n = i & 255;
    int v = quarter[q & 1 ? 256 - n : n];
    return q & 2 ? -v : v;
}

// atan2 by a polynomial: within 0.3 degrees.
su_ang su_toward(fx dx, fx dy) {
    int64_t x = dx, y = -(int64_t)dy, ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    if (!ax && !ay) return 0;
    bool flat = ax > ay;
    int32_t r = (int32_t)((flat ? ay : ax) * 16384 / (flat ? ax : ay));        // 0..1 in 2.14
    int32_t a = (r * 8192 >> 14) + ((int32_t)((int64_t)r * (16384 - r) >> 14) * 2847 >> 14);
    if (flat) a = 16384 - a;                                                   // now measured from up
    if (y < 0) a = 32768 - a;
    return (su_ang)(x < 0 ? -a : a);
}

uint32_t su_sqrt(uint32_t v) {
    uint32_t r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    for (; b; b >>= 2) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; }
    return r;
}

fx su_len(fx dx, fx dy) {
    uint32_t x = (uint32_t)su_abs(dx), y = (uint32_t)su_abs(dy); int s = 0;
    while ((x | y) >> 15) { x >>= 1; y >>= 1; s++; }
    // Keep what precision there is for short lengths.
    while (s > -8 && (x | y) && !((x | y) >> 14)) { x <<= 1; y <<= 1; s--; }
    uint32_t r = su_sqrt(x * x + y * y);
    return (fx)(s >= 0 ? r << s : r >> -s);
}

static uint32_t state = 1;
void su_seed(uint32_t seed) { state = seed ? seed : 1; }
uint32_t su_rand(void) { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
int su_range(int lo, int hi) { return hi <= lo ? lo : lo + (int)(su_rand() % (uint32_t)(hi - lo + 1)); }
