# Street Rats: developer notes

Handoff notes from the laptop sessions, written 2026-12-15. The README covers features and layout, and
`docs/BUG_REPORT.md` the bugs found so far.

## State

- **Released:** 0.1.0, 0.2.0 and 0.3.0-beta.1 (2026-12-19: phases A to D, difficulty levels and plugins, built in the cloud).
- **In progress:** 0.3.0 (phases E and F below).
- **Known open bugs:** none recorded, but phase A has had only light testing (below).

## The 0.3 plan (the owner's request)

Commit after each phase. Everything must work on both PC and Android.

- [x] **A. Controls, wider road, easier game** (code written, needs a person to try it)
  - Road tiles are 21 units wide, up from 15. `ROAD_K` in `src/common.hpp` scales lanes and markings to match.
  - Touch has a GAS button, and the car no longer accelerates by itself.
  - There is no drift button. Near full lock at speed for 0.25 s starts a drift (`autoDrift` in `Car::physics`).
    Space and controller A are now nitro.
  - Easier: gentler rival skill curve and catch-up, fewer and slower-arriving cops, slower busts, quicker escapes, and
    walls that the player glances off.
- [x] **B.** Realistic acceleration (gear torque curve, shift cut) and a distinct engine sound per car, with a rev on select.
  (code written in a cloud run, needs a person to try it: feel and sound by ear)
  - The gearbox moved from the sound code into `Car::physics` (`car.cpp`): `GEARBOX` holds gears, torque peak, fall-off,
    turbo lag and shift cut per engine type. `gearMul` makes low gears pull harder. The scale (1.25) was fitted so time to
    top speed stays close to 0.2 (the cars with long shift cuts are a little slower, the electric one a little quicker).
  - The sound reads `Car::gear`, `Car::rpm` and `Car::shiftT`, so a shift is heard exactly when the power cuts.
  - `VOICES` in `audio.cpp` gives each car its own pitch, idle lope, harmonics and loudness on top of its engine type.
  - `Audio::showroom` idles the selected car on the car-select screen and blips it twice whenever the car changes.
- [x] **C.** Bright, bouncy kart-racer style menus: main menu, a separate car-select screen (turntable, rev, stats) and
  track select. It must be original, not a copy of Nintendo's. (code written in a cloud run on top of phase B; needs a
  person to try it, on a phone too)
  - The style lives in `ui.cpp` under "bright menu style": `sticker` (rounded panel, ink outline, hard shadow, shine on
    buttons), `outlined` text, `title` (each letter bobs and tilts in turns of sunny colours), `brightBackdrop` (sky,
    drifting stripes, chequered strips down the edges), `sunburst`, `arrowButton` and `spring` (the bounce).
  - Every list (main, setup, options, pause, results) uses the same chunky rows; the selected row turns yellow and
    springs. `Menu::popT` counts from the last change of car or track and drives the hops.
  - Main menu: daylight over the race behind. Track select: postcards with each map along the bottom (tap one to pick it,
    tap it again to choose), an info card on the right, the live race of that track behind. Car select: the car hops onto
    a yellow podium in front of turning rays; the phase B rev still plays on each change.
  - Colours: `M_INK`, `M_SUN`, `M_TANGERINE`, `M_BERRY`, `M_MINT`, `M_GRAPE`, `M_PAPER` and the sky pair. The race HUD
    keeps the night neon look on purpose.
- [x] **D.** Visuals: paint reflections, wet-road lamp reflections, more scenery detail. (code written in a cloud run on
  top of phase C; needs a person to look at it, and to measure speed on a phone)
  - All in the one lit shader (`render.cpp`). New uniforms: `gloss` (set per draw by `Renderer::setGloss`), `wet`,
    `skyHi`/`skyLo`. Anything with gloss or wetness gets a sky reflection (stronger at grazing angles), a sun highlight
    and a glint from every lamp and cop light in the list (glints reach 70 units, the light itself still 24).
  - Gloss: built cars 0.9 on the paint and 0.35 on the trim, Kenney cars 0.6 (one mesh for paint and glass), wheels 0.
  - Wet road: only flat, dark, grey surfaces (asphalt, not grass or kerbs), in slow puddle patches. `WET[]` matches each
    track's conditions line: Harbour Lights (DAMP) 1.0, Whiteout 0.35 (icy glaze), the dry tracks 0. Low detail turns it off.
  - Scenery (`meshgen.cpp`: `sceneBush`, `sceneRoof`, `sceneStreetProp`, `scenePole`), drawn from a second random
    generator so the older scenery keeps its layout: bushes, flowers, rocks and far hills on Dusk Circuit; roof tanks,
    AC boxes and masts with red lights, hydrants and bins in Harbour Lights; pines, boulders and shrubs on Midnight
    Pass; scrub and a line of telegraph poles on Sunset Mesa; snowy shrubs on Whiteout. All of it is in the one static
    scenery mesh per track, so no draw calls were added.
- [ ] **E.** More tracks and more cars.
- [ ] **F.** Full tests with sanitizers, APK, docs, and the 0.3.0 release.

### Left over from phase A

- The README still describes the 0.2 controls (automatic gas, DRIFT button, Space as handbrake).
- The bug report has no 0.3 section yet.
- The Performance Index was fitted to lap times on the narrower road. Check it with `--bench`.
- The Android build and emulator run have not been repeated since these changes.

## Plugins (2026-12-17)

The owner wanted players to be able to make plugins, with a guide they can hand to their own AI. `docs/MODDING.md` is
that guide and also covers the loader for developers.

