// Susuki for AI Passport: a pixel-art game engine for an ESP32-C3 with a 240 x 320 screen and three buttons.
//
// The picture is 240 x 320, seen by a camera that looks down at the ground at a slant (40 degrees) and never turns:
// what drives or walks turns under it. One unit of the world is two pixels: x right (east), y toward the viewer (south),
// heights up. The UI has a grid of its own, 120 x 160, where every dot is 2 x 2 pixels.
// Nothing here uses floating point (the chip has none) or allocates memory after start.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { SU_W = 120, SU_H = 160, SU_PX_W = 240, SU_PX_H = 320, SU_TICK_HZ = 60, SU_FRAME_TICKS = 2, SU_RATE = 16000, SU_TILE = 32 };

// ---- language ----------------------------------------------------------------------------------------------------
// One source, two languages: SU_T("开始", "Start") is the Chinese text, or the English one when built with SU_LANG=en.
// Only constants, so it also works in static tables. English is wider: use SU_EN where the layout has to differ.
#ifndef SU_EN
#define SU_EN 0
#endif
#if SU_EN
#define SU_T(zh, en) en
#else
#define SU_T(zh, en) zh
#endif

// ---- numbers -----------------------------------------------------------------------------------------------------
typedef int32_t fx;        // 16.16 fixed point
typedef uint16_t su_ang;   // 65536 is a whole turn. 0 is up the map (north), and it grows clockwise
#define FX(n) ((fx)((n) * 65536))          // for constants: FX(1.5) is worked out by the compiler
#define SU_DEG(d) ((su_ang)((d) * 65536LL / 360))
static inline fx su_fx(int n) { return (fx)((uint32_t)n << 16); }
static inline int su_int(fx v) { return v >> 16; }
static inline fx su_mul(fx a, fx b) { return (fx)(((int64_t)a * b) >> 16); }
static inline fx su_div(fx a, fx b) { return b ? (fx)((int64_t)a * 65536 / b) : 0; }
static inline int su_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int su_abs(int v) { return v < 0 ? -v : v; }
int su_sin14(su_ang a);                     // -16384..16384
static inline int su_cos14(su_ang a) { return su_sin14((su_ang)(a + 16384)); }
static inline fx su_ahead_x(su_ang a, fx d) { return (fx)(((int64_t)d * su_sin14(a)) >> 14); }    // the step of length d
static inline fx su_ahead_y(su_ang a, fx d) { return (fx)(-((int64_t)d * su_cos14(a)) >> 14); }   // toward heading a
su_ang su_toward(fx dx, fx dy);             // the heading that points along (dx, dy)
static inline int su_turn_to(su_ang from, su_ang to) { return (int16_t)(to - from); }             // shortest turn, signed
uint32_t su_sqrt(uint32_t v);
fx su_len(fx dx, fx dy);
void su_seed(uint32_t seed);
uint32_t su_rand(void);
int su_range(int lo, int hi);               // lo..hi, both included

// ---- input -------------------------------------------------------------------------------------------------------
// The three buttons share one analogue pin: only ONE can be read at a time, 40 ms after it goes down and 120 ms
// after it comes up. Never ask for two at once. The desktop keys behave the same way.
typedef enum { SU_UP, SU_DOWN, SU_OK, SU_KEYS } su_key;
typedef struct {
    bool down[SU_KEYS];      // held now
    bool hit[SU_KEYS];       // went down in this tick
    bool click[SU_KEYS];     // came up in this tick before half a second
    bool hold[SU_KEYS];      // has just been down for half a second
    uint16_t ticks[SU_KEYS]; // how long it has been down
    bool can_tilt;           // the motion sensor is there and answering. Never on Standard models
    uint8_t tilt;            // su_tilt
    int8_t tilt_x, tilt_y;   // -100..100: right and top of the screen lowered. 100 is about 30 degrees. 0 unless READY
} su_input;
// Call su_tilt_center when play starts or goes on. It learns the grip, which takes a quarter of a second of holding
// still: stop the game's clock while STEADY. When it turns OFF (no sensor, never still for 4 seconds, or no samples
// for half a second) pause and go on with the buttons; it stays OFF until su_tilt_center is called again.
typedef enum { SU_TILT_OFF, SU_TILT_STEADY, SU_TILT_READY } su_tilt;
bool su_tilt_center(void);   // false when there is nothing to measure with
void su_tilt_off(void);
// For title screens: something that leans and turns with the hand, on a spring. Start from { 0 } each time the screen opens.
// It learns the grip by itself and tries again when that fails; without a sensor it stays at rest.
typedef struct { bool begun; int wait, at[3], speed[3]; } su_sway;
void su_sway_tick(su_sway *s, const su_input *in);

