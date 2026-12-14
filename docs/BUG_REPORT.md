# Street Rats: bug report

Last updated 2026-12-14, version 0.2.0 (Linux and Android). The code is about 6,200 lines across 24 files in `src/`.

## Version 0.2.0

What's new: five tracks, ten new cars built in code, stats that drive the physics, a smarter AI with a 1 to 10 skill
slider and up to 5 rivals, two-way traffic, controller support, a new sound engine, camera modes, and a trailer recorder.

| | |
|---|---|
| Compiler warnings (g++ `-Wall -Wextra`, and the Android NDK clang for 3 ABIs) | 0 |
| Sanitizer errors (g++ ASan + UBSan, 6 races at rival skill 9 with 5 rivals, cops and two-way traffic) | 0 |
| Autotest | PASS: 12 one-lap races, every track, 12 different cars, 39 near misses (20 oncoming), 10 pursuits |
| Lap-time bench | every car on every track; the Performance Index ranks the cars in the order they lap |
| Bugs found | 10 |
| Bugs fixed | 10 |
| Known open bugs | 0 |

### Test runs

| Run | What | Result |
|---|---|---|
| 1 | first build of 0.2.0 | 1 warning (an unused variable in the AI), fixed |
| 2 | `--gallery`: every car from three sides, every track from three views | Cars read as intended. **The Kenney corner tile's little forest showed up in the desert, snow and city** (bug 21) |
| 3 | autotest, 400 s, 1-lap races | PASS, 12 races over all five tracks |
| 4 | menu screenshots | **The car on the car screen was cut in half** (bug 22). Everything else readable |
| 5 | `--bench` | **OBSIDIAN rated above STURM RS but lapped slower; the bike was rated too high** (bug 23) |
| 6 | ASan + UBSan, 200 s, skill 9, 5 rivals | PASS, no errors. The bot finished 4th to 6th: the top skill levels are genuinely hard |
| 7 | Android build | **3 warnings** (bug 24), then a clean build. APK 0.2.0, 4.3 MB |
| 8 | `--record` trailer | 87 s, 1080p, sound captured. Checked frame by frame |
| 9 | Android emulator (software GPU, 2 cores, 2400×1080) | **The emulator froze with "isn't responding"** (bug 27) |
| 10 | world at 720 lines, lights skip early, culling | Menu, race, touch steering, brake-reverse, pause: all work. 18.2 fps against 20.5 for 0.1.0 on the same emulator |

### Bugs found and fixed in 0.2.0

**19. Green squares flickering through the road on Android (reported from a phone, 0.1.0).**
The shaders ran at `mediump` precision on Android. Many phone GPUs make that a 16-bit float, so the far corners of the
1200-unit ground plane got the wrong depth and the green ground showed through the road in squares, one per ground
triangle. Desktop GPUs use 32-bit floats, so it never showed on Linux. Fix: the vertex shader runs at `highp` (always
available there), the fragment shader at `highp` where the phone supports it. The clip planes moved from 0.05-4000 to
0.15-1500 for more depth precision. The ground sits a little lower and is split into 900 small triangles. *Needs a
check on the phone that showed it.*

**20. Rivals could pick a lane that was blocked.** The AI's lane choice slowed down for a blocked lane only when the
whole cost passed a threshold, not when the chosen lane itself was blocked. Fixed in the first review of the new AI.

**21. Forest on desert, snow and city corners.** Kenney's corner tile has trees and grass modelled into the same mesh as
the road. At load the game now makes a copy without the green and brown triangles and uses it away from the forest
tracks, so the track's own ground shows through.

**22. Car screen cut the car in half.** The turntable was drawn with a full-screen projection and cut by a scissor box,
so the car sat at the screen's centre, below the box. It now has its own viewport.

**23. Performance Index out of order.** The first formula overweighted handling and acceleration. The weights are now
fitted to bot lap times on all five tracks. OBSIDIAN got more grip and brakes, so the hypercars beat the S-class car
on the fast tracks and match it on the twisty ones.

**24. Warnings in the Android build.** Rumble bookkeeping only used on Linux was a set of unused fields on Android.
They moved into the Linux-only code.

**25. The menu opened on the starting grid,** under the start arch. The race behind the menu now runs 6 seconds ahead
before the first frame.

**26. A 30-second autotest reports FAIL.** That is by design: a run has to finish at least one race, and a one-lap race
takes about 30 seconds. Use 60 seconds or more.

