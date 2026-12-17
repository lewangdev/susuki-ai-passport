# Susuki for AI Passport, for coding agents

A pixel-art game engine in C11 for the FoloToy AI Passport: ESP32-C3 at 160 MHz, no FPU, no PSRAM, 240 x 320 screen,
three buttons. Art, levels and games are text files: there is no editor. The same engine and game code runs on the
desktop, so every run can be checked without a device and without a window. The old desktop engine (Rust, WebGPU) is
in commit c791459.

## Commands

Run from the repository root. The desktop needs a C compiler and Node; firmware needs ESP-IDF 5.5.3.

```
./susuki new NAME                          # copy games/template to games/NAME
./susuki bench NAME                        # the stand-in player plays: PASS or FAIL lines, exit code 1 on a FAIL
./susuki bench NAME --scene N --seed N     # another scene or another run of luck
./susuki art [WORD]                        # every ready-made object a game can use, also those of other games
./susuki test                              # the engine's tests with sanitizers, and every game's bench
./susuki firmware NAME                     # build/NAME/FoloToy-AI-Passport-full.bin
./susuki perf NAME                         # what a picture costs, in an emulated ESP32-C3. Run nothing else meanwhile
./susuki run NAME                          # opens a window on the user's screen: only when they want to play
```

`SU_LANG=en` before any of these makes the English version, in `build/NAME-en/`. `SU_DEMO=1 ./susuki firmware NAME`
builds one that plays itself, in `build/NAME/demo/`: it shows on the serial port what real pictures cost.
`./susuki flash NAME PORT` replaces what is on a device. Ask first, every time.

## When somebody asks for a game in a sentence

"I want a racing game", "做一个 RPG": read `.agents/skills/make-game/SKILL.md` and follow it. It asks a few questions, one at
a time, and then makes the whole game without further ones. Do not start coding before that, and do not send the person
to the tutorial.

## See, hear and test a change

```
./susuki bench NAME --shot out/a.png --at 600          # the picture at tick 600 (60 ticks a second)
./susuki bench NAME --shots out 300                    # one every 300 ticks, then:
node tools/contact.js out/contact.png out/0*.png       # side by side
node tools/view.js out/v.png games/NAME/assets ID      # one object at eight headings, lit; --zoom 2, --night
./susuki bench NAME --ticks 900 --video out/run.mp4    # with sound (needs ffmpeg); --wav for the sound alone
./susuki bench NAME --motion                           # a Motion model: the stand-in player may tilt
./susuki bench NAME --record out/keys.txt              # the keys it pressed; play them, or your own, with --keys
./susuki sheet NAME                                    # build/NAME/: sheet.png has every object, map-LEVEL.png the ground
```

The same flags give the same run, down to the hash it prints. Write to `out/`, which git ignores, and open the
picture: a change that compiles can still look wrong.

## Where things are

| Path | What |
| --- | --- |
| `.agents/skills/make-game/` | From one sentence to a finished game: the questions, the steps, what each kind of game needs |
| `docs/tutorial.md` | From a new game to the device, step by step |
| `engine/include/susuki.h` | The whole API, with comments. Read this first |
| `engine/src/` | The engine. No ESP-IDF, no floating point, no allocation. It knows no game |
| `games/template/` | The smallest whole game, about 70 lines: start here |
| `games/night-post/` | A finished game: title, settings, saves, traffic, sound, tilt |
| `games/maple-lantern/` | A finished small RPG: people who talk, fights, a boss, finding the way. Made from one sentence |
| `games/rivet-coast/` | A finished run-and-gun: eight levels made of repeated strips, eight bosses, weapons |
| `games/NAME/art.json`, `*.txt` | What a game is made of, and its levels. `docs/art.md` |
| `port/host/` | Desktop: `--bench`, pictures, video, the macOS window |
| `port/passport/` | Device: ESP-IDF project and the board support package. `docs/device.md` |
| `assets/`, `art/` | Slice sheets, and the pages they are drawn in. Do not edit `assets/` by hand |
| `tools/pack.js` | Turns a game's art into `build/NAME/pack.bin` and `pack.h`. `stack.js` draws objects, `land.js` the ground |