- `src/plugins.cpp`: text files in `plugins/<id>/` add `[car]`, `[track]`, `[difficulty]` and `[rivals]` sections.
  `CARS`, `TRACKS`, `DIFFS` and `RIVAL_NAMES` are now vectors with the built-in entries first (`BUILTIN_CARS`,
  `BUILTIN_TRACKS`, `BUILTIN_DIFFS`). Use `numCars()`, `numTracks()`, `numDiffs()`.
- Plugins load before the settings. Folders: `plugins/` beside the program and `plugins/` in the data folder. Tests and
  `--bench` only load folders given with `--plugins`. Switched-off plugins are listed in `plugins_off.txt`.
- **Options → Plugins** lists them, toggles them (applies on the next start) and shows the first error or warning.
- `--check-plugins` prints the report; exit code 1 if any section was skipped.
- Test: `--autotest 150 --plugins plugins --car 15 --track 5 --diff 6` (NIGHT OWL on LANTERN LOOP, NIGHT SHIFT): PASS,
  1st, 1:13.03. A deliberately broken plugin reports every problem and loads the rest.
- Not checked: the Android build with plugins (the folder is the app's private data folder for now).

## Difficulty levels (2026-12-17, from a playtest)

A friend found the traffic too much. The owner asked for difficulty levels like Neon Rift's rather than simply less traffic.

- `DIFFS` in `src/game.cpp`, `DiffInfo` in `src/game.hpp`. `RaceSettings::diff` (0..4, default 1) is saved as `diff=` in the
  prefs and shown as the first row of Race setup. `--diff 1-5` sets it for the autotest.
- Each level adds to rival skill (`Game::skill()` and the rival car pick), adds or removes traffic cars, and sets police
  heat rate, the speed that starts a chase, bust time and escape time. NO MERCY turns off the leaders' wait-for-you.
- `Car::yieldPlayer` (SUNDAY DRIVE only): traffic pulls towards the kerb and slows when the player closes in from behind,
  and moves over early for the player coming the other way (`trafficDrive` in `car.cpp`).
- Not yet: a score multiplier per level, and showing the level on the results screen and with the records.
- Test results (cloud, Xvfb + software GL): `--autotest 150 --diff 1` PASS, 1st; `--autotest 150 --diff 2` PASS, 1st,
  1:23.99 (the same as before the change); `--diff 5` on Whiteout: see the PR.
- Needs a person to try: does SUNDAY DRIVE feel calm enough, and is NO MERCY fair?

## Phase A test results (2026-12-15, desktop)

| Run | Result |
|---|---|
| `--autotest 100` (Dusk Circuit) | PASS, finished 2nd |
| `--autotest 80 --touch` | FAIL: too short, no race finished |
| `--autotest 170 --touch` | PASS, finished 2nd |
| `--autotest 150 --track 2 --car 8` (Midnight Pass) | PASS, finished 2nd |
| `--autotest 150 --track 4 --car 10` (Whiteout) | PASS, finished 1st |

Harbour Lights, Sunset Mesa and the sanitizers were not run on phase A.

## Phase B test results (2026-12-15, cloud: Xvfb + software OpenGL, no audio device)

| Run | Before phase B | After phase B |
|---|---|---|
| `--autotest 150` (Dusk Circuit, RAT ROD) | PASS, 2nd, 1:24.50, best lap 0:24.90 | PASS, 1st, 1:23.49, best lap 0:25.30 |
| `--autotest 170 --touch` | | PASS, 1st, 1:24.39, best lap 0:25.82 |
| `--autotest 150 --track 4 --car 10` (Whiteout, RONIN) | PASS, 1st (phase A) | PASS, 1st, 1:42.07, best lap 0:30.51 |

The sound changes compile but could not be heard here (no audio device in the cloud).

## Build and test

- C++17 and raylib 6. `make`, then `make test`. After a system raylib upgrade run `make clean && make`.
- `SR_HIDDEN_WINDOW=1` hides the test window. It still needs a display server, so a headless machine needs something like
  Xvfb plus software OpenGL (not tried yet).
- An autotest reports FAIL if no race finishes. Allow about 150 simulated seconds.
- `SR_TRACE=1` prints the bot's driving. `SR_BROLL=1` with `--record` records devlog footage.
- `tools/devlog/` builds the narrated video. It relies on footage and voice models that are only on the laptop.

## Android rules

- Build with `android/build.sh`. `./street_rats --make-icons android/res` redraws the icons.
- Keep the vertex shader `highp`. `mediump` caused green squares on the road on a real phone.
- The world is drawn at about 720 lines, and only if the render target has a 24-bit depth buffer.
- Keep the early exit for lights in the shader and the culling of off-screen objects. On the software-rendered emulator
  0.2.0 ran at about 18 fps and 0.1.0 at 20.5. Measure again after adding draw calls or lights.
- The app asks for no permissions.

**Cloud builds (since 0.3.0-beta.1):** a tag push also builds the APK on GitHub (`.github/workflows/android.yml`) with a
throwaway key, plus an unsigned copy. Run `android/sign-release.sh vX.Y.Z` on the laptop to replace the cloud-signed APK
with one signed by the real key, so it updates installed copies.

**Signing cloud builds with the real key:** run `android/upload-key-to-github.sh` once on the laptop. It stores the key as
encrypted repo secrets; `android.yml` then signs with it and fails if the key doesn't match older releases, so every
cloud release updates installed copies. Until then cloud builds use a throwaway key (see `android/sign-release.sh`).

**The real key stays on the owner's laptop.** The signing key is outside the repo in `~/.config/street-rats/` and
must never be committed. If the key is missing, `android/build.sh` silently creates a new one. An APK signed with that key
can't update an installed copy, which is why cloud releases also carry the unsigned APK for the laptop to sign.

## Other rules

- Car names are made up. Don't use real makers' names.
- The Kenney models, tiles and sounds are MIT licensed. Keep the licence file.
- Feel, sound and real-phone speed need the owner to check them.
