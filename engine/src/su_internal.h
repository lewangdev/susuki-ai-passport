// What the engine's files and the ports share, and games should not use.
#pragma once
#include "susuki.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_cpu.h"
#include "soc/extmem_reg.h"
// Runs from RAM: the flash cache is left to the art. Never inlined, or it would move into a caller that is in flash.
#define SU_HOT IRAM_ATTR __attribute__((noinline))
#define SU_NEAR DRAM_ATTR     // a small table that is read all the time: the same
#define SU_CLOCK() esp_cpu_get_cycle_count()
// Starts to bring n bytes of art into the cache, 32 at a time, while the processor does something else. One at a time:
// when the last one is still under way nothing happens, and the bytes are read when they are needed.
static inline __attribute__((always_inline)) void su_fetch(const void *from, unsigned n) {
    if (!(REG_READ(EXTMEM_ICACHE_PRELOAD_CTRL_REG) & EXTMEM_ICACHE_PRELOAD_DONE)) return;
    REG_WRITE(EXTMEM_ICACHE_PRELOAD_ADDR_REG, (uint32_t)(uintptr_t)from & ~31u);
    REG_WRITE(EXTMEM_ICACHE_PRELOAD_SIZE_REG, (((uint32_t)(uintptr_t)from & 31) + n + 31) >> 5);
    REG_WRITE(EXTMEM_ICACHE_PRELOAD_CTRL_REG, EXTMEM_ICACHE_PRELOAD_ENA);
}
#else
#define SU_HOT
#define SU_NEAR
#define SU_CLOCK() 0u
static inline void su_fetch(const void *from, unsigned n) { (void)from; (void)n; }
#endif
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "The pack is little-endian"
#endif

enum { SU_LEVELS = 12, SU_GLOW_FIRST = 208 };
typedef struct { int16_t x, y; uint16_t w, h; uint32_t body, rows; } su_pic;      // rows: where every 16th row begins
typedef struct { uint32_t at[6]; uint8_t w, h, n, pad[5]; } su_skin;              // five groups of runs, see tools/pack.js
typedef struct { uint16_t code; uint8_t advance, pad; uint16_t row[14]; } su_letter;
typedef struct { uint16_t w, h, things, marks, vw, vh, top, strips; uint32_t chars, flags, cells, thing, pic, mark, map, low, mat, heights, plan, left; } su_level_head;
typedef struct {
    char magic[4];
    uint32_t version, size, defs, pics, skins, levels, letters, ramp_end;
    uint32_t at_palette, at_dim, at_remap, at_ways, at_defs, at_pics, at_skins, at_levels, at_letters;
    uint32_t squash, rise, unsquash, pad;      // 16.16
} su_pack;
_Static_assert(sizeof(su_def) == 24 && sizeof(su_pic) == 16 && sizeof(su_skin) == 32 && sizeof(su_letter) == 32 && sizeof(su_level_head) == 64 && sizeof(su_pack) == 88, "tools/pack.js writes these");

