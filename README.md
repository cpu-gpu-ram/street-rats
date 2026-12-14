# Street Rats

A low-poly street racer about the things street racing games are known for: drifting, nitro, rivals,
traffic and police chases. It is written in C++17 with [raylib](https://www.raylib.com) and runs
natively on Linux and Android.

| | |
|---|---|
| ![Menu](docs/images/menu.png) | ![Pursuit](docs/images/pursuit.png) |
| ![Car select](docs/images/car-select.png) | ![Results](docs/images/results.png) |

## What's in the demo

- **One circuit.** It has 32 tiles: a U-turn complex, a long back straight for nitro, and a tight S-bend. Races last 1 to 5 laps against up to 3 rivals.
- **Five rides.** RAT ROD, BANDIT, HORNET, PHANTOM and the ALLEY CAT motorbike. Each has its own acceleration, top speed, grip and drift behaviour.
- **Drifting.** Pull the handbrake or power-oversteer into a slide. Points grow with angle and speed, and holding the slide builds a combo up to x5. Hitting a wall loses the drift.
- **Nitro.** You earn it by drifting, drafting behind rivals, near-missing traffic and cops, and escaping a pursuit.
- **Police.** Speed past a patrol car and the chase begins. Heat rises over time and brings more cops. If you're stopped next to a cop, the bust bar fills. Stay out of sight long enough to escape and earn a bonus.
- **Traffic.** Civilian cars cruise the circuit. They are obstacles, and passing them closely scores near misses.
- **Score.** Finishing position, drifting, near misses and police escapes all add to your score. Best lap, high score and wins are saved.

## Controls

| Action | Keyboard | Gamepad |
|---|---|---|
| Accelerate | W / Up | RT |
| Brake, reverse | S / Down | LT |
| Steer | A D / Left Right | left stick |
| Handbrake (drift) | Space | A |
| Nitro | Shift / N | X or RB |
| Back onto the road | R | Y |
| Pause | Esc / P | Start |
| Fullscreen | F11 | |

## Building (Linux)

You need g++ (C++17), make, and raylib 6 (`sudo pacman -S raylib` on Arch).

```
make
./street_rats
```

Settings and records are saved in `~/.local/share/street-rats/`.

## Building (Android)

```
android/build.sh
```

This needs the Android SDK (platform 35, build-tools) and NDK in `~/Android/Sdk`, plus a JDK. No Gradle is used. The output is
`android/release/StreetRats-<version>.apk` for arm64, armv7 and x86_64, Android 7.0 and up. The app asks for no
permissions, so it cannot go online. The first build creates a signing key in `~/.config/street-rats/`. Back it up,
because updates must be signed with the same key. `./street_rats --make-icons android/res` redraws the launcher icons.

On a phone the car accelerates by itself. Use the arrow buttons on the left to steer, and BRAKE, DRIFT and NITRO on the
right. The pause button is next to the minimap, and the Back button also pauses. Run `./street_rats --touch` to see the
phone layout on a desktop.

## Testing

```
make test
```

A bot drives the player car through races, back to back, at a fixed 60 Hz timestep. It uses a different car each race. The test checks every car each frame for invalid positions, driving through barriers, stalling, impossible lap times, and races that never end. It saves screenshots of every menu and of the racing, then prints a report. The exit code is 0 on pass and 2 on fail.

Options: `--autotest SECONDS [--seed N] [--shots DIR] [--no-cops] [--keys] [--touch] [--laps N] [--car 0-4]`.
`--touch` makes the bot drive by pressing the on-screen buttons, as a thumb would. `--keys` makes the bot drive like a keyboard: on/off steering through the same smoothing a player gets. Set `SR_TRACE=1` to print the bot's driving twice a second.

Every bug found so far is in [docs/BUG_REPORT.md](docs/BUG_REPORT.md).

## Layout

```
src/track.*    the circuit: tile layout, centre line, nearest-point queries
src/car.*      arcade car physics and the AI driver (rivals, cops, traffic, test bot)
src/game.*     race rules, police heat, nitro, drift scoring, near misses, effects
src/render.*   lit models, dusk sky and fog, chase camera, skid marks, smoke, lights
src/ui.*       HUD, minimap, menus, saved settings and records
src/audio.*    engine and tyre loops, plus synthesised siren, beeps and nitro
src/touch.*    on-screen phone controls
src/platform.* Linux and Android differences (save folder, assets, app lifecycle)
src/main.cpp   window, input, game states, autotest, icon renderer
android/       manifest, fullscreen activity, build script, icons
```

## Credits and licence

- The game code is MIT licensed. See `LICENSE`.
- 3D models, sounds and the smoke sprite are from [Kenney's Starter Kit Racing](https://github.com/KenneyNL/Starter-Kit-Racing), MIT licence. See `assets/LICENSE-Kenney-Starter-Kit-Racing.txt`.
- The font is Noto Sans Bold, SIL Open Font License. See `assets/fonts/OFL.txt`.
- Street Rats is an original game inspired by the street racing genre. It is not affiliated with any other game or publisher.
