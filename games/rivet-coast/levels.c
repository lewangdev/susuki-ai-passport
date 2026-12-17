// What waits where in the eight levels, their names and their music.
#include "rivet.h"

const char *const stage_names[STAGES] = { SU_T("旧码头", "Old Docks"), SU_T("船坞", "Shipyard"), SU_T("峡谷索道", "Cable Canyon"), SU_T("铁路货场", "Rail Yard"), SU_T("雪山电站", "Snow Station"), SU_T("地下水道", "Waterways"), SU_T("齿轮工厂", "Gear Works"), SU_T("总熔炉", "Great Furnace") };
const char *const boss_names[STAGES] = { SU_T("抓斗吊机", "Grab Crane"), SU_T("铁船头", "Iron Prow"), SU_T("缆车蛛", "Cable Spider"), SU_T("煤烟猎犬", "Coal Hound"), SU_T("风暴线圈", "Storm Coil"), SU_T("水泵巨鳗", "Pump Eel"), SU_T("冲压巨匠", "Stamp Titan"), SU_T("总熔炉", "Great Furnace") };

// Strip n of the level's plan (0 is where one starts), and units north of its southern edge: rows of 32, the last row of
// the strip in levels/*.txt first.
#define AT(n, off) (uint16_t)((n) * 256 + (off) - 48)
static const spawn docks[] = {                                        // A A B C A B C B A C A Z
    { AT(1, 110), CRAB, 80, 1 }, { AT(1, 215), CRAB, 64, 2 },
    { AT(2, 60), ITEM, 100, 1 }, { AT(2, 215), CRAB, 90, 2 }, { AT(3, 40), TURRET, 108, 0 },
    { AT(3, 226), GUNNER, 80, 0 }, { AT(4, 80), CRAB, 80, 2 }, { AT(4, 200), GATE, 80, 0 }, { AT(4, 140), TURRET, 50, 0 },
    { AT(5, 30), ITEM, 56, CAN }, { AT(5, 90), ROLLER, 80, 0 }, { AT(5, 220), DRONE, 80, 0 }, { AT(6, 70), CRAB, 64, 3 }, { AT(6, 226), ITEM, 52, 0 },
    { AT(7, 60), GUNNER, 100, 1 }, { AT(7, 200), TURRET, 52, 0 }, { AT(8, 70), BEAMER, 80, 0 }, { AT(8, 200), GATE, 80, 0 },
    { AT(9, 60), CRAB, 80, 3 }, { AT(9, 226), DRONE, 80, 2 }, { AT(10, 60), ITEM, 80, SHIELD_BOX }, { AT(10, 120), GUNNER, 60, 0 }, { AT(10, 200), CRAB, 90, 2 }, { AT(11, 6), ITEM, 60, CAN },
};
static const spawn yard[] = {                                         // A B C A B D C B D A C Z
    { AT(0, 200), CRAB, 80, 2 }, { AT(1, 60), ROLLER, 64, 0 }, { AT(1, 110), ROLLER, 96, 0 }, { AT(1, 215), ITEM, 100, 0 },
    { AT(2, 70), BEAMER, 70, 1 }, { AT(2, 220), GUNNER, 80, 0 }, { AT(3, 60), CRAB, 80, 3 }, { AT(3, 140), TURRET, 112, 0 }, { AT(3, 200), GATE, 80, 0 },
    { AT(4, 60), DRONE, 80, 0 }, { AT(4, 200), ITEM, 60, 3 }, { AT(5, 40), ROLLER, 80, 0 }, { AT(5, 200), TURRET, 50, 0 }, { AT(6, 60), ITEM, 96, CAN }, { AT(6, 215), GUNNER, 60, 1 },
    { AT(7, 50), CRAB, 80, 2 }, { AT(7, 200), BEAMER, 80, 0 }, { AT(8, 30), ITEM, 100, CAN }, { AT(8, 60), DRONE, 80, 1 }, { AT(8, 190), ROLLER, 100, 0 }, { AT(8, 225), ROLLER, 60, 0 },
    { AT(9, 60), ITEM, 56, BOOTS }, { AT(9, 140), TURRET, 50, 0 }, { AT(9, 200), GATE, 80, 0 }, { AT(10, 60), CRAB, 80, 3 }, { AT(10, 220), ITEM, 100, CAN },
};
static const spawn canyon[] = {                                       // A B C A D B C D B A C Z
    { AT(0, 190), DRONE, 80, 0 }, { AT(1, 100), CRAB, 80, 2 }, { AT(1, 226), ITEM, 80, 1 }, { AT(2, 60), GUNNER, 80, 0 }, { AT(2, 200), CRAB, 80, 3 },
    { AT(3, 50), DRONE, 80, 1 }, { AT(3, 140), TURRET, 50, 0 }, { AT(3, 200), GATE, 80, 0 }, { AT(4, 40), ITEM, 110, CAN }, { AT(4, 180), BEAMER, 80, 0 },
    { AT(5, 110), CRAB, 80, 3 }, { AT(5, 225), DRONE, 80, 0 }, { AT(6, 40), ITEM, 110, 4 }, { AT(6, 200), TURRET, 110, 0 }, { AT(7, 30), ROLLER, 110, 0 }, { AT(7, 180), DRONE, 80, 2 }, { AT(7, 215), GUNNER, 70, 0 },
    { AT(8, 110), ITEM, 80, CAN }, { AT(9, 40), CRAB, 80, 3 }, { AT(9, 140), TURRET, 112, 0 }, { AT(9, 200), GATE, 80, 0 }, { AT(10, 50), DRONE, 80, 1 }, { AT(10, 200), ITEM, 60, SHIELD_BOX }, { AT(10, 226), CRAB, 80, 2 },
};
static const spawn rail[] = {                                         // A B C A B D B C D A B C Z
    { AT(0, 180), CRAB, 80, 3 }, { AT(1, 40), ITEM, 60, 2 }, { AT(1, 100), GUNNER, 96, 0 }, { AT(2, 60), ROLLER, 70, 0 }, { AT(2, 200), TURRET, 108, 0 },
    { AT(3, 40), CRAB, 80, 3 }, { AT(3, 140), TURRET, 50, 0 }, { AT(3, 200), GATE, 80, 0 }, { AT(4, 60), DRONE, 80, 0 }, { AT(4, 220), ITEM, 100, CAN },
    { AT(5, 40), GUNNER, 60, 1 }, { AT(6, 60), ITEM, 60, 0 }, { AT(6, 120), CRAB, 80, 3 }, { AT(6, 226), BEAMER, 80, 0 }, { AT(7, 60), ROLLER, 60, 0 }, { AT(7, 100), ROLLER, 100, 0 }, { AT(7, 200), DRONE, 80, 1 },
    { AT(8, 40), TURRET, 108, 0 }, { AT(8, 180), ITEM, 56, CAN }, { AT(9, 60), GUNNER, 80, 0 }, { AT(9, 140), TURRET, 112, 0 }, { AT(9, 200), GATE, 80, 0 }, { AT(10, 60), CRAB, 80, 3 }, { AT(10, 220), DRONE, 80, 2 }, { AT(11, 60), ITEM, 80, 3 }, { AT(11, 200), GUNNER, 60, 0 }, { AT(11, 226), ITEM, 108, CAN },
};
static const spawn snow[] = {                                         // A B C A B D C B A D C B Z
    { AT(0, 180), GUNNER, 80, 0 }, { AT(1, 40), CRAB, 80, 2 }, { AT(1, 140), ITEM, 80, 4 }, { AT(2, 30), DRONE, 80, 0 }, { AT(2, 170), TURRET, 108, 0 }, { AT(2, 220), CRAB, 80, 2 },
    { AT(3, 60), BEAMER, 80, 0 }, { AT(3, 140), TURRET, 50, 0 }, { AT(3, 200), GATE, 80, 0 }, { AT(4, 40), CRAB, 80, 3 }, { AT(4, 130), ITEM, 60, CAN }, { AT(5, 120), GUNNER, 100, 1 }, { AT(6, 30), DRONE, 80, 1 }, { AT(6, 180), ROLLER, 80, 0 },
    { AT(7, 40), ITEM, 100, 1 }, { AT(7, 140), CRAB, 80, 2 }, { AT(8, 50), GUNNER, 60, 0 }, { AT(8, 140), TURRET, 112, 0 }, { AT(8, 200), GATE, 80, 0 }, { AT(9, 130), DRONE, 80, 0 }, { AT(9, 210), ITEM, 60, CAN }, { AT(10, 40), BEAMER, 80, 0 }, { AT(10, 190), CRAB, 80, 3 }, { AT(11, 130), ITEM, 80, SHIELD_BOX }, { AT(11, 226), ITEM, 80, CAN },
};
static const spawn tunnel[] = {                                       // A B C A D B C D B A D C Z
    { AT(0, 180), CRAB, 80, 3 }, { AT(1, 80), ROLLER, 80, 0 }, { AT(1, 210), ITEM, 60, 3 }, { AT(2, 40), GUNNER, 80, 0 }, { AT(2, 130), DRONE, 80, 0 }, { AT(3, 50), CRAB, 80, 3 }, { AT(3, 140), TURRET, 112, 0 }, { AT(3, 200), GATE, 80, 0 },
    { AT(4, 110), ITEM, 100, CAN }, { AT(5, 90), GUNNER, 60, 1 }, { AT(5, 215), BEAMER, 80, 0 }, { AT(6, 120), CRAB, 80, 3 }, { AT(6, 210), ITEM, 100, 2 }, { AT(7, 20), DRONE, 80, 1 }, { AT(7, 110), TURRET, 56, 0 }, { AT(8, 70), ROLLER, 60, 0 }, { AT(8, 100), ROLLER, 100, 0 },
    { AT(9, 40), ITEM, 80, CAN }, { AT(9, 100), GUNNER, 80, 0 }, { AT(9, 130), TURRET, 50, 0 }, { AT(9, 200), GATE, 80, 0 }, { AT(10, 110), CRAB, 80, 3 }, { AT(11, 30), DRONE, 80, 0 }, { AT(11, 130), ITEM, 100, SHIELD_BOX }, { AT(11, 215), BEAMER, 80, 0 },
};
static const spawn gear[] = {                                         // A B C A D B C D B A C D Z
    { AT(0, 200), GUNNER, 80, 0 }, { AT(1, 80), ITEM, 80, 0 }, { AT(1, 200), CRAB, 80, 3 }, { AT(2, 90), TURRET, 108, 0 }, { AT(2, 210), ROLLER, 80, 0 }, { AT(3, 50), DRONE, 80, 0 }, { AT(3, 166), TURRET, 50, 0 }, { AT(3, 224), GATE, 80, 0 },
    { AT(4, 110), ITEM, 100, CAN }, { AT(4, 225), GUNNER, 64, 1 }, { AT(5, 90), CRAB, 80, 3 }, { AT(5, 210), BEAMER, 80, 0 }, { AT(6, 70), ITEM, 60, 1 }, { AT(6, 200), DRONE, 80, 1 }, { AT(7, 20), ROLLER, 90, 0 }, { AT(7, 110), TURRET, 108, 0 }, { AT(8, 90), GUNNER, 80, 0 }, { AT(8, 210), CRAB, 80, 3 },
    { AT(9, 50), ITEM, 110, CAN }, { AT(9, 166), TURRET, 112, 0 }, { AT(9, 224), GATE, 80, 0 }, { AT(10, 80), DRONE, 80, 0 }, { AT(10, 205), GUNNER, 60, 0 }, { AT(11, 30), ITEM, 80, SHIELD_BOX }, { AT(11, 110), CRAB, 80, 3 }, { AT(11, 225), ITEM, 60, 4 },
};
static const spawn melt[] = {                                         // A B C D A B C D B C A D C Z
    { AT(0, 160), CRAB, 80, 3 }, { AT(1, 90), GUNNER, 80, 0 }, { AT(1, 210), ITEM, 100, 1 }, { AT(2, 110), TURRET, 50, 0 }, { AT(2, 230), DRONE, 80, 1 }, { AT(3, 90), BEAMER, 80, 0 }, { AT(3, 210), ITEM, 60, CAN },
    { AT(4, 50), GUNNER, 64, 1 }, { AT(4, 166), TURRET, 112, 0 }, { AT(4, 226), GATE, 80, 0 }, { AT(5, 90), CRAB, 80, 3 }, { AT(5, 210), ROLLER, 80, 0 }, { AT(6, 110), ITEM, 60, 2 }, { AT(6, 225), DRONE, 80, 0 }, { AT(7, 90), GUNNER, 100, 0 }, { AT(7, 220), CRAB, 80, 3 }, { AT(8, 90), ITEM, 80, CAN }, { AT(8, 210), TURRET, 108, 0 },
    { AT(9, 110), BEAMER, 64, 0 }, { AT(10, 40), DRONE, 80, 2 }, { AT(10, 166), TURRET, 50, 0 }, { AT(10, 226), GATE, 80, 0 }, { AT(11, 90), ITEM, 60, 4 }, { AT(11, 215), GUNNER, 80, 0 }, { AT(12, 30), ITEM, 100, SHIELD_BOX }, { AT(12, 110), CRAB, 64, 3 }, { AT(12, 230), ITEM, 56, CAN },
};
const spawn *const scripts[STAGES] = { docks, yard, canyon, rail, snow, tunnel, gear, melt };
#define N(a) (uint8_t)(sizeof(a) / sizeof *(a))
const uint8_t script_len[STAGES] = { N(docks), N(yard), N(canyon), N(rail), N(snow), N(tunnel), N(gear), N(melt) };

