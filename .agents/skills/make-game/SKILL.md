---
name: make-game
description: Makes a whole AI Passport game from one sentence, such as "I want a racing game" or "做一个 RPG". Asks a few questions, one at a time, then designs, builds and tests it. Use whenever somebody wants a new game in this repository.
---

# From one sentence to a game

The person has an idea, not a specification, and may never have written code. Your part is to find out what they would
enjoy, decide everything technical yourself, and hand over a game that has been played to the end. Speak their language,
without names of files or functions.

## 1. Get ready, silently

Read `AGENTS.md`, `engine/include/susuki.h` and [genres.md](genres.md), and run `./susuki art`. Then you only offer what can be made.

## 2. Ask

**One question at a time. Wait for the answer, then choose the next one by it.** Usually three to five, never more than six.

- Each question has two to four short choices that lead to clearly different games. Your recommendation comes first, with
  the reason in a few words. The person may also answer something else. Use your tool for asking questions if you have one.
- Say with the first question that "都按你推荐的来" (or its equal) ends the questions at any time.
- Skip what the sentence already answers, what you can look up, and what they cannot judge: size of the map, frame rate, files.
- When an answer does not fit the device, say so in one line and offer the nearest thing that does.
- When answers contradict each other, or one is vague enough to mean two different games, ask about that next.

What has to be known at the end, most important first. Ask about what is still open:

1. **What you do, and when you have won.** Everything else hangs on this.
2. **Who you are and where.** From the catalogue: its cars, people, houses, trees and gates. Something new can be drawn, but takes longer: say so.
3. **The one thing that makes it theirs.** A rival, a storm, a twist at the end. Offer ideas that fit the answers so far.
4. **How hard, how long.** A run of one to three minutes suits the device.
5. **Tilting or buttons**, only where it matters. Tilting needs a Motion model; buttons always have to work too.

A wish for a known game by name ("like Mario Kart") is a wish for its kind. Make an original one: own name, characters, tracks and looks.

Then give it back in at most six lines: name, what you do, how it ends, controls, look, the special thing. Ask once whether
to make it. **After a yes do not ask again until it is finished.** Decide what comes up, and mention it at the end.

## 3. Make it

Write the answers and your decisions into `games/NAME/DESIGN.md`: a later change, perhaps by another agent, starts there.

1. `./susuki new NAME`. Start from the template, and take from the finished games what the kind of game needs (genres.md says what).
2. The smallest thing that can be won and lost, with `autoplay`, `done` and `report` from the beginning. Bench it.
3. The level: slopes, a landmark in sight from the start, nothing flat and empty. Look at `./susuki sheet NAME`. What no
   catalogue has, draw: copy the `art/*.html` page nearest to it into the game and export it. `docs/art.md` says how; no browser is needed.
4. The special thing, then sound, light and particles: every action should be seen and heard.
5. The frame all games share: title with the hero that follows the hand, settings, pause, a result with the best score
   saved, and a hint on the screen for every button during the first seconds.

After each step run the bench and **open the picture**. The stand-in leaves the title at once: `--shot out/title.png --at 5`. Ask of it: can I see at once who I am, where to go, and what is
dangerous? Does it look solid? Is any text cut off or over something? A window or a strip holds **eight** Chinese letters a line, or about 16 English ones.

## 4. It is finished when

- `./susuki bench NAME` passes with seeds 1 to 5, and with `--motion` as well if it can be tilted. **Seeds that end at the
  same tick check nothing**: put `su_range` into what enemies and rivals do and into how fast the stand-in reacts.
- `report` checks that it can be won, and a scene of its own checks that it can be lost. The stand-in player uses the same buttons as a person:
  never make it pass by giving it something a player has not got, or by weakening a check.
- Its other scenes (lost, tilted, settings, a sensor that fails) are in `games/NAME/tests.txt`, as in Night Post, so that
  `./susuki test` runs them.
- You have looked at pictures of the title, the beginning, the middle, the special thing, winning, losing and the settings.
- A first run by somebody who does not know it yet has a fair chance: the stand-in player wins with time or health to spare.
- All text is `SU_T("中文", "English")`, and you have looked at the same pictures built with `SU_LANG=en`.
- `./susuki test` passes, and `./susuki firmware NAME` builds. Without ESP-IDF say so, and do not call the firmware done.

When something cannot be reached, say what and why. Do not leave it out of the report.

## 5. Hand it over

Short, in their words: what it is, how to play it (one line for each button), two to four pictures side by side
(`tools/contact.js`), what you decided for them, and what only a person can judge: whether it is fun, how tilting feels,
how it sounds. Then offer, and wait for a yes before any of them:

- play it now in a window (`./susuki run NAME`, macOS);
- put it on the device (read `docs/device.md` first: it replaces what is there);
- commit it.

Expect wishes such as "faster" or "more enemies". Change it, bench it, look at it, and bring `DESIGN.md` up to date.
