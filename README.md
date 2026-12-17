# Street Rats

A low-poly street racer about the things street racing games are known for: drifting, nitro, rivals,
two-way traffic and police chases. It is written in C++17 with [raylib](https://www.raylib.com) and runs
natively on Linux and Android, with keyboard, controller or touch.

| | |
|---|---|
| ![Neon city at night](docs/images/city.jpg) | ![Mountain pass](docs/images/touge.jpg) |
| ![Car select](docs/images/car-select.jpg) | ![Track select](docs/images/track-select.jpg) |
| ![Desert pursuit](docs/images/pursuit.jpg) | ![Snow](docs/images/snow.jpg) |

![All the cars](docs/images/cars.jpg)

## Download

- **Android**: the APK is attached to the [latest release](../../releases/latest). It needs Android 7.0 or newer (arm64, armv7 or x86_64) and asks for no permissions.
- **Windows**: a zip with `street_rats.exe` is built by the "Windows build" GitHub Action (Actions tab > Windows build > Run workflow), and is attached to each new release when a version tag (`v0.3.0`) is pushed. Unzip it and run `street_rats.exe`; keep the `assets` folder next to it. Settings and records are kept in `%APPDATA%\street-rats`.
- **Linux**: build from source (below).

## What's in the game

- **Five tracks.** DUSK CIRCUIT (the original), HARBOUR LIGHTS (a neon city at night with long boulevards), MIDNIGHT PASS (a tight mountain road through the forest at night, street lamps only), SUNSET MESA (fast desert sweepers) and WHITEOUT (packed snow with 72% grip). Each has its own sky, fog, light, scenery and grip. The track screen shows the map with the racing line, length, corners and your record.
- **Fifteen cars in six classes, D to X.** The five Kenney rides, six JDM cars (MOCHI kei box, HACHI 80s coupe, TAIYO turbo six, KITSUNE rotary, KAZE R twin-turbo AWD, RONIN rally sedan), two Euro sports cars (STURM 9, STURM RS) and two hypercars (OBSIDIAN V12, HALO X electric). All the new cars are built in code in the same flat-shaded style as the Kenney models. All names are made up.
- **Stats that matter.** Top speed, acceleration, grip, handling, brakes, weight, drive (RWD, AWD or FWD) and nitro power all go into the physics. Grip limits how fast you can take a bend, so overcooking one makes the car slide. Brakes decide how late you can brake. AWD pulls best on snow. The Performance Index on the car screen is fitted to real lap times (`--bench`).
- **Smarter rivals.** Up to 5 of them. They follow a minimum-curvature racing line, plan their braking for the bends ahead, defend the inside, overtake, draft, dodge traffic, and use nitro tactically. The **rival skill slider (1 to 10)** sets how well they drive, how fast their cars are, how hard they push when behind, and how often they make mistakes. From 8 up, one rival brings a car from the class above yours.
- **Five difficulty levels** (Race setup, laid out like Neon Rift's): SUNDAY DRIVE, STREET LEGAL (normal), RUSH HOUR, REDLINE and NO MERCY. Each one bends the race on top of your other settings: rival skill, how many civilian cars are out, how fast police heat builds, how quickly a chase starts, how long a bust and an escape take. On SUNDAY DRIVE traffic pulls over and eases off when you close in, and moves over early when you come the other way. On NO MERCY the leaders never wait for you.
- **Plugins.** Drop a folder of plain text files into `plugins/` to add your own cars, tracks, difficulty levels and rival names, no coding needed. **Options → Plugins** switches them on and off and shows anything that was skipped. The full guide, written so you can hand it to your own AI and say "make me a plugin", is [docs/MODDING.md](docs/MODDING.md). An example is in `plugins/example-night-pack`.
- **Two-way traffic.** Civilian sedans, vans, taxis and pickups drive in two lanes each way, or one way, or not at all. Traffic keeps left (as in Jamaica, Japan and the UK) or right, and density is light, normal or heavy. Oncoming near misses pay double. Traffic sounds its horn at you.
- **Police.** Speed past a patrol car and the chase begins. Heat rises over time and brings more cops. If you're stopped next to a cop, the bust bar fills. Stay out of sight long enough to escape and earn a bonus.
- **Drifting, nitro, score.** Drift combos up to x5. Nitro fills from drifting, drafting, near misses and escapes. Records are kept per track.
- **Gearbox.** Every car has an automatic gearbox with its own torque curve: the V8s shove low down, the fours and the rotary need revs, the turbo cars lag and then kick, the electric car pulls hardest from a standstill. Low gears pull harder, and each upshift cuts the power for a moment (longer for the old manual boxes, a blink for the paddle-shift and bike gearboxes).
- **Sound.** Each engine type has its own character: V8, inline four, turbo four, turbo six, rotary, flat six, V12, electric and the bike, and each car has its own voice on top, so two V8s don't sound the same. The revs follow the real gearbox. The selected car idles and revs on the car-select screen. There is a turbo whistle and blow-off, exhaust pops, wind, tyre squeal and barrier scrape. Nearby cars and the siren come with doppler and stereo pan, plus horns, crashes and race jingles.
- **Controller support.** Plug a controller in or pull it out at any time. Analogue triggers, stick or d-pad steering, and menus that work with the stick. On-screen prompts match the last thing you touched (keyboard, Xbox, PlayStation or Nintendo layout). Rumble works on Linux through the kernel's force feedback.
- **Cameras.** Chase, far and hood views, plus look back.

## Controls

| Action | Keyboard | Controller | Touch |
|---|---|---|---|
| Accelerate | W / Up | RT | automatic |
| Brake, reverse | S / Down | LT | BRAKE |
| Steer | A D / Left Right | left stick or d-pad | arrows on the left |
| Handbrake (drift) | Space | A | DRIFT |
| Nitro | Shift / N | X or RB | NITRO |
| Back onto the road | R | Y | |
| Look back | B / Q | LB or B | |
| Change camera | C | View / Select | |
| Pause | Esc / P | Start | pause button, Back |
| Browse cars and tracks | Q / E, arrows | LB / RB, d-pad, stick | tap the arrows |
| Fullscreen | F11 | | |

## Building (Linux)

You need g++ (C++17), make, and raylib 6 (`sudo pacman -S raylib` on Arch).

```
make
./street_rats
```

Settings and records are saved in `~/.local/share/street-rats/`. Settings from 0.1 carry over.
If a controller is not recognised, drop an SDL `gamecontrollerdb.txt` into that folder.

## Building (Android)

```
android/build.sh
```

This needs the Android SDK (platform 35, build-tools) and NDK in `~/Android/Sdk`, plus a JDK. No Gradle is used. The output is
`android/release/StreetRats-<version>.apk` for arm64, armv7 and x86_64, Android 7.0 and up. The app asks for no
permissions, so it cannot go online. The first build creates a signing key in `~/.config/street-rats/`. Back it up,
because updates must be signed with the same key. `./street_rats --make-icons android/res` redraws the launcher icons.

On a phone the car accelerates by itself. Use the arrow buttons on the left to steer, and BRAKE, DRIFT and NITRO on the
right. A Bluetooth controller works too: the on-screen buttons hide while you use it. Run `./street_rats --touch` to see
the phone layout on a desktop.

## Testing and tools

```
make test
```

A bot drives the player car through races, back to back, at a fixed 60 Hz timestep. Each race uses the next car on the next track. The test checks every car, every frame, for invalid positions, driving through barriers, stalling, impossible lap times and races that never end. It saves screenshots of every menu and of the racing, then prints a report. The exit code is 0 on pass and 2 on fail.

Options: `--autotest SECONDS [--seed N] [--shots DIR] [--no-cops] [--keys] [--touch] [--laps N] [--car 0-14] [--track 0-4] [--ai 1-10] [--diff 1-5] [--rivals 0-5] [--traffic 0-2] [--plugins DIR]`.
`./street_rats --check-plugins --plugins DIR` checks plugins without opening a window (exit code 1 if anything was skipped).
`--touch` makes the bot drive by pressing the on-screen buttons. `--keys` makes it drive like a keyboard. Set `SR_TRACE=1` to print the bot's driving twice a second.

- `./street_rats --bench` prints every car's lap time on every track (a bot alone, about 2 seconds in total).
- `./street_rats --gallery DIR` renders contact sheets of every car from three sides, plus three views of every track.
- `./street_rats --record OUT.mp4` plays a scripted tour of the game and records it as a 1080p trailer with the game's own sound (needs ffmpeg).

Every bug found so far is in [docs/BUG_REPORT.md](docs/BUG_REPORT.md).

## Layout

```
src/track.*    the circuits: tile layouts, centre line, racing line, themes, lamps
src/car.*      the car roster, arcade physics, the AI (rivals, cops, traffic, test bot)
src/game.*     race rules, rival picking, police heat, nitro, drift scoring, near misses, traffic, effects
src/meshgen.*  the cars and scenery built in code (low-poly, vertex coloured)
src/render.*   lighting with lamps and headlights, skies, fog, scenery, cameras, skid marks, smoke
src/ui.*       HUD, minimap, menus, button prompts, saved settings and records
src/input.*    keyboard, controller (hot-plug, triggers, rumble) and menu input
src/audio.*    engines, per-car voices, showroom rev, turbo, tyres, wind, sirens, horns, crashes, jingles
src/demo.*     the trailer recorder
src/touch.*    on-screen phone controls
src/platform.* Linux and Android differences (save folder, assets, app lifecycle)
src/main.cpp   window, game states, autotest, bench, gallery, icon renderer
android/       manifest, fullscreen activity, build script, icons
```

## Credits and licence

- The game code is MIT licensed. See `LICENSE`.
- The five original vehicles, the track tiles, the sounds and the smoke sprite are from [Kenney's Starter Kit Racing](https://github.com/KenneyNL/Starter-Kit-Racing), MIT licence. See `assets/LICENSE-Kenney-Starter-Kit-Racing.txt`.
- The font is Noto Sans Bold, SIL Open Font License. See `assets/fonts/OFL.txt`.
- Street Rats is an original game inspired by the street racing genre. Its cars are fictional; any likeness to real models is
  only in general shape. It is not affiliated with any other game, publisher or car maker.