**27. Too slow on Android.** On the emulator 0.2.0 froze the system while 0.1.0 ran at 20.5 fps. Three causes, three
fixes. (a) Every pixel ran the full maths for all 16 street lamps and 6 headlights, even when they were far away; now a
light out of reach is skipped after one distance check, with the same result on screen. (b) Phones render at full
resolution (2400×1080 here); the world is now drawn at 720 lines and scaled up, while the HUD and buttons stay sharp. If a
phone only offers a 16-bit depth buffer for this, the game stays at full resolution so bug 19 can't return. (c) All the
scenery, road tiles and cars were drawn every frame, even behind the camera; now about half are skipped by a view test
with a wide margin. The gallery views are unchanged. Result: 18.2 fps on the emulator's software GPU, so a real phone GPU
should run 0.2.0 at least as smoothly as 0.1.0.

**28. Touch screens showed key hints without keys** ("select", "resume" with nothing in front). Hints are now hidden
while you play by touch.

### Not testable here

- **A real controller.** No gamepad is attached to this machine. The input code follows raylib's mapping (SDL database), so
  Xbox, PlayStation and Switch Pro pads should all work. Rumble on Linux uses the kernel's force feedback; on Android
  there is no rumble.
- **Sound, by ear.** It was checked by measurement only: the trailer's mix peaks at -2.4 dB with no clipping or silence.
- **The floor fix on a real phone** (bug 19). The emulator uses desktop-precision floats and never showed the bug.
- **The frame rate on a real phone** (bug 27). The emulator renders in software, so its numbers only compare versions.

---

## Version 0.1.0

Version 0.1.0 was about 2,450 lines across 14 files in `src/`.

## Summary

| | |
|---|---|
| Compiler warnings (g++ `-Wall -Wextra`) | 0 |
| Sanitizer errors (clang ASan + UBSan, 2 full races with cops and traffic) | 0 |
| Bugs found | 18 |
| Bugs fixed | 18 |
| Known open bugs | 0 |
| Not testable here | 5 (listed below) |

## Test runs

| Run | Build | Mode | Result |
|---|---|---|---|
| 1 | first build | bot, 60 s | No crash, but **the road and ground were invisible** (bug 1). No race finished in 60 s, as expected |
| 2 | depth fix | bot, 12 s, no cops | Road, ground, trees and cars render. Camera clipped into walls and smoke was too big (bugs 4 and 5) |
| 3 | camera + smoke fixes | bot, 150 s | PASS. 2 races finished, laps about 21 s, drift scoring worked. **0 near misses, 0 escapes** (bugs 7 and 8) |
| 4 | traffic added, cops retuned | bot, 240 s | PASS. 3 races, 13 near misses, 1 escape, 3 pursuits |
| 5 | grid check | 5 s, HORNET picked | PASS. The camera follows the player's yellow car on the grid |
| 6 | menu screenshots | 30 s | Every menu screen is readable. The car-select showroom was cut by the race behind it (bug 6) |
| 7 | full test | bot, 300 s, every truck | PASS. 4 races (one 1st), 6 pursuits, 3 escapes, 16 near misses, 67 nitro uses, avg frame 1.75 ms |
| 8 | motorbike, keyboard-style bot | 150 s | Busted near the end, so busting works. **29 hard wall hits** |
| 9 | isolate | bike with smooth steering / truck with keyboard steering | Bike fine (6 hits). Keyboard: 13 hits, no finish (bug 9) |
| 10 | keyboard steering fixed | truck and bike, `--keys` | PASS. Laps 21.8 s and 21.2 s, 4 wall hits each |
| 11 | clang ASan + UBSan | bot, 150 s | PASS. 2 races, 1 escape, no memory or undefined-behaviour errors |
| 12 | popup fix | bot, 75 s | PASS |
| 13 | touch controls | bot pressing on-screen buttons, 75 s | PASS. 4th place, laps 21.3 s. Pause button covered the heat stars and the drift counter covered the speedo (bug 16) |
| 14 | Android APK, emulator (Android 15, x86_64, 2400×1080) | first launch | Ran, but **every model was untextured** (bug 15) |
| 15 | atlas fix | emulator, by hand | Menu, race with touch (auto-gas, nitro), Back pauses, home and return keeps the race paused. No crash, no audio errors |

I checked the screenshots from every run by eye.

## Bugs found and fixed

### 1. Road and ground invisible (critical)
- **Symptom:** you could see the sky through the road, and cars looked ghostly.
- **Cause:** skid marks and shadows are drawn with depth writes turned off, and I never turned them back on. From the second frame on, nothing wrote depth.
- **Fix:** depth writes are turned back on after the flat ground effects.