// ---- the game ----------------------------------------------------------------------------------------------------
typedef struct {
    const char *id;                       // a-z 0-9, at most 12: names the saves
    const char *title;
    int idle_secs;                        // with no key for this long the screen goes off, until the player chooses; 0 never
    void (*start)(int scene);             // scene 0 is the game; others are for tests (--scene N)
    void (*tick)(const su_input *in);     // 60 times a second, whatever the frame rate
    void (*draw)(void);                   // 30 times a second
    // For --bench, and not called on the device:
    void (*autoplay)(bool key[SU_KEYS], int tilt[2]);   // the stand-in player's fingers for the next tick. The tilt
                                          // counts with --motion; more than 100 plays a sensor that does not answer
    bool (*done)(void);                   // the run is over
    void (*report)(void);                 // su_check() what has to be true
} su_game;
extern const su_game game;                // every game defines this
void su_check(const char *name, bool ok); // one PASS or FAIL line; a FAIL makes --bench exit with 1
uint32_t su_ticks(void);                  // since the start
int su_battery(void);                     // 0..100, or -1 when it is not known
void su_awake(void);                      // counts as a key press for idle_secs

// ---- the pack (tools/pack.js) ------------------------------------------------------------------------------------
typedef struct {
    uint32_t first;
    uint8_t headings, frames, paints, fps, flags, top, solid, solid_a, solid_b, light_radius, light_strength, light_z;
    uint16_t reach; uint8_t sway, no_shadow, pad[4];
} su_def;
typedef struct { int16_t x, y; uint8_t obj, paint, turn, alt; } su_thing;      // alt: px of the ground it stands on
typedef struct { int16_t x, y; su_ang heading; uint16_t id; } su_mark;
bool su_pack_open(const void *data, size_t size);       // the ports call this
const su_def *su_def_of(int obj);
void su_level_open(int level);
int su_level_w(void);                                   // in cells of 32 units
int su_level_h(void);
int su_cell(int cx, int cy);                            // the letter in the level file, 0 outside it
bool su_mark_find(int mark, int n, su_mark *out);       // the nth of a kind, in reading order
int su_thing_count(void);
const su_thing *su_thing_at(int i);
void su_thing_hide(int i, bool hidden);                 // picked up, broken ... until the level is opened again
bool su_thing_hidden(int i);
fx su_ground(fx x, fx y);                               // how high the ground is there, in units


// ---- camera and sky ----------------------------------------------------------------------------------------------
typedef struct {
    fx x, y;                 // the place in the world ...
    int ax, ay;              // ... and where on the UI grid it is shown (60, 92 at the start). The picture stays inside the map
    int shake;               // px, dies down by itself
    int clear;               // what stands in front of somebody at x, y turns see-through round them. 0 is off
} su_camera;
extern su_camera su_cam;     // set it in tick(): the ports draw the ground of the next picture early
bool su_project(fx x, fx y, int alt, int *sx, int *sy);  // to the UI grid; alt is above the ground. false when far outside
// How bright the world is where no lamp shines (0..15; 15 is the cheapest), and the colour of shade and of light, as 0xrrggbb.
void su_sky(int bright, uint32_t shade, uint32_t light);

// ---- drawing, in this order: su_world, su_draw ..., su_glow ..., then the UI -------------------------------------
typedef enum { SU_PLAIN = 0, SU_FLASH = 1, SU_GHOST = 2, SU_NO_SHADOW = 4, SU_STIFF = 8 } su_look;      // SU_STIFF: grass does not bend for it
void su_clear(int colour);                               // for screens without a world
void su_world(void);                                     // ground, grass, water, and what stands in the level
// An object at a place. A "live" one (art.json) lies on the slope under it; others need "headings".
void su_draw(int obj, int paint, fx x, fx y, fx alt, su_ang heading, int frame, int look);
// A live object in any pose: pitch lifts its nose, roll lowers its right side. They are added to nothing: start from su_lie.
typedef struct { fx x, y, alt; su_ang heading; int pitch, roll; } su_pose;      // alt is above the ground; angles as in su_ang
void su_lie(int obj, su_pose *p);                        // sets pitch and roll to the slope under it
void su_draw_pose(int obj, int paint, const su_pose *p, int frame, int look);
// Adds the lean and the turn to a pose, whatever way it faces: the side of the screen that is lowered goes down.
void su_sway_pose(const su_sway *s, su_pose *p);
int su_frame(int obj);                                   // the frame of its animation now, at the speed it was drawn for
void su_glow(fx x, fx y, int z, int radius, int strength);              // 0..240
void su_beam(fx x, fx y, su_ang heading, int length, int strength);     // a headlight
typedef struct { fx x, y, z, vx, vy, vz; int16_t life; uint8_t colour, size; int8_t pull; } su_bit;
void su_puff(fx x, fx y, int z, int n, int colour, fx speed, int life, int pull);   // n particles, z above the ground; pull is gravity
void su_rain(int amount);                                // 0..60 drops

