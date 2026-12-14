# Street Rats: bug report

Last updated 2026-12-13, version 0.1.0 (Linux and Android). The code is about 2,450 lines across 14 files in `src/`.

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