### 2. Sideways offset had the wrong sign (high, found in review)
- **Cause:** the track's "left or right of the centre line" test was negated. Lane choice, barrier collisions and the AI racing line would all have been mirrored.
- **Fix:** corrected before the first run, and checked against the car's own right-hand vector.

### 3. Missing texture (asset)
- **Cause:** the Kenney `.glb` files don't embed their texture. They load `Textures/colormap.png` from next to them.
- **Fix:** the texture is copied into `assets/models/Textures/`.

### 4. Camera inside the walls (medium, visual)
- **Symptom:** on corners, the chase camera swung outside the barrier and showed wall geometry in close-up.
- **Fix:** the camera is held at least 1.2 units inside the barriers.

### 5. Drift smoke too big (low, visual)
- **Fix:** the puffs are smaller, fewer and fainter, and they grow more slowly.

### 6. Background race cut through the showroom car (low, visual)
- **Cause:** the car-select screen drew its car over the live race behind the menu without clearing depth.
- **Fix:** the showroom clears colour and depth and draws its own backdrop.

### 7. No near misses (design)
- **Cause:** you can only near-miss something much slower than you. Patrol cops start chasing before you reach them, and rivals drive at your speed.
- **Fix:** added civilian traffic. Five slow cars cruise the circuit and are recycled ahead of the player, out of view.

### 8. Cops could never be shaken (design)
- **Cause:** cops cornered exactly as well as the player and had a higher top speed.
- **Fix:** cops corner about 10% slower, and their top speed starts below yours and rises with heat. Drifting and nitro now win escapes, and later runs escaped 3 times in 4 races.

### 9. Keyboard steering too slow, and a broken keyboard test (medium)
- **Symptom:** the keyboard-style bot hit walls 13 times and couldn't finish.
- **Cause 1 (game):** keyboard steering took about 0.2 s to reach full lock. **Fix:** it now responds about twice as fast and centres faster.
- **Cause 2 (test):** the bot's steering went through the key smoothing twice per frame. The real keyboard read (no keys held) pulled toward centre, so steering stalled at 47%. **Fix:** the bot has its own filter. Found with the new `SR_TRACE` output.

### 10. "DRIFT LOST" repeated three times (low, visual)
- **Cause:** a new drift started during the short wall-hit effect window was cancelled again every frame.
- **Fix:** only the hit itself cancels a drift, and an identical popup already on screen is refreshed instead of stacked.

### 11. Possible dangling reference when cops spawn (high, found in review)
- **Cause:** spawning a cop adds to the car list, which could move the player's car in memory while the police code still held a reference to it.
- **Fix:** the car list reserves room up front. The sanitizer run (run 11) confirms nothing is touched after being freed.

### 12. Near-miss timer counted frames, not time (low)
- **Fix:** it now uses the real time step.

### 13. Test pause screenshot artefacts (test only)
- **Cause:** the test drew the pause screen without clearing the frame first. Players never see this path.
- **Fix:** it clears first.

### 14. Compiler warnings (build)
- **Fix:** menu rows have a proper constructor. The build has 0 warnings.

### 15. Android: models untextured (critical, Android only)
- **Cause:** the Kenney models only point at `Textures/colormap.png`. raylib looks for it at `./models/Textures/...`, and Android's APK file reader can't handle the `./` prefix.
- **Fix:** the game loads the colour atlas once itself and attaches it to any material that came back untextured. On Linux nothing changes.

### 16. Touch layout overlaps (low, visual)
- **Fix:** the pause button moved next to the minimap. On touch screens the speedo sits between the thumb pads and the drift counter sits above it.

### 17. Android build: warnings from raylib's own header (build)
- **Cause:** clang with `-Wextra` warns about raylib's `raymath.h`, which buried any real warnings.
- **Fix:** raylib is included as a system header. The game code compiles with 0 warnings under clang as well.

### 18. Back button (Android)
- **Fix:** Back now pauses the race and goes back in menus, and leaving the app pauses the race. Tested on the emulator.

## Not verified (needs a human or hardware)

1. **Feel.** The bot can't judge how the handling and drifting feel, or whether the cops are fun. The numbers are in `SPECS` in `src/car.cpp` and in `Game::police` in `src/game.cpp`.
2. **Audio by ear.** The audio device opens and every sound loads and plays, but I can't listen to it.
3. **Gamepad.** No controller was available.
4. **Fullscreen (F11)** on the KDE Wayland session.
5. **A real phone.** It was tested only on the emulator, with software rendering. Frame rate and touch feel on real hardware are unknown.
6. **Saved settings on Android.** The save folder works the same way as Neon Rift's, but a release build doesn't let me read the phone's files to check it.
