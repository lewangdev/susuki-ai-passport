// A small synthesizer. The game's task leaves commands in a ring; the sound task takes them out and fills blocks.
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "su_internal.h"

enum { VOICES = 8, TRACKS = 3, RING = 32 };
typedef struct { uint32_t phase, step; int32_t slide; int left, total, attack, wait, volume; uint8_t wave; } voice;
typedef struct { const char *text, *at; int tempo, octave, length, volume, wave, left; voice v; } track;
typedef struct { enum { PLAY, HUM, MUSIC } kind; su_sfx part; const char *text[TRACKS]; } command;

static command ring[RING];
static atomic_uint head, tail;
static atomic_int loud = 70;
static atomic_bool quiet;
static voice voices[VOICES], hum;
static int hum_volume, hum_now, last_wave = -1, last_hz = -1, last_volume = -1;
static track tracks[TRACKS];
static uint32_t noise = 0x1234567;
static int soft;

static void send(const command *c) {
    unsigned h = atomic_load_explicit(&head, memory_order_relaxed);
    if (h - atomic_load_explicit(&tail, memory_order_acquire) >= RING) return;     // too much at once: drop it
    ring[h % RING] = *c;
    atomic_store_explicit(&head, h + 1, memory_order_release);
}

void su_play(const su_sfx *parts, int n) { for (int i = 0; i < n; i++) send(&(command){ .kind = PLAY, .part = parts[i] }); }
void su_hum(int wave, int hz, int volume) {
    if (wave == last_wave && hz == last_hz && volume == last_volume) return;
    last_wave = wave; last_hz = hz; last_volume = volume;
    send(&(command){ .kind = HUM, .part = { .wave = (uint8_t)wave, .volume = (uint8_t)volume, .from = (uint16_t)hz } });
}
void su_music(const char *a, const char *b, const char *c) { send(&(command){ .kind = MUSIC, .text = { a, b, c } }); }
void su_volume(int percent) { atomic_store(&loud, su_clamp(percent, 0, 100)); }
int su_volume_now(void) { return atomic_load(&loud); }

void su_quiet(bool on) { atomic_store(&quiet, on); }

static uint32_t step_of(unsigned hz) { return (uint32_t)(((uint64_t)hz << 32) / SU_RATE); }

static void begin(const su_sfx *s) {
    voice *v = &voices[0];
    for (int i = 0; i < VOICES; i++) { if (voices[i].left <= 0) { v = &voices[i]; break; } if (voices[i].left < v->left) v = &voices[i]; }
    int n = s->ms * (SU_RATE / 1000); if (n < 16) n = 16;
    uint32_t a = step_of(s->from), b = step_of(s->to ? s->to : s->from);
    *v = (voice){ .step = a, .slide = (int32_t)(((int64_t)b - a) / n), .left = n, .total = n, .attack = s->attack_ms * (SU_RATE / 1000) + 24, .wait = s->delay_ms * (SU_RATE / 1000), .volume = s->volume, .wave = s->wave };
}

// -8192..8191
static inline int wave_at(int wave, uint32_t phase) {
    switch (wave) {
    case SU_SQUARE: return phase >> 31 ? -5200 : 5200;
    case SU_PULSE: return phase >> 30 ? -2600 : 7000;
    case SU_TRIANGLE: { int p = (int)(phase >> 17); return (p < 16384 ? p : 32767 - p) - 8192; }
    case SU_SINE: return su_sin14((su_ang)(phase >> 16)) / 2;
    default: return (int)(noise >> 18) - 8192;
    }
}

static int number(const char **p, int otherwise) {
    if (**p < '0' || **p > '9') return otherwise;
    int n = 0;
    while (**p >= '0' && **p <= '9') n = n * 10 + *(*p)++ - '0';
    return n;
}

static int duration(track *t) {
    int len = number(&t->at, t->length), n = SU_RATE * 240 / (t->tempo * (len > 0 ? len : 4)), dot = n;
    while (*t->at == '.') { dot /= 2; n += dot; t->at++; }
    return n;
}

// C in octave 0 upward, in hundredths of a Hz: higher octaves double it.
static const uint16_t semitone[12] = { 1635, 1732, 1835, 1945, 2060, 2183, 2312, 2450, 2596, 2750, 2914, 3087 };