extern struct su_open {
    const uint8_t *base; const su_pack *head;
    const uint16_t *palette; const uint8_t *dim, *remap; const int8_t *ways; const su_def *defs; const su_pic *pics; const su_skin *skins; const su_letter *letters;
    const uint8_t *chars, *flags; const uint16_t *cells, *thing_pics; const su_thing *things; const su_mark *marks;
    // The ground as the camera sees it: colours, then heights for 4 x 4 px and what grows for 8 x 8, and the
    // heights of the land itself every 16 px.
    const uint8_t *map, *low, *mat, *heights;
    const uint8_t *plan;               // which strip of 320 rows comes where, from the north; NULL when the level is one picture
    int w, h, vw, vh, top, nthings, nmarks, left;      // left: px of the land west of what is stored. map, low and mat point that much before it
} su_p;
// The picture: a colour from the palette, and how high above sea level that pixel is. At one place in the picture what
// is higher is nearer to the camera, so comparing heights puts everything in front of what is behind it.
extern uint8_t su_fb[SU_PX_H][SU_PX_W], su_hb[SU_PX_H][SU_PX_W];
enum { SU_STRIP = 320 };
// Where row y of the ground is in map (px 1), low (px 4) or mat (px 8). y counts from the top of the level in steps of px.
static inline __attribute__((always_inline)) int su_strip_row(int y, const int px) {
    if (!su_p.plan) return y;
    const int at = (unsigned)y / (unsigned)(SU_STRIP / px);
    return y + (su_p.plan[at] - at) * (SU_STRIP / px);
}
typedef struct { int x, y; } su_view;                    // the px of su_p.map in the picture's upper left corner
extern su_view su_v;
// Where a place is in the picture, in px. z is px above sea level.
static inline int su_px(fx x) { return (x >> 15) - su_v.x; }
static inline int su_py(fx y, int z) { return (int)(((int64_t)y * su_p.head->squash) >> 31) + su_p.top - (int)((z * (int64_t)su_p.head->rise + 32768) >> 16) - su_v.y; }

// Where the time of a picture goes, in clock cycles, added up. The device port prints and clears them.
enum { SU_T_GROUND, SU_T_GRASS, SU_T_THINGS, SU_T_LIVE, SU_T_LAMPS, SU_T_SCAN, SU_T_PARTS };
extern uint32_t su_spent[SU_T_PARTS];

// ports -> engine
void su_boot(uint32_t seed, int scene);                  // after su_pack_open
void su_step(const bool raw[SU_KEYS]);                   // one tick. `raw` is at most one key, already settled
bool su_render(void);                                    // one picture into su_fb; false when the screen is off
void su_scan(int row, int rows, uint16_t *out);          // rows of su_fb, lit: 240 px each, for the panel
// While one picture goes to the panel: the rows above `free` have been scanned, so the ground of the next picture can be
// drawn into them. su_ahead(0) first says where that will be, and su_scan then fetches it. Call it after the
// ticks of the next picture. It does a little at a time; su_render does the rest.
void su_ahead(int free);
// A fresh sample of the motion sensor, along the screen's right, top and front. pull: the accelerometer, 8192 for 1 g; at
// rest it points up. spin: the gyroscope, 64 for a degree a second, by the right-hand rule, or NULL without one. Give it
// every sample, about a hundred a second, in order. Call it from the task that calls su_step.
void su_feel(uint32_t ms, const int pull[3], const int spin[3]);
void su_set_battery(int percent);
extern bool su_big_endian;                               // the panel takes the high byte first
// The shared analogue pin, for ports whose keys are not already filtered: returns the key that counts, or -1.
typedef struct { int locked, candidate, ms; } su_filter;
int su_filter_tick(su_filter *f, int raw, int ms);
// engine -> ports. A game has two saves: its id, and its id with ".s" for the settings.
bool su_port_store(const char *game, const void *data, size_t size);
size_t su_port_fetch(const char *game, void *data, size_t size);
// engine files -> each other
void su_world_reset(void);
bool su_ground_rows(su_view v, int from, int to);        // rows of ground and grass; from and to are steps of 8 px
void su_land_reset(void);
void su_press(fx x, fx y, int radius);                   // something stands here: grass bends away in the next picture
void su_skin_draw(int obj, int paint, const su_pose *p, int frame, int look);
void su_lit_start(void);
extern uint8_t su_remap[SU_LEVELS * 256];               // su_p.remap, copied into RAM by su_lit_start
void su_bits_tick(void);
void su_quiet(bool on);                                  // the screen is off: no sound, and the music waits
void su_settings_load(void);                             // what the player chose, or what the game starts with
bool su_store(const char *name, int version, const void *data, size_t size);
bool su_fetch_save(const char *name, int version, void *data, size_t size);
void su_chevron(int x, int y, int way, int colour);      // 3 x 5; way 1 points right, -1 left
void su_tilt_reset(void);
void su_tilt_tick(su_input *in);
extern int su_wind_tick;
int su_failed_checks(void);