Before changing how anything is drawn, read `docs/pseudo-3d.md`: what makes the picture look solid, what went wrong
before, and what a device really measured. The emulator's count does not predict the frame rate.

## Make a game

1. `./susuki new NAME`, then edit `games/NAME/`. `id` in `game.c` names its saves: keep it unique and at most 12 letters.
2. Write `autoplay`, `done` and `report` early. They let the game play itself and say whether it works.
3. `tick` changes things, `draw` only draws. Draw in this order: `su_world`, `su_draw`, `su_glow` and `su_beam`, UI.

## Rules and traps

- **One button at a time.** They share an analogue pin: two at once cannot be read. A press counts after 40 ms, a
  release after 120 ms. The desktop does the same, so a game that works there works on the device.
- Upright, UP is above DOWN. For left and right use UP as left and DOWN as right, and say so on the screen.
- Use `fx` and `su_ang`, never `float`: on this chip every float operation is a function call.
- Time things in ticks, never in pictures.
- The picture is 240 x 320. The camera looks down at 40 degrees and never turns: things turn under it. One world unit is
  2 px. The UI has its own grid of 120 x 160: ten Chinese characters a line at most, eight in a window or a strip. Keep text 8 px from the edge.
- Only letters found in the game's `.c` and `.h` files are packed. Text made another way needs its letters in the code.
- Text is `SU_T("中文", "English")`, one source for both languages. English is wider: about 16 letters in a window or a
  strip, 14 in the second line of a dialogue. Look at pictures of both, and use `SU_EN` where the layout has to differ.
- Set `su_cam` in `tick`, never in `draw`: the device draws the ground of the next picture while the last one is sent.
- What moves must be `"live": true` in `art.json`. `su_draw` lays it on the slope; `su_draw_pose` takes any pitch, roll and
  height. Show depth with it: lean into bends, dip when braking, leave the ground at a crest.
- Nothing gets a depth bonus. Particles and objects have the height they really have, or they shine through walls.
- Turn houses 15 to 20 degrees off the grid, so two sides show. Give levels `heights`; flat land looks flat.
- Tall things hide what is behind them. `su_cam.clear` makes whatever stands before the player see-through.
- Glowing colours (`emissive` in the art) and UI colours are never shaded. At most 32 glowing colours in a game.
- Code that runs for every pixel is marked `SU_HOT`, which keeps it in RAM and never inlined. Inlined into a caller in
  flash it would fight the art for the 16 KB cache. After a change, `nm` must show it at `0x4038...`, not `0x42...`.
- The device port fuses gyroscope and accelerometer samples through `su_feel`; games only read `tilt_x` and `tilt_y`.
- Tilt exists only on Motion models. A game must be playable without it. Call `su_tilt_center` when play starts or goes
  on, stop the clock while `tilt` is `SU_TILT_STEADY`, and pause and go on with the buttons when it turns `SU_TILT_OFF`.
- Volume, brightness and when the screen goes off belong to the player. Open the engine's page (`su_settings_open`, then
  `su_settings_tick` and `su_settings_draw`); the engine saves them apart from the game's save. Do not set them in a game.
- Games share one look: `su_title`, `su_menu_draw`, `su_window`, `su_strip`. On the title the hero stands between the name
  and the menu and follows the hand: `su_sway_tick` in `tick`, `su_sway_pose` in `draw`. Night Post shows how.
- No LVGL. The engine owns the panel, so it also blacks out the round corners.
- `su_save` writes flash and stops the picture for a moment: save at the end of a run, not in the middle.
- The pack may be 5.5 MB. Ground is the biggest part: a smaller level first, or one made of strips (`docs/art.md`), then fewer `paints` and `turns`. Look at the list `./susuki sheet` prints.
- Do not change `port/passport/components/bsp` for a game. It comes from FoloToy/ai-passport, without LVGL.
- `tools/` is Node without packages.

## Before you finish

Run `./susuki test`, build the firmware, and look at pictures of what changed. After a change to drawing also run
`./susuki perf`. A build is not a test on the device: say separately what was built, what was tested on the desktop,
and what nobody has seen on the device. How a game feels and sounds needs a person.
