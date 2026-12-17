#pragma once
#include "pack.h"
#include "susuki.h"

// back: ticks left of rolling back from a bump. h, rise: height above the sea and how fast it changes, so that the van can
// leave the ground. pitch, roll and their speeds: the body on its springs.
typedef struct { fx x, y, speed, h, rise; su_ang heading; int back, pitch, roll, dip, sway; } van_t;
extern van_t van;
extern int van_target_x, van_target_y;

void traffic_start(void);
void traffic_tick(void);
void traffic_draw(int dark);                      // dark: 0..15, how bright their lamps are
bool traffic_push(fx *x, fx *y, int radius);     // keeps a circle out of the other cars
void drive_for_me(bool key[SU_KEYS]);            // --bench
