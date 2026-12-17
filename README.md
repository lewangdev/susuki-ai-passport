<p align="center"><img src="docs/logo.svg" alt="Susuki" width="420"></p>

<p align="center">English | <a href="README.zh-CN.md">简体中文</a></p>

# Susuki for AI Passport

An example repository for making 3D-looking pixel games on the **FoloToy AI Passport**: an engine, a minimal template and two finished games. Art, levels and gameplay are all code and text files. There is no editor, so it suits working with a coding agent. The same game code runs on your computer and on the device, so most problems show up without flashing anything.

## Say one sentence, get a game

Open this repository in Claude Code or Codex and say:

> I want a racing game

It asks you a few questions, one at a time, each with a recommended answer. Then it makes the whole game, tests it, and gives you pictures and firmware. You do not need to write code. The [tutorial](docs/tutorial.md) (in Chinese) tells you more, including how to do it by hand.

![Six screens of Night Post](docs/night-post-en.png)

*Night Post, rendered on a computer by the game code in this repository.*

## Quick start

You need Node and a C compiler. The window for playing works only on macOS. The other commands should also work on Linux, but nobody has tried that yet.

```sh
SU_LANG=en ./susuki run night-post   # play in a window: up, down, Return for OK; T tilts with the mouse
./susuki new moon-garden             # a new game from the template
./susuki bench moon-garden           # no window: a stand-in player plays it and prints PASS or FAIL
./susuki firmware moon-garden        # build the firmware, needs ESP-IDF 5.5.3
```

Games are built in Chinese by default. Put `SU_LANG=en` before a command for the English version: `SU_LANG=en ./susuki firmware night-post` writes to `build/night-post-en/` and leaves the Chinese build alone.

## What the engine gives you

- **A solid world made of 2D pixels.** The camera looks down at a fixed 40 degrees, and the picture is 240 × 320. Vehicles and characters are stacks of slices, put together again for every picture by heading, pitch, roll and height, with shading and highlights that follow the shape.
- **Ground with hills.** Slopes, roads, paving and water are drawn at pack time together with sun and shadow. A car lifts its nose on a slope and leaves the ground over a crest, while its shadow stays below.
- **Plants that move.** Gusts of wind cross the grass, cars press it flat, and the trees sway in the same wind.
- **No sorting.** Every pixel has a height, and the higher one hides the lower one. Trees in front of the player turn see-through.
- **Light.** Street lamps, headlights and the colours of the day, blended with ordered dithering.
- **Levels as text.** A letter is a piece of ground, a digit is its height. Kerbs, lane lines and grass appear by themselves.
- **Pixel letters.** Latin and Chinese. Only the Chinese characters a game uses are packed, and a missing one stops the build.
- **Two languages, one source.** Text is written as `SU_T("开始", "Start")` and the language is chosen when building. The settings page follows.
- **Steering by tilt.** The gyroscope makes it quick, the accelerometer keeps it from drifting, and it learns how you hold the device. The Standard model has no sensor and uses the buttons.
- **Three buttons.** The desktop copies the device: only one button is read at a time, with the same delays.
- **Sound.** Eight voices for effects, three music tracks and one steady tone. A tune is a line of text.
- **One look.** Title, menus, windows and a settings page are ready to use. The settings page has volume, brightness and screen-off time, applies changes at once and saves them separately. Games can add their own options.
- **A title that follows your hand.** On Motion models the hero on the title leans and turns with the device. On Standard it turns slowly by itself.
- **And more.** Collisions, particles, checked saves, and a screen that turns off by itself.

## Examples

| Game | What it is |
| --- | --- |
| [template](games/template/game.c) | The smallest whole game, about 70 lines. Find four stone lanterns in a meadow at dusk, with the buttons or by tilting |
| [night-post](games/night-post/game.c) | Night Post. Deliver six letters by van between afternoon and midnight, with hills, traffic, a best result, settings and tilt steering |
| [maple-lantern](games/maple-lantern/game.c) | Maple Lantern. A small RPG of a minute or two: talk to the elder, fight bandits, light stone lamps and duel the Shadow Chief. A coding agent made it by following the one-sentence steps |
| [rivet-coast](games/rivet-coast/game.c) | Rivet Coast. A run-and-gun in eight levels: jump gaps, lie under beams, repair wrecked turrets so that they fight for you, and beat eight big machines. About 11 minutes from end to end |

![Maple Lantern: the title, the village, a fight, a lamp, the duel and dawn](docs/maple-lantern-en.png)

![Rivet Coast: the title and five of its boss fights](docs/rivet-coast-en.png)

In Night Post the van drives by itself. Motion models steer by tilt from the start: hold still for a moment, then tilt left or right. The small marker at the bottom shows how far the wheel is turned. To use the buttons, change Steer to Keys in Settings: UP turns left and DOWN turns right, as seen from the van. Either way, hold OK to brake, and keep holding once the van has stopped to pause. Settings opens from the title and from the pause menu. Hold OK to leave it.

![The title held flat, tilted right, left and forward, and the settings page](docs/title-tilt-en.png)

## Read more

The documents in `docs/` are in Chinese. The API and the notes for coding agents are in English.

- [docs/tutorial.md](docs/tutorial.md): a game from one sentence, or by hand from a new folder to the device
- [make-game](.agents/skills/make-game/SKILL.md): how the agent asks and builds. Change it to suit yourself
- [susuki.h](engine/include/susuki.h): the whole API, with comments
- [docs/pseudo-3d.md](docs/pseudo-3d.md): how 2D pixels come to look 3D, and what went wrong on the way
- [docs/art.md](docs/art.md): art, ground and levels
- [docs/device.md](docs/device.md): firmware, memory, speed and flashing
- [AGENTS.md](AGENTS.md): notes for coding agents

## Not there yet

- **Below 30 pictures a second in heavy traffic.** On one Motion model, Night Post runs at 28 to 30 while driving and at about 26 with four or five cars in view. The numbers are in [docs/pseudo-3d.md](docs/pseudo-3d.md). Colours, the feel of the buttons, volume and tilt direction still need a person to check them one by one.
- The camera cannot turn. A level is at most 40 × 48 cells, and the 5 MB limit for the art pack usually comes first: ground of 28 × 30 cells takes about 2.3 MB.
- Upright only. There is no interface for the network or for recording.

## Origins and licences

This project grew out of [Susuki](https://github.com/Baylel-Games/susuki) and keeps its slice art, art export tools and 5 × 7 font. Codex drew the vehicles, houses and plants of Night Post anew in the manner of the original, and the runtime was written again for the AI Passport. The old desktop engine (Rust, WebGPU) is in commit [c791459](https://github.com/lewangdev/susuki-ai-passport/tree/c791459). The code is under the [MIT](LICENSE) licence.

The board support code comes from [FoloToy/ai-passport](https://github.com/FoloToy/ai-passport), also [MIT](port/passport/components/bsp/LICENSE). The Chinese font is [Fusion Pixel](https://github.com/TakWolf/fusion-pixel-font), under [OFL 1.1](fonts/OFL.txt).
