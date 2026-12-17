#pragma once
#include "pack.h"
#include "susuki.h"

typedef struct { fx x, y, speed; su_ang heading; int back; } van_t;      // back: ticks left of rolling back from a bump
extern van_t van;
extern int van_target_x, van_target_y;

void traffic_start(void);
void traffic_tick(void);
void traffic_draw(void);
bool traffic_push(fx *x, fx *y, int radius);     // keeps a circle out of the other cars
void drive_for_me(bool key[SU_KEYS]);            // --bench
