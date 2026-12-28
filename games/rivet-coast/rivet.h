// What the files of Rivet Coast share. run.c: the keeper, the way and its traps. foes.c: machines, shots, things to pick up.
// boss.c: the eight bosses. levels.c: what waits where. pilot.c: the stand-in player. game.c: the pages.
#pragma once
#include "pack.h"
#include "susuki.h"

enum { STAGES = 8, SHOTS = 28, SHELLS = 22, FOES = 16, ITEMS = 5, SWEEPS = 4, DROPS = 8, BLASTS = 6, TRAPS = 72, HEARTS = 3, LIVES = 3 };
enum { LEFT = 40, RIGHT = 120, MIDDLE = 80, LINE = 94 };            // LINE: how far south of the boss the keeper stands
enum { TALL = 22, FLAT = 8 };                                       // units: standing, lying down
#define TURNED SU_DEG(160)                                            // machines and bosses turn off the camera, so two sides show
typedef enum { RIVETS, RAPID, SPREAD, PIERCE, BLAST, SEEKER } arm;   // what the gun shoots. The toolbox with paint n holds n + 1
typedef enum { NOBODY, CRAB, GUNNER, DRONE, ROLLER, TURRET, BEAMER, GATE, MINE, CART, ITEM } kind;
enum { SHIELD_BOX = 5, BOOTS, CAN };                                 // ITEM: 0..4 are weapons
typedef struct { uint16_t at; uint8_t kind, x, arg; } spawn;         // at: units north of where the level starts

typedef struct {
    fx x, y, z, vx, vz;                  // z is absolute, as high as the land under it or higher
    int hearts, lives, safe, stun, shield, quick, cool, level;        // safe: ticks nothing can hurt. level: of the weapon, 1 or 2
    arm gun;
    bool air, prone, dying, fell; int dive, dead;                     // dive: OK has been down for so long in this jump
    int run;                             // ticks, for the legs
    bool stopped;                        // a gate, or a boss, is in the way
} keeper_t;
typedef struct { fx x, y, z, vx, vy; int hp, t, flash, arg; uint8_t kind, state; su_ang heading; } foe;      // TURRET: state 0 works, 1 is a wreck, 2 is ours
typedef struct { fx x, y, vx, vy; int16_t life; uint8_t arm, power, hit, ours; } shot;
typedef struct { fx x, y, z, vx, vy; int16_t life; uint8_t paint; } shell;
typedef struct { fx y, vy; bool on, high; } sweep;                    // from side to side of the way: high ones are to lie under, low ones to jump over
typedef struct { fx x, y; int16_t t, warn, stay; uint8_t radius, obj, what; } drop;      // what falls on a place that is marked first
typedef struct { fx x, y; int t; uint8_t big; } blast;
typedef struct { int16_t x, y; uint8_t what; int16_t t; } trap;       // JET, STAMP or TRAM, from the level's marks
enum { QUIET, READY, BLOWS };
typedef struct { int id, hp, full, t, act, step, beat, hits, dead, rage; fx x, y, aim; bool here, open, down; } boss_t;

extern keeper_t me; extern foe foes[FOES]; extern shot shots[SHOTS]; extern shell shells[SHELLS]; extern sweep sweeps[SWEEPS]; extern drop drops[DROPS];
extern trap traps[TRAPS]; extern int trap_count; extern boss_t boss;
extern int stage, score, stage_ticks, hurts, lost_lives, repaired, wrecked; extern fx start_y;
extern const char *tip; extern int tip_left;
typedef enum { GOING, CLEARED, BEATEN } state; extern state how;

// run.c
void run_open(int which);                // a level from its start, with three lives
void run_tick(const su_input *in, int steer);       // steer -100..100
void run_draw(void);
void run_sky(void);
void (hurt)(void);
#ifdef RC_LOG                              // SU_CFLAGS=-DRC_LOG ./susuki bench rivet-coast says what every hit came from
void hurt_at(const char *file, int line);
#define hurt() hurt_at(__FILE_NAME__, __LINE__)
#endif
void tell(const char *what, int ticks);
bool pit_at(fx x, fx y);
int push_at(fx x, fx y);                 // -1, 0, 1: a current or a belt
int trap_phase(const trap *t);
static inline int gone(void) { return su_int(start_y - me.y); }       // units on the way
static inline int low(fx x, fx y) { return su_ground(x, y); }
// foes.c
void foes_open(void); void foes_tick(void); void foes_draw(void);
foe *foe_add(kind k, fx x, fx y, int arg);
void shoot(fx x, fx y, fx vx, fx vy, int paint);
void shoot_at(fx x, fx y, fx speed, int off, int paint);       // toward the keeper, `off` degrees beside him
void sweep_add(fx y, fx speed, bool high);
void drop_add(fx x, fx y, int radius, int warn, int obj, int what);
void fire(void);                        // the keeper's gun
void boom(fx x, fx y, int big);
void damage(foe *f, int power);
bool gate_shut(fx *y);
// boss.c
void boss_open(void); void boss_tick(void); void boss_draw(void);
bool boss_hit(fx x, fx y, int power);   // a shot is at x, y. True when it struck
int boss_lane(void);                    // where it is about to charge, or 0
// levels.c
extern const spawn *const scripts[STAGES]; extern const uint8_t script_len[STAGES]; extern const char *const stage_names[STAGES], *const boss_names[STAGES];
void song_stage(int which); void song_boss(int which); void song_title(void); void song_end(void); void song_stop(void);
// pilot.c
void pilot(bool key[SU_KEYS]);

#define SFX(name, ...) static const su_sfx name[] = { __VA_ARGS__ }
