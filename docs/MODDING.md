# Making plugins for Street Rats

This guide explains how to add your own **cars, tracks, difficulty levels and rival names** to Street Rats. You don't
need to know how to code. A plugin is a folder of plain text files, and the game reads it when it starts.

The guide is written so a person can follow it, and also so you can give the whole file to an AI assistant (ChatGPT,
Claude, Gemini, or any other) and say "make me a plugin for this game". See [Asking an AI to make a plugin](#asking-an-ai-to-make-a-plugin).

Contents:

1. [Quick start](#quick-start)
2. [Where plugins go](#where-plugins-go)
3. [How a plugin folder looks](#how-a-plugin-folder-looks)
4. [The file format](#the-file-format)
5. [plugin.txt: about your plugin](#plugintxt-about-your-plugin)
6. [[car]: a new car](#car-a-new-car)
7. [[track]: a new track](#track-a-new-track)
8. [[difficulty]: a new difficulty level](#difficulty-a-new-difficulty-level)
9. [[rivals]: new rival names](#rivals-new-rival-names)
10. [Testing your plugin](#testing-your-plugin)
11. [Turning plugins on and off in the game](#turning-plugins-on-and-off-in-the-game)
12. [Rules](#rules)
13. [Asking an AI to make a plugin](#asking-an-ai-to-make-a-plugin)
14. [Reference tables](#reference-tables)
15. [What plugins can't do yet](#what-plugins-cant-do-yet)
16. [For developers: how the loader works](#for-developers-how-the-loader-works)

---

## Quick start

1. Find the `plugins` folder next to the game (see [Where plugins go](#where-plugins-go)). Make it if it isn't there.
2. Copy the example plugin `plugins/example-night-pack` and rename the copy, for example to `my-first-pack`.
3. Open `my-first-pack/plugin.txt` in any text editor (Notepad, TextEdit, VS Code) and change the name and the car.
   Every car, track and level needs a name that isn't already in the game.
4. Start the game. Your car is at the end of the car list, and your track at the end of the track list. New difficulty
   levels are at the end of the **Difficulty** row in **Race setup**.
5. If something doesn't show up, open **Options → Plugins** in the game. It says what was skipped and why.

---

## Where plugins go

The game looks in these folders when it starts, and loads every plugin folder inside them:

| Where | Folder |
|---|---|
| Linux and Windows | `plugins/` next to the game's program file |
| Linux | `~/.local/share/street-rats/plugins/` (the same folder as your settings) |
| Android | the app's own data folder, in `plugins/` (you need a file manager that can reach app data, or a PC with `adb`) |
| Any computer, for testing | any folder you name with `--plugins FOLDER` |

The **Options → Plugins** screen lists the folders the game looked in on your device.

If two folders have a plugin with the same folder name, only the first one is loaded.

---

## How a plugin folder looks

```
plugins/
  my-first-pack/          <- one folder per plugin. The folder name is the plugin's id.
    plugin.txt            <- required: who made it, plus any [car], [track], ... sections
    cars.txt              <- optional: more sections (any name ending in .txt)
    tracks.txt            <- optional
    readme.txt            <- optional: notes for people. The game never reads readme.txt.
```

- `plugin.txt` must exist, or the folder is skipped.
- Every other `.txt` file in the folder is read too, in alphabetical order, except `readme.txt`.
  You can put everything in `plugin.txt`, or split it into files. Both work the same.
- Use lowercase letters, digits and `-` for the folder name, like `rally-pack-2`.

---

## The file format

The files are plain text. Each line is one of these:

```
# A line starting with # is a comment. The game ignores it.

[car]                  <- a section: everything below it, up to the next [section], describes one car
name = NIGHT OWL       <- a setting: key = value
top_speed = 31         # comments can also go at the end of a line
```

Details:

- Spaces around `=` don't matter. Keys are not case sensitive. Names are turned into CAPITALS.
- Each `[car]`, `[track]` or `[difficulty]` section makes **one** thing. Repeat the section to make more.
- Any setting you leave out keeps a sensible default (for cars, the stats of the `base` car).
- Numbers outside the allowed range are clamped to the nearest allowed value, and a warning is shown.
- Unknown keys are ignored, with a warning. Unknown sections are skipped, with an error.
- A section with a real problem (no name, a name already used, a track that doesn't close) is skipped completely.
  The rest of the plugin still loads, and **the game never crashes because of a plugin**.
- Use plain text (UTF-8). Stick to English letters, digits and simple punctuation in names. The game's font may not
  have other characters.

---

## plugin.txt: about your plugin

Start `plugin.txt` with a `[plugin]` section:

```
[plugin]
name = Night Pack
author = Your Name
version = 1.0
description = One car, one track, one difficulty level and new rival names.
game_version = 0.3
```

| Key | What it is | Limit |
|---|---|---|
| `name` | What the Plugins screen shows. Defaults to the folder name. | 32 characters |
| `author` | Who made it. | 32 characters |
| `version` | Your plugin's version, any text like `1.0` or `2.1b`. | 12 characters |
| `description` | One or two sentences. | 200 characters |
| `game_version` | The Street Rats version you made it for. For people only; the game doesn't check it yet. | |

---

## [car]: a new car

A plugin car is drawn with one of the game's existing 3D models. You choose the model, the stats, the engine and the
engine sound. The easiest way to start is `base`: copy every stat from a built-in car, then change only what you want.

```
[car]
name = NIGHT OWL
blurb = Quiet coupe tuned for dark roads. Loves a long slide.
base = HACHI           # start from HACHI's stats
model = KITSUNE        # but use the KITSUNE body
top_speed = 31
accel = 16
drift_grip = 1.9
engine = ROTARY
voice = KITSUNE        # sound like the KITSUNE
```

| Key | What it does | Allowed | Notes |
|---|---|---|---|
| `name` | The car's name | 1 to 16 characters | **Required.** Must not match any car already in the game. |
| `blurb` | The one line under the name on the car screen | up to 60 characters | |
| `base` | A built-in car to copy all stats from | a built-in car name | Defaults to RAT ROD. |
| `model` | The 3D body | a model name or a built-in car name | See [Models](#models). |
| `accel` | Acceleration | 8 to 30 | Built-in cars: 12.5 (MOCHI) to 23 (HALO X). |
| `top_speed` | Top speed | 18 to 45 | Built-in cars: 25.5 to 37.5. Above about 38 the car is faster than anything in the game. |
| `grip` | Sideways grip: how fast it can take a bend | 5 to 15 | Built-in cars: 8 to 13. |
| `drift_grip` | Grip while sliding. **Lower means longer, easier drifts.** | 1.2 to 3.5 | Built-in cars: 1.7 to 3.0. |
| `handling` | How quickly it turns in | 1.8 to 3.2 | Built-in cars: 2.25 to 2.75. |
| `brakes` | Braking power | 24 to 45 | Built-in cars: 31 to 38. |
| `weight` | Mass in tonnes. Heavier cars push lighter ones around. | 0.4 to 2.5 | ALLEY CAT (a bike) is 0.5. |
| `nitro` | How strong the nitro boost is | 0.5 to 1.6 | Most cars: 1.0. |
| `drive` | Which wheels are driven | `RWD`, `AWD`, `FWD` | AWD grips best on snow; RWD slides most. |
| `engine` | The gearbox and torque curve | see [Engines](#engines) | Changes how the car pulls through the gears. |
| `voice` | Which built-in car's engine sound to use | a built-in car name | Defaults to the `base` car. |
| `class_family` | The family label on the car screen | up to 8 characters, like `JDM` or `EURO` | |

The car screen works out the **Performance Index** and class (D to X) from the stats, so you don't set them yourself.

**Balancing tips:**

- Cars feel fair when they trade one strength for a weakness: fast but slippery, grippy but slow, quick off the line but
  a low top speed.
- `top_speed` and `accel` matter most for lap times. A car with both near the top of the range will win every race.
- Rivals pick cars close to your car's Performance Index, so a very strong plugin car also brings stronger rivals.

---

## [track]: a new track

A track is a loop of square road tiles. You describe it as a walk: one letter per tile, saying which way the road goes
next.

- `N` = north (up the map), `E` = east (right), `S` = south (down), `W` = west (left).
- Where the letter changes, the road turns a corner. Where it stays the same, the road is straight.
- The walk must come back to where it started, and must never cross itself or step on the same square twice.
- The **first and last letters must be the same**, because the start line sits on a straight at the start of the walk.
- 16 to 120 tiles. The built-in tracks have 32 to 40.

```
[track]
name = LANTERN LOOP
blurb = A long night loop with a tight chicane.
conditions = NIGHT - DRY
theme = CITY
moves = NNNNEEEEENEESSSSSSSWWWWWSWWNNN
grip = 0.95
traffic = 1
scenery_seed = 77
```

| Key | What it does | Allowed | Notes |
|---|---|---|---|
| `name` | The track's name | 1 to 20 characters | **Required.** Must not match a track already in the game. |
| `blurb` | The line on the track screen | up to 70 characters | |
| `conditions` | The small label, like `NIGHT - DRY` | up to 24 characters | Defaults to the theme name. |
| `theme` | Sky, light, fog, scenery and ground | `DUSK`, `CITY`, `TOUGE`, `DESERT`, `SNOW` | See [Themes](#themes). |
| `moves` | The road, one letter per tile | N, E, S, W; 16 to 120 letters | **Required.** Spaces and commas are ignored, so you can group letters. |
| `grip` | Road grip | 0.6 to 1.1 | 1.0 is dry tarmac. WHITEOUT (snow) is 0.72. |
| `traffic` | How busy the roads are | 0 quiet, 1 normal, 2 busy | Adds to the player's traffic density setting. |
| `scenery_seed` | Shuffles the scenery | 0 to 1000000 | Try a few numbers until you like the look. |

### Checking a track on paper

Count the letters: the number of `N` must equal the number of `S`, and the number of `E` must equal the number of `W`.
If they don't, the loop can't close. Then draw it on squared paper, one square per letter, to check it doesn't cross
itself.

This one is a simple rectangle, 6 tiles tall and 5 wide (22 tiles):

```
moves = NNNNNN EEEEE SSSSSS WWWWW
```

But the first and last letters differ here (N and W), so the game would refuse it. Move one N from the start to the
end and it's valid:

```
moves = NNNNN EEEEE SSSSSS WWWWW N
```

A U-turn (`NS`, `EW` and so on) is not allowed: the road can't turn straight back on itself.

---

## [difficulty]: a new difficulty level

A difficulty level changes how hard races are, on top of the player's own settings (rival skill, traffic density,
cops on or off). Plugin levels appear after the five built-in ones in the **Difficulty** row of Race setup. Any key you
leave out keeps the value of STREET LEGAL, the normal level.

```
[difficulty]
name = NIGHT SHIFT
description = Busy roads, slow cops, rivals a touch sharper than normal.
color_r = 140
color_g = 120
color_b = 255
rival_skill = 0.06
extra_traffic = 3
traffic_gives_way = 0.3
police_heat = 0.7
chase_speed = 26
bust_time = 3.5
escape_time = 4
leaders_wait = 1
```

| Key | What it does | Allowed | Built-in levels, easiest to hardest |
|---|---|---|---|
| `name` | The level's name | 1 to 20 characters | **Required.** |
| `description` | The help line in Race setup | up to 90 characters | |
| `color_r`, `color_g`, `color_b` | The level's colour (red, green, blue) | 0 to 255 each | |
| `rival_skill` | Added to the rivals' skill (0 to 1 scale) | -0.5 to 0.5 | -0.25, 0, 0.12, 0.25, 0.32 |
| `extra_traffic` | More (or fewer, if negative) civilian cars | -6 to 10 | -2, 0, 2, 4, 5 |
| `traffic_gives_way` | How hard traffic pulls over and slows when you close in | 0 to 1 | 1, 0, 0, 0, 0 |
| `police_heat` | How fast a chase gets hotter (more cops) | 0.2 to 3 | 0.6, 1, 1.25, 1.5, 1.8 |
| `chase_speed` | Pass a patrol car faster than this and the chase starts | 10 to 45 | 30, 24, 22, 20, 18 |
| `bust_time` | Seconds stopped next to a cop before you're busted | 0.5 to 10 | 4.5, 3, 2.5, 2, 1.4 |
| `escape_time` | Seconds out of sight to escape a chase | 1 to 15 | 3, 4.5, 5, 5.5, 6.5 |
| `leaders_wait` | 1: rivals out in front ease off so you can catch up. 0: they never wait. | 0 or 1 | 1, 1, 1, 1, 0 |

A game can have up to 16 difficulty levels in total.

---

## [rivals]: new rival names

Replaces the names of the AI racers. Give at least 5, separated by commas, each up to 10 characters.

```
[rivals]
names = MOTH, EMBER, GHOST, LYNX, VOLT, ORBIT
```

If several plugins set rival names, the last one loaded wins (plugins load in alphabetical order of folder name).

---

## Testing your plugin

### In the game

Open **Options → Plugins**. Each plugin shows ON, OFF or BROKEN, and how many of its sections were skipped. Select one
to see what it added, and the first problem found.

### From a terminal (Linux, or Windows with the command prompt)

Check a plugin without starting the game window:

```
./street_rats --check-plugins --plugins plugins
```

It prints every plugin with what it added, then every `ERROR` (a section that was skipped) and `warning` (a value that
was clamped or a key that was ignored). The exit code is 0 when there are no errors and 1 when there are, so a script
or an AI can tell whether the plugin is clean.

Example output:

```
plugin folders: plugins/
[on]  Night Pack (example-night-pack) v1.0 by Street Rats: 1 cars, 1 tracks, 1 difficulty levels, 6 rival names
totals: 16 cars, 6 tracks, 6 difficulty levels
```

Then let the test bot race your car on your track. Plugin cars and tracks are numbered after the built-in ones: the
built-in cars are 0 to 14, so the first plugin car is 15. The built-in tracks are 0 to 4, so the first plugin track is
5. The built-in difficulty levels are 1 to 5 here, so the first plugin level is 6.

```
./street_rats --autotest 150 --plugins plugins --car 15 --track 5 --diff 6
```

`autotest result: PASS` means the bot finished a race without driving through walls, getting stuck or producing
impossible lap times. A `FAIL` on your own track usually means a corner the AI can't get around, or a loop that is too
short. Try a different shape.

---

## Turning plugins on and off in the game

In **Options → Plugins**, select a plugin and press Enter (or tap it) to switch it ON or OFF. **The change takes effect
the next time you start the game.** The game remembers which plugins are off in `plugins_off.txt`, next to your
settings.

If you remove a plugin whose car or track you had selected, the game goes back to a built-in one.

---

## Rules

- **Names must be original.** Don't use real car makers' or models' names (no Toyota, Ferrari, Supra and so on), or
  names of places, people, brands or other games. Street Rats' own cars all have made-up names, and plugins should too.
- Don't copy track layouts from real circuits or other games tile for tile. Make your own.
- Plugins are text only. They can't run code, so they can't harm anyone's computer. Even so, only install plugins from
  people you trust.
- If you share a plugin, include a `readme.txt` saying what it adds and who made it.

---

## Asking an AI to make a plugin

Give the AI **this whole file** (attach it or paste it in), then copy and change this prompt:

> You are making a plugin for the game Street Rats. The attached MODDING.md is the complete guide to the plugin format.
> Follow it exactly: use only the sections and keys it lists, keep every number inside the allowed ranges, and give
> every car, track and level an original name that is not a real brand.
>
> I want: **[describe what you want, for example "a pack of three rally cars that are great on snow, and one icy
> mountain track with lots of hairpins"]**.
>
> Give me the full contents of plugin.txt (and any other .txt files) as plain text that I can copy into a folder called
> **[folder-name]** inside the game's plugins folder. For every track, check the moves before you answer: count that
> the N and S letters are equal, the E and W letters are equal, the first and last letters are the same, there are no
> U-turns, and the walk never visits the same square twice. Show the counts.

After the AI answers:

1. Make the folder, save the files, and start the game (or run `--check-plugins`).
2. If something was skipped, copy the error line back to the AI and ask it to fix that part.

AI assistants are bad at checking tracks in their head, so always let the game's checker have the last word.

---

## Reference tables

### Models

The `model` key takes one of these names. You can also give a built-in car's name to use that car's body.

| Model | Body |
|---|---|
| `RED`, `GREEN`, `YELLOW`, `PURPLE` | The four classic street trucks (RAT ROD, BANDIT, HORNET, PHANTOM) |
| `BIKE` | The motorbike (ALLEY CAT) |
| `MOCHI` | Tiny kei box car |
| `HACHI` | 80s coupe |
| `TAIYO` | Long grand tourer |
| `KITSUNE` | Rotary sports car with pop-up lights |
| `KAZE` | Four-wheel-drive super coupe |
| `RONIN` | Rally sedan |
| `STURM` | Rear-engined sports car |
| `STURM_RS` | The same with a big wing |
| `OBSIDIAN` | V12 wedge hypercar |
| `HALO` | Electric hypercar |
| `SEDAN`, `VAN`, `TAXI`, `PICKUP` | The traffic cars |

### Engines

| Engine | Feel |
|---|---|
| `V8` | Big shove low down, few gears |
| `I4` | Small four: needs revs, light |
| `I4T` | Turbo four: lag, then a kick |
| `I6T` | Turbo six: huge top end |
| `ROTARY` | Screams to high revs, smooth |
| `FLAT6` | Sharp, quick shifts |
| `V12` | Smooth and strong everywhere |
| `EV` | Electric: hardest pull from a standstill, one gear |
| `BIKE` | Motorbike gearbox: very quick shifts |

### Themes

| Theme | Look | Built-in track |
|---|---|---|
| `DUSK` | Forest at sundown | DUSK CIRCUIT |
| `CITY` | Neon city at night, street lamps | HARBOUR LIGHTS |
| `TOUGE` | Mountain forest at night | MIDNIGHT PASS |
| `DESERT` | Desert at sunset | SUNSET MESA |
| `SNOW` | Packed snow and pines | WHITEOUT |

### Built-in cars (for `base`, `model` and `voice`)

RAT ROD, BANDIT, HORNET, PHANTOM, ALLEY CAT, MOCHI, HACHI, TAIYO, KITSUNE, KAZE R, RONIN, STURM 9, STURM RS,
OBSIDIAN, HALO X.

---

## What plugins can't do yet

- New 3D models, paint jobs, sounds, music or scenery. Cars use the game's bodies and engine sounds.
- New rules or game modes (plugins have no scripting).
- Plugin difficulty levels don't change the score.
- The test bot and the bench don't load your normal plugin folders; name them with `--plugins` so test results stay
  comparable.

These may come later. Ideas are welcome.

---

## For developers: how the loader works

- `src/plugins.cpp` reads the folders at start-up, before the settings are loaded, so a saved plugin car or track stays
  selected. It appends to `CARS` (`car.cpp`), `TRACKS` (`track.cpp`), `DIFFS` and `RIVAL_NAMES` (`game.cpp`), which
  are vectors with the built-in entries first (`BUILTIN_CARS`, `BUILTIN_TRACKS`, `BUILTIN_DIFFS`).
- Text from plugins lives in a `std::deque<std::string>`, because the tables hold `const char *`.
- Each section goes through a small `Reader` that clamps numbers, checks words against lists, and records unused keys.
  A failed section is never half added.
- Plugin cars borrow an engine voice through `CarSpec::voice` (`voiceOf` in `audio.cpp`).
- Limits: 64 cars, `MAX_TRACKS` (64) tracks, because the records keep a fixed-size array per track, and 16 difficulty
  levels.
- `--check-plugins` prints the report and exits; `--plugins DIR` adds a folder (and is the only source in tests).
- Records are kept by track number, so removing a plugin track can shift the record of a later plugin track.
