#pragma once
#include "pack.h"
#include "susuki.h"

// What a body is doing. `t` counts ticks from the start of it, so a blow plays once.
typedef enum { IDLE, RUN, SLASH, HURT, DIE } doing;
typedef struct { fx x, y, kx, ky; su_ang heading; uint8_t mode; int t, hp, safe; } body;       // kx, ky: thrown back. safe: ticks in which nothing hurts
typedef struct { body b; fx hx, hy; su_ang facing; bool chief, awake; int cool, glint, raise, stroll; } foe;  // hx, hy: where it lives. glint: white for a moment.
                                                                                               // raise: ticks the blade is up before it falls, never quite the same. stroll: until it thinks again
typedef struct { fx x, y; int cold, fire, left; bool lit, court; } beacon;                     // left: ticks a fire in the court still burns

enum { HEARTS = 6, CHIEF_HP = 9, FOES = 8, BEACONS = 6, LAMPS = 3 };
typedef enum { ASK, EMBER, LIGHT, CLIMB, DUEL, DAWN } step;                                    // the task, in order
typedef enum { WALK, STRIKE, TALK, OPEN, KINDLE } deed;                                        // what OK does now; the screen says it

extern body hero;
extern foe foes[FOES];
extern int foe_count, lamps_lit, kills, parries, hearts_lost, revived;
extern step quest;
extern bool walking, fallen, dawn;       // fallen: the last heart is gone. dawn: the Chief is, and the sun is up
extern const char *note; extern int note_left;                                                 // one line at the top
extern const char *says[3];                                                                    // who, and two lines; says[0] is NULL when nobody talks

void valley_open(void);
void valley_rise(void);                                        // on again, from the last lamp
void valley_court(void);                                       // for --scene: straight to the Chief
void valley_tick(const su_input *in, int steer);               // steer: -100 (left) .. 100
void valley_draw(void);
deed valley_deed(void);
foe *valley_chief(void);
bool chief_in_light(void);
bool valley_goal(fx *x, fx *y);                                // what the task is about. false when there is nothing
bool valley_way(fx *x, fx *y);                                 // the next place to walk to on the way there, round woods and water