// ---- music --------------------------------------------------------------------------------------------------------
void song_stop(void) { su_music(NULL, NULL, NULL); }
void song_title(void) {                                               // a slow light over the sea
    su_music("t84 l8 v26 w1 o4 d4 f a > c4 < a4 g4 f g a2 b-4 a g f4 e4 d4 e f e2 d4 f a > d4 c4 < b-4 > c < b- a2 g4 f e f4 g4 d1",
             "t84 l8 v30 w2 o2 d a > d < a d a > d < a d a > d < a d a > d < a < b- > f b- f < b- > f b- f < a > e a e < a > e a e d a > d < a d a > d < a < b- > f b- f < b- > f b- f < g > d g d < g > d g d d a > d < a d a > d < a", NULL);
}
void song_stage(int which) {
    switch (which) {
    case 0: case 3:                                                   // a hornpipe with oil on its boots
        su_music("t138 l8 v24 w1 o4 d d16 e16 f a g f e c d4 a4 > d4 < a4 b-  a g b- a g f e f g a f e2 d d16 e16 f a > c < b- a g a4 > d4 f4 e d c < b- a g f e c e d4 a4 d2",
                 "t138 l8 v38 w2 o2 d > d < d > d < c > c < c > c < d > d < d > d < d > d < d > d < g > g < g > g < f > f < f > f < b- > b- < b- > b- < a > a < a > a < d > d < d > d < f > f < f > f < d > d < d > d < b- > b- < b- > b- < f > f < c > c < a > a < a > a < d > d < d > d < d > d < d a",
                 "t138 l16 v13 w4 o3 c r o6 c r o4 g r o6 c c o3 c r o6 c r o4 g r o6 c r"); break;
    case 1: case 6:                                                   // hammers, in fives and threes
        su_music("t132 l8 v24 w1 o4 e r e g r e b4 a g f+ r e2 e r e g r b > d4 c < b a r b2 > e r e d r < b g4 a b > c r < a f+ d+ e g f+ d+ r e2 e r e r b r e r",
                 "t132 l8 v40 w2 o2 e e > e < e e > e < e b d d > d < d e e > e < e e e > e < e g g > g < g a a > a < a b b > b < b > c c > c < c < g g > g < g a a > a < a b b > b < b e e > e < e e b e r e e > e < e b b e r",
                 "t132 l16 v13 w4 o3 c r r o6 c o4 e r o6 c r o3 c r o3 c r o4 e r o6 c c"); break;
    case 2: case 4:                                                   // high and wide
        su_music("t126 l8 v23 w1 o4 a4. > e d c < b4 > c4. < b a4 g4 e2 r4 f4 > c < b a g a2 > e4. g f e d4 c4. < b a4 b4 f4 g a g4 e4 a1",
                 "t126 l8 v34 w2 o2 a > e a e < a > e a e < g > d g d < e b > e < b < f > c f c < g > d g d < a > e a e < a > e a e < f > c f c < g > d g d < a > e a e < e b > e < b f > c f c < g > d g d < e b > e < b e b > e < b",
                 "t126 l16 v11 w4 o3 c r o6 c c o6 c r o6 c r o4 f r o6 c c o6 c r o3 c r"); break;
    case 5:                                                           // drops in the dark
        su_music("t108 l8 v22 w1 o4 c r e- r g r f+ r e- d c r < b4 r4 > c r e- r a- r g r f e- d r e-4 r4 g r > c r < b- r a- r g f e- r d4 r4 e- d c < b > c r d e- c2 r2",
                 "t108 l8 v40 w2 o2 c r c g r c e- r c r c g r < g b r > c r c g r c e- r < a- r a- > e- r < g b r > e- r e- b- r e- g r < b- r b- > f r < g b r > c r c g r < g b r > c r c g c r r r",
                 "t108 l16 v10 w4 o6 c r r r o3 e r r r o6 c r c r o4 c r r r"); break;
    default:                                                          // everything burns
        su_music("t144 l8 v24 w1 o4 d d r d f d g+ a d d r d > c < b- a f d d r d f d g+ a b- a g f e c+ e g > d d r d c < b- a b- > c c r c < b- a g a b- g e c+ d e f g a4 > c+4 d2",
                 "t144 l8 v42 w2 o2 d d > d < d d d > d < d d d > d < d b- b- > b- < b- d d > d < d d d > d < d g g > g < g a a > a < a b- b- > b- < b- g g > g < g a a > a < a f f > f < f g g > g < g b- b- > b- < b- a a > a < a d a d r",
                 "t144 l16 v14 w4 o3 c r o6 c c o4 g r o6 c r o3 c o3 c o6 c r o4 g r o4 g r");
    }
}
void song_boss(int which) {
    if (which == STAGES - 1) su_music("t160 l8 v25 w1 o4 d e- d r a g+ a r d e- d r > c < b a g+ d f a > d c < b- a g f g a- f e f g e > d e- d c < b- a b- g a b- > c < a g+ a b > d c+ e d c+ < a g+ a r",
                 "t160 l8 v44 w2 o2 d d > d < d d d > d < d d d > d < d e- e- > e- < e- d d > d < d g g > g < g a- a- > a- < a- a a > a < a b- b- > b- < b- g g > g < g f f > f < f e e > e < e a a > a < a a a > a < a",
                 "t160 l16 v15 w4 o3 c r o6 c r o4 g r o3 c c o3 c r o6 c r o4 g r o4 g g");
    else su_music("t150 l8 v24 w1 o4 a a r > c < b a g+ b a a r > e d c < b g+ > f f e d c < b > c d e c < a g+ a4 r4 a a r > c < b a g+ b > c d e- e f e- d c < b > d f g+ a f e d c < b a g+ a4 r4",
                 "t150 l8 v42 w2 o1 a a > a < a a a > a < a a a > a < a > e e > e < e < f f > f < f g g > g < g a a > a < a a a > a < a a a > a < a a a > a < a > c c > c < c f f > f < f < b b > b < b > d d > d < d e e > e < e < a a > a < a",
                 "t150 l16 v14 w4 o3 c r o6 c r o4 g r o6 c c o3 c r o3 c r o4 g r o6 c r");
}
void song_end(void) {                                                  // the lamp is lit again
    su_music("t100 l8 v26 w1 o4 d4 f+ a > d4 < a4 b4 a g a2 g4 b > d e4 d4 c+4 < b > c+ d2 < b4 > d < b a4 f+4 g4 f+ e f+2 e4 f+ g a4 c+4 d1",
             "t100 l8 v32 w2 o2 d a > d f+ < d a > d f+ < g > d g b < d a > d < a g > d g b < g > d g b < a > e a > c+ < < d a > d < a g > d g d < d a > d < a e b > e < b d a > d < a a > e a e < a > e a e < d a > d < a d4 r4", NULL);
}