// ---- UI ----------------------------------------------------------------------------------------------------------
// These colours are the same in every game and are never shaded. The engine blacks out the round corners (15 px):
// keep text 8 px from the edges.
enum { SU_BLACK = 240, SU_INK, SU_SLATE, SU_GREY, SU_SILVER, SU_WHITE, SU_GOLD, SU_ORANGE, SU_RED, SU_PINK, SU_LIME, SU_GREEN, SU_SKY, SU_BLUE, SU_PURPLE, SU_BROWN };
enum { SU_LINE = 14 };                                   // height of a line of su_text
void su_pixel(int x, int y, int colour);
void su_rect(int x, int y, int w, int h, int colour);
void su_dim(int x, int y, int w, int h);                 // darkens what is there
void su_panel(int x, int y, int w, int h);
void su_bar(int x, int y, int w, int h, int value, int full, int colour);
int su_text(int x, int y, int colour, const char *s);    // 12 px Chinese and Latin, UTF-8; returns the x after it
int su_text_w(const char *s);
void su_text_mid(int y, int colour, const char *s);
void su_label(int x, int y, int colour, const char *s);  // 12 px with a dark edge, to put over the world
int su_small(int x, int y, int colour, const char *s);   // 5 x 7, Latin only: numbers and units
int su_small_w(const char *s);
void su_arrow(int x, int y, int size, su_ang heading, int colour);
typedef struct { int at, count; } su_menu;
int su_menu_tick(su_menu *m, const su_input *in);        // the entry OK was pressed on, or -1
void su_menu_draw(const su_menu *m, int y, const char *const *entries);      // a row every 17, the one it is at in gold
void su_title(int y, int colour, int shade, const char *s);                  // the game's name, 24 px and in the middle
void su_window(int y, int h, const char *head);          // 104 wide; what is in it starts 26 below y
void su_strip(int y, int colour, const char *s);         // one line on a dark strip
void su_battery_draw(int x, int y);                      // 15 x 7; nothing when it is not known

// ---- settings ----------------------------------------------------------------------------------------------------
// What belongs to the player and not to the game: the engine keeps them, sets them before start(), and saves them when
// the page is left. Games only open the page. A change counts at once.
void su_volume(int percent);                             // 0..100; 70 at first
int su_volume_now(void);
void su_light(int percent);                              // the screen, 10..100; 80 at first
int su_light_now(void);
void su_idle(int secs);                                  // 0 never
int su_idle_now(void);
// The page: volume, brightness, when the screen goes off, up to two rows of the game's own, and back.
typedef struct { const char *name; const char *const *values; int count; int *value; } su_choice;
void su_settings_open(const su_choice *more, int n);     // `more` must stay where it is. NULL, 0 without any
bool su_settings_tick(const su_input *in);               // true when the player leaves; everything is saved then
void su_settings_draw(void);                             // over the world and su_dim

// ---- walls -------------------------------------------------------------------------------------------------------
typedef struct { bool hit; fx nx, ny; int thing; } su_bump;   // n points out of what was hit; thing is -1 for a cell
su_bump su_slide(fx *x, fx *y, int radius);              // pushes a circle out of walls and things
bool su_touch(fx ax, fx ay, fx bx, fx by, int reach);

// ---- sound -------------------------------------------------------------------------------------------------------
typedef enum { SU_SQUARE, SU_PULSE, SU_TRIANGLE, SU_SINE, SU_NOISE } su_wave;
typedef struct { uint8_t wave, volume; uint16_t from, to, ms, attack_ms, delay_ms; } su_sfx;   // Hz; volume 0..100
void su_play(const su_sfx *parts, int n);                // parts sound together, each after its delay
#define SU_PLAY(a) su_play((a), (int)(sizeof(a) / sizeof *(a)))
void su_hum(int wave, int hz, int volume);               // one steady sound, such as an engine. Volume 0 stops it
// Up to three tracks of notes: "t120 o4 l8 v60 w1 c d+ e4. r > c < b". t tempo, o octave, l length, v volume,
// w wave (0 square .. 4 noise), > < octave up and down, + # sharp, - flat, & ties to the next note. It loops.
void su_music(const char *a, const char *b, const char *c);
void su_render_audio(int16_t *out, int n);               // the ports call this, from one task

// ---- saves -------------------------------------------------------------------------------------------------------
// One block of at most 512 bytes. A damaged one, or one of another version, is not loaded.
bool su_save(int version, const void *data, size_t size);
bool su_load(int version, void *data, size_t size);

// ---- counters, for --bench ---------------------------------------------------------------------------------------
typedef struct { uint32_t pictures, pixels, voxels, blades, lamps, missing_letters; } su_counts;
extern su_counts su_count;                               // of the last picture; missing_letters adds up