static void next_note(track *t) {
    static const int8_t of[7] = { 9, 11, 0, 2, 4, 5, 7 };
    for (int wraps = 0; t->text;) {
        char c = *t->at;
        if (!c) { if (wraps++) { t->text = NULL; return; } t->at = t->text; continue; }
        t->at++;
        if (c >= 'a' && c <= 'g') {
            int n = of[c - 'a'] + 12 * t->octave;
            for (;; t->at++) { if (*t->at == '+' || *t->at == '#') n++; else if (*t->at == '-') n--; else break; }
            n = su_clamp(n, 0, 107);
            int len = duration(t);
            while (*t->at == '&') { t->at++; while (*t->at == ' ') t->at++; if (*t->at >= 'a' && *t->at <= 'g') { t->at++; while (*t->at == '+' || *t->at == '-' || *t->at == '#') t->at++; } len += duration(t); }
            uint32_t phase = t->v.phase;
            t->v = (voice){ .phase = phase, .step = (uint32_t)((((uint64_t)semitone[n % 12] << (n / 12)) << 32) / (SU_RATE * 100)), .left = len, .total = len, .attack = 48, .volume = t->volume, .wave = (uint8_t)t->wave };
            t->left = len;
            return;
        }
        if (c == 'r') { t->left = duration(t); t->v.left = 0; return; }
        if (c == 't') t->tempo = su_clamp(number(&t->at, 120), 30, 300);
        else if (c == 'o') t->octave = su_clamp(number(&t->at, 4), 0, 8);
        else if (c == 'l') t->length = su_clamp(number(&t->at, 4), 1, 64);
        else if (c == 'v') t->volume = su_clamp(number(&t->at, 50), 0, 100);
        else if (c == 'w') t->wave = su_clamp(number(&t->at, 0), 0, 4);
        else if (c == '>') t->octave++;
        else if (c == '<') t->octave--;
    }
}

static void take(void) {
    unsigned t = atomic_load_explicit(&tail, memory_order_relaxed);
    while (t != atomic_load_explicit(&head, memory_order_acquire)) {
        const command *c = &ring[t % RING];
        if (c->kind == PLAY) begin(&c->part);
        else if (c->kind == HUM) { hum.wave = c->part.wave; hum_volume = c->part.volume; if (c->part.from) hum.step = step_of(c->part.from); }
        else for (int i = 0; i < TRACKS; i++) tracks[i] = (track){ .text = c->text[i], .at = c->text[i], .tempo = 120, .octave = 4, .length = 4, .volume = 50 };
        atomic_store_explicit(&tail, ++t, memory_order_release);
    }
}

static inline int play_voice(voice *v, bool ring_out) {
    if (v->left <= 0) return 0;
    if (v->wait > 0) { v->wait--; return 0; }
    int done = v->total - v->left, level = v->volume;
    if (done < v->attack) level = level * done / v->attack;
    int fall = ring_out ? v->left > 1200 ? 256 : v->left * 256 / 1200 : (int)((int64_t)v->left * 256 / v->total);   // notes hold, effects fade
    int s = wave_at(v->wave, v->phase) * level / 100 * fall >> 8;
    v->phase += v->step; v->step += (uint32_t)v->slide; v->left--;
    return s;
}

void su_render_audio(int16_t *out, int n) {
    take();
    if (atomic_load(&quiet)) { memset(out, 0, (size_t)n * sizeof *out); return; }
    const int volume = atomic_load(&loud);
    for (int i = 0; i < n; i++) {
        noise = noise * 1664525u + 1013904223u;
        int mix = 0;
        for (int k = 0; k < VOICES; k++) mix += play_voice(&voices[k], false);
        for (int k = 0; k < TRACKS; k++) {
            track *t = &tracks[k];
            if (!t->text) continue;
            if (t->left <= 0) next_note(t);
            if (!t->text) continue;
            mix += play_voice(&t->v, true) / 2; t->left--;
        }
        if (!(i & 31)) hum_now += (hum_volume > hum_now) - (hum_volume < hum_now);
        if (hum_now) { mix += wave_at(hum.wave, hum.phase) * hum_now / 100; hum.phase += hum.step; }
        soft += (mix * 16 - soft) * 5 / 8;                  // rounds the edges off square waves: they are shrill on this speaker
        mix = soft / 16 * volume / 50;
        // Bend, do not break, when a lot sounds at once.
        if (mix > 16000) mix = 16000 + (mix - 16000) / 4; else if (mix < -16000) mix = -16000 + (mix + 16000) / 4;
        out[i] = (int16_t)su_clamp(mix, -32767, 32767);
    }
}
