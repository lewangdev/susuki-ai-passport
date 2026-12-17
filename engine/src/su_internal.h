// What the engine's files and the ports share, and games should not use.
#pragma once
#include "susuki.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define SU_HOT IRAM_ATTR      // runs from RAM: the flash cache is left to the art
#else
#define SU_HOT
#endif
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "The pack is little-endian"
#endif

typedef struct { int16_t x, y; uint16_t w, h; uint32_t body, shade; } su_pic;
typedef struct { uint16_t code; uint8_t advance, pad; uint16_t row[14]; } su_letter;
typedef struct { uint16_t w, h, things, marks; uint32_t tiles, chars, flags, cells, thing, mark, outside; } su_level_head;
typedef struct {
    char magic[4];
    uint32_t version, size, defs, pics, tiles, levels, letters;
    uint32_t at_palette, at_dim, at_defs, at_pics, at_tiles, at_levels, at_letters;
    uint32_t squash, rise, unsquash;      // 16.16
} su_pack;
_Static_assert(sizeof(su_def) == 24 && sizeof(su_pic) == 16 && sizeof(su_letter) == 32 && sizeof(su_level_head) == 36 && sizeof(su_pack) == 72, "tools/pack.js writes these");

extern struct su_open {
    const uint8_t *base; const su_pack *head;
    const uint16_t *palette; const uint8_t *dim; const su_def *defs; const su_pic *pics; const uint8_t *tex; const su_letter *letters;
    const uint8_t *tiles, *chars, *flags; const uint16_t *cells; const su_thing *things; const su_mark *marks;
    const uint8_t *beyond;                // the tile outside the map
    int w, h, nthings, nmarks;
} su_p;
extern uint8_t su_fb[SU_H][SU_W], su_hb[SU_H][SU_W];

// ports -> engine
void su_boot(uint32_t seed, int scene);                  // after su_pack_open
void su_step(const bool raw[SU_KEYS]);                   // one tick. `raw` is at most one key, already settled
bool su_render(void);                                    // one picture into su_fb; false when the screen is off
void su_scan(int row, int rows, uint16_t *out);          // rows of su_fb, lit and doubled: 240 x 2 px each
// A fresh accelerometer sample, 8192 for 1 g: how far up the screen's right edge, top edge and front point, with the
// first two turned round (lowering the right edge makes `right` positive). Call from the task that calls su_step.
void su_feel(uint32_t ms, int right, int top, int front);
void su_set_battery(int percent);
extern bool su_big_endian;                               // the panel takes the high byte first
// The shared analogue pin, for ports whose keys are not already filtered: returns the key that counts, or -1.
typedef struct { int locked, candidate, ms; } su_filter;
int su_filter_tick(su_filter *f, int raw, int ms);
// engine -> ports
bool su_port_store(const char *game, const void *data, size_t size);
size_t su_port_fetch(const char *game, void *data, size_t size);
// engine files -> each other
void su_world_reset(void);
void su_bits_tick(void);
void su_quiet(bool on);                                  // the screen is off: no sound, and the music waits
void su_tilt_reset(void);
void su_tilt_tick(su_input *in);
extern int su_wind_tick;
int su_failed_checks(void);
