# What each kind of game needs here

The frame that everything has to fit: a camera that looks down at a slant and never turns, an upright screen of 240 x 320,
three buttons of which one counts at a time, runs of one to three minutes, no network. OK can mean a short press and a long one.

| They say | What works | Steering and OK | Start from |
| --- | --- | --- | --- |
| Racing, driving | A closed road, rivals, laps against the clock | Drives by itself. UP left, DOWN right or tilt; OK brakes, or a boost | Night Post: `drive`, `ride`, `drive_on`, `streets.c` |
| RPG, adventure | One village and its surroundings, three or four people to talk to, one task in three steps, a few fights, one boss | Walks by itself and turns. OK does what is at hand: talk, strike, open, else stand still or go on | Maple Lantern: people who talk, fights, a chest, lamps to light, a boss, the way to the next goal |
| Action, fighting | An arena, waves, one blow that can be timed | As above, OK strikes | Maple Lantern: `valley.c` from `strike_lands` to `foe_tick` |
| Collecting, exploring | Things to find, with a limit of time or light | As above | Template |
| Delivery, rescue | A target, an arrow to it, more time for each | As racing | Night Post |
| Shooting, flying | Shoots by itself, seen from above; OK is the big shot | UP and DOWN or tilt move it across | Template, `su_draw_pose` with a height |
| Puzzle, board | One board that fits the screen, without a world | UP and DOWN choose, OK takes | `su_clear`, menus; nothing about levels |

Does not fit, with what to offer instead: two players at one device (take turns), long typed text (choices), a view
from behind or from inside the car (this camera, and say that it never turns), an open world (one dense place),
the sixty attacks of a fighting game (one button and good timing).

## What carries over to every kind

- **Know where to go.** A target off the screen needs an arrow: Night Post's `hud`.
- **Enemies announce a blow** about 30 ticks before it lands, with `SU_FLASH` or a step back. A hit gives half a second without another.
- **A person who speaks** gets `su_window` or a dark strip with at most two lines of eight letters. The world waits meanwhile.
- **Harder by degrees.** The first 20 seconds teach one thing with no danger near.
- **Everything answers**: a sound, a puff, `su_cam.shake`, `SU_FLASH`.
- **Animated people** are several objects, one for each thing they do: `swordsman-idle`, `-run`, `-slash`, `-hurt`, `-die`
  and the same for `bandit`. All have to be `"live": true` and `"size": 2`. A blow plays once when you count the frames
  from its start yourself; `su_frame` is for things that go on.
- **OK with several meanings.** Act when it goes down (`hit`), and let `click` stop or start walking only if nothing was at
  hand at that moment, or one press counts twice. Always show on the screen what OK does now.
- **A thing with two states** (a chest, a lamp, a gate) is two objects in one cell: `"objects": [{ ... }, { ... }]` in the
  legend. Hide one with `su_thing_hide`. Give the second `"shadow": false`. What is hidden neither blocks nor shines.
- **The edge of a wood.** A tree blocks only its trunk, and people walk between two of them. Enter the same tree a second
  time with `"solid": 15` for rows that have to be closed.
- **Moving things do not collide by themselves.** `su_slide` knows walls and what stands in the level; `su_touch` is for the rest.
- **Rivals and wanderers** follow marks in the level: `su_mark_find`, `su_toward`, `su_turn_to` with a limit for each tick.
- **The way to a goal** past woods and water: count the cells from the goal once for each goal, then go downhill. Maple
  Lantern's `survey_walls`, `survey` and `valley_way` do it, for the arrow on the screen and for the stand-in alike.
- **Running and shooting forward** (Rivet Coast): long levels are strips in a plan (`docs/art.md`). `foes.c` has shots, beams, marked falls and pick-ups, `boss.c` eight bosses from one list of acts, `pilot.c` a stand-in that dodges.
- **Already drawn** for Maple Lantern and free to use: `folk` (three villagers), `chest`, `beacon`, `thorns`, `chief-*`.
- **Cost.** Each live thing on the screen takes time, big ones more. Up to five cars or eight people at once. Ground is most of
  the 5 MB: 14 x 20 cells are plenty for a village.
