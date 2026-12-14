// Street Rats: entry point.
//
//   ./street_rats                          play
//   ./street_rats --autotest 300 [--seed N] [--shots DIR] [--no-cops] [--laps N] [--car N]
//        a bot drives the player car through races back to back and prints a report
#include <sys/stat.h>

#include <cstring>

#include "audio.hpp"
#include "platform.hpp"
#include "touch.hpp"
#include "ui.hpp"

static std::string gAssetRoot;
std::string assetPath(const std::string &rel) { return gAssetRoot + rel; }

struct Options {
    float autotest = 0;
    unsigned seed = 1;
    std::string shots;
    bool cops = true, windowed = false, keys = false, touch = false;
    std::string iconDir;
    int laps = 0, car = -1, w = 1280, h = 720;
};

static Options parseArgs(int argc, char **argv) {
    Options o;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        bool more = i + 1 < argc;
        if (a == "--autotest" && more) o.autotest = (float)atof(argv[++i]);
        else if (a == "--seed" && more) o.seed = (unsigned)atoi(argv[++i]);
        else if (a == "--shots" && more) o.shots = argv[++i];
        else if (a == "--no-cops") o.cops = false;
        else if (a == "--keys") o.keys = true;
        else if (a == "--touch") o.touch = true;
        else if (a == "--make-icons" && more) o.iconDir = argv[++i];
        else if (a == "--laps" && more) o.laps = atoi(argv[++i]);
        else if (a == "--car" && more) o.car = atoi(argv[++i]);
        else if (a == "--windowed") o.windowed = true;
        else if (a == "--size" && more) sscanf(argv[++i], "%dx%d", &o.w, &o.h);
        else {
            printf("street_rats [--windowed] [--size WxH] [--autotest SECONDS [--seed N] [--shots DIR] [--no-cops] [--keys] [--touch] [--laps N] [--car 0-4]] [--make-icons DIR]\n");
            exit(a == "--help" ? 0 : 1);
        }
    }
    return o;
}

// ------------------------------------------------------------------ input
static float padAxis(int axis) {
    if (!IsGamepadAvailable(0)) return 0;
    float v = GetGamepadAxisMovement(0, axis);
    return fabsf(v) < 0.15f ? 0.f : v;
}

static CarInput readDriving(float dt, float &steerKey) {
    CarInput in;
    bool l = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT), r = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT);
    in.steer = keySteer((r ? 1.f : 0.f) - (l ? 1.f : 0.f), steerKey, dt);
    in.throttle = (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) ? 1.f : 0.f;
    in.brake = (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) ? 1.f : 0.f;
    in.handbrake = IsKeyDown(KEY_SPACE);
    in.nitro = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT) || IsKeyDown(KEY_N);
    if (IsGamepadAvailable(0)) {
        float sx = padAxis(GAMEPAD_AXIS_LEFT_X);
        if (sx != 0) in.steer = sx * fabsf(sx) * 0.6f + sx * 0.4f;
        float rt = (GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_TRIGGER) + 1) / 2, lt = (GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_TRIGGER) + 1) / 2;
        if (rt > 0.05f) in.throttle = std::max(in.throttle, rt);
        if (lt > 0.05f) in.brake = std::max(in.brake, lt);
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) in.handbrake = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT) || IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1)) in.nitro = true;
    }
    return in;
}

static MenuInput readMenu(Vector2 &lastMouse) {
    MenuInput m;
    auto pad = [](int b) { return IsGamepadAvailable(0) && IsGamepadButtonPressed(0, b); };
    m.up = IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W) || pad(GAMEPAD_BUTTON_LEFT_FACE_UP);
    m.down = IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S) || pad(GAMEPAD_BUTTON_LEFT_FACE_DOWN);
    m.left = IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A) || pad(GAMEPAD_BUTTON_LEFT_FACE_LEFT);
    m.right = IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D) || pad(GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
    m.confirm = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) || pad(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    m.back = IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE) || IsKeyPressed(KEY_BACK) || pad(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) || pad(GAMEPAD_BUTTON_MIDDLE_RIGHT);
    m.mouse = GetMousePosition();
    m.mouseMoved = dist(m.mouse, lastMouse) > 0.5f;
    lastMouse = m.mouse;
    m.click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    return m;
}

// ------------------------------------------------------------------ main
int main(int argc, char **argv) {
    Options opt = parseArgs(argc, argv);
    const bool test = opt.autotest > 0;
    rng.seed(opt.seed);

    gAssetRoot = platformAssetRoot();
    const bool android = isAndroid();
    const bool touchUI = android || opt.touch;

    std::string dd = android ? "" : platformDataDir();
    Prefs prefs;
    prefs.path = test ? "" : dd + "settings.txt";
    if (!test) prefs.load();
    Records rec;
    rec.path = test ? "" : dd + "records.txt";
    if (!test) rec.load();

    SetTraceLogLevel(LOG_WARNING);
    // no MSAA on Android: some GPUs have no multisampled config and the window would fail
    SetConfigFlags((android ? 0 : FLAG_MSAA_4X_HINT) | FLAG_WINDOW_RESIZABLE | (test ? 0 : FLAG_VSYNC_HINT));
    InitWindow(android ? 0 : opt.w, android ? 0 : opt.h, "Street Rats");
    platformInit();
    SetExitKey(KEY_NULL);
    if (android) {  // the internal data path is only known once the activity exists
        dd = platformDataDir();
        prefs.path = dd + "settings.txt"; prefs.load();
        rec.path = dd + "records.txt"; rec.load();
    }
    if (!test) SetTargetFPS(android ? 60 : (GetMonitorRefreshRate(GetCurrentMonitor()) > 0 ? GetMonitorRefreshRate(GetCurrentMonitor()) : 60));
    if (prefs.fullscreen && !opt.windowed && !test && !android) ToggleBorderlessWindowed();

    gFont = LoadFontEx(assetPath("fonts/NotoSans-Bold.ttf").c_str(), 96, nullptr, 0);
    SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);
    Renderer rd;
    if (!rd.load()) { printf("could not load the models or shader from %s\n", gAssetRoot.c_str()); CloseWindow(); return 1; }
    if (!opt.iconDir.empty()) {  // the launcher icon: the HORNET on a dusk badge, at every Android size
        const int S = 512;
        RenderTexture2D rt = LoadRenderTexture(S, S);
        BeginTextureMode(rt);
        ClearBackground(BLANK);
        DrawRectangleGradientV(0, 0, S, S, {255, 60, 160, 255}, {40, 20, 80, 255});
        DrawCircleGradient({S / 2.f, S * 0.78f}, S * 0.55f, {255, 210, 80, 140}, {255, 210, 80, 0});
        Camera3D c{};
        c.position = {4.4f, 2.6f, 4.4f};
        c.target = {0, 0.6f, 0};
        c.up = {0, 1, 0};
        c.fovy = 36;
        c.projection = CAMERA_PERSPECTIVE;
        SetShaderValue(rd.lit, rd.locCam, &c.position, SHADER_UNIFORM_VEC3);
        BeginMode3D(c);
        Car show;
        show.spec = SPECS[2];
        show.yaw = 0.35f;
        rd.drawCar(show, 0);
        EndMode3D();
        EndTextureMode();
        Image im = LoadImageFromTexture(rt.texture);
        ImageFlipVertical(&im);
        const char *dirs[5] = {"mipmap-mdpi", "mipmap-hdpi", "mipmap-xhdpi", "mipmap-xxhdpi", "mipmap-xxxhdpi"};
        const int sizes[5] = {48, 72, 96, 144, 192};
        for (int i = 0; i < 5; i++) {
            Image s = ImageCopy(im);
            ImageResize(&s, sizes[i], sizes[i]);
            std::string d = opt.iconDir + "/" + dirs[i];
            MakeDirectory(d.c_str());
            ExportImage(s, (d + "/ic_launcher.png").c_str());
            UnloadImage(s);
        }
        ExportImage(im, (opt.iconDir + "/../icon-512.png").c_str());  // outside res/: aapt allows only folders there
        UnloadImage(im);
        UnloadRenderTexture(rt);
        rd.unload();
        CloseWindow();
        printf("icons written to %s\n", opt.iconDir.c_str());
        return 0;
    }
    Audio audio;
    audio.load();
    audio.master = prefs.volume / 10.f;

    Game game;   // the race you drive
    Game demo;   // the race running behind the menu
    game.init();
    demo.init();
    demo.set.cops = false;
    demo.set.rivals = 3;
    demo.newRace();

    Menu menu;
    enum { ST_MENU, ST_RACE } state = test ? ST_RACE : ST_MENU;
    bool paused = false, snapCam = true, newBestLap = false, newBestScore = false, recorded = false;
    float steerKey = 0;
    TouchControls touch;
    CarInput touchIn;
    Vector2 lastMouse = GetMousePosition();
    auto startRace = [&]() {
        game.set = prefs.race;
        if (test) {
            game.set.cops = opt.cops;
            if (opt.laps > 0) game.set.laps = opt.laps;
            if (opt.car >= 0) game.set.car = opt.car % M_COUNT;
        }
        game.newRace();
        state = ST_RACE; paused = false; snapCam = true; recorded = false; newBestLap = newBestScore = false;
        menu.sel = 0;
    };
    if (test) startRace();

    // ---- autotest bookkeeping
    struct Stats {
        int races = 0, finishes = 0, wins = 0, busts = 0, pursuits = 0, escapes = 0, nearMisses = 0, nitroUses = 0;
        int places[5] = {}, frames = 0, wallHits = 0;
        long long drift = 0;
        float bestLap = 0, worstLap = 0, simT = 0, frameMs = 0, maxFrameMs = 0;
        bool nanFail = false, wallFail = false, stallFail = false, lapFail = false, slowFail = false;
        std::string why;
    } st;
    std::vector<float> lastProgress(16, -1e9f), progressT(16, 0);
    float nextShot = 4, raceStartSim = 0;
    int shotN = 0;
    auto shot = [&](const std::string &name) {
        if (opt.shots.empty()) return;
        Image im = LoadImageFromScreen();
        ExportImage(im, (opt.shots + "/" + name).c_str());
        UnloadImage(im);
        printf("  screenshot: %s/%s\n", opt.shots.c_str(), name.c_str());
    };
    if (test && !opt.shots.empty()) {
        mkdir(opt.shots.c_str(), 0755);
        const Screen scr[4] = {SC_MAIN, SC_CAR, SC_SETTINGS, SC_HELP};
        const char *names[4] = {"menu_main.png", "menu_car.png", "menu_settings.png", "menu_help.png"};
        for (int i = 0; i < 4; i++) {
            menu.go(scr[i]);
            if (scr[i] == SC_CAR) menu.sel = 2;
            for (int f = 0; f < 30; f++) {
                demo.update(1 / 60.f, CarInput(), true);
                const Car *lead = &demo.cars[0];
                for (auto &c : demo.cars) if (c.isRacer() && c.place == 1) lead = &c;
                rd.followCar(*lead, demo.tr, 0, 1 / 60.f, f == 0 && i == 0);
                BeginDrawing();
                ClearBackground(BLACK);
                rd.draw(demo, false);
                MenuInput none;
                menu.main(none, prefs, rec, rd, true);
                EndDrawing();
            }
            shot(names[i]);
        }
        menu.go(SC_MAIN);
    }
    bool pauseShot = false;
    if (test) printf("autotest: %.0f s simulated, seed %u, cops %d, laps %d, car %s\n", opt.autotest, opt.seed, game.set.cops,
                     game.set.laps, SPECS[game.set.car].name);

    bool quit = false;
    while (!quit && !WindowShouldClose()) {
        double frameStart = GetTime();
        float dt = test ? 1 / 60.f : std::min(GetFrameTime(), 1 / 20.f);
        if (IsKeyPressed(KEY_F11)) { ToggleBorderlessWindowed(); prefs.fullscreen = !prefs.fullscreen; prefs.save(); }
        if (IsKeyPressed(KEY_F12)) TakeScreenshot("street_rats_shot.png");
        MenuInput mi = readMenu(lastMouse);

        // ---------------- update
        if (state == ST_MENU) {
            demo.update(dt, CarInput(), true);
            if (demo.phase == P_RESULTS || demo.raceT > 200) demo.newRace();
            // follow whoever leads the background race
            const Car *lead = &demo.cars[0];
            for (auto &c : demo.cars) if (c.isRacer() && c.place == 1) lead = &c;
            rd.followCar(*lead, demo.tr, 0, dt, snapCam);
            snapCam = false;
        } else {
            bool pauseKey = IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P) || IsKeyPressed(KEY_BACK) ||
                            (IsGamepadAvailable(0) && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT)) || platformInBackground();
            if (touchUI && !paused && game.phase != P_RESULTS) {
                if (test) {  // the bot presses the on-screen buttons like a thumb would
                    touch.layout();
                    touch.useFake = true;
                    touch.fake.clear();
                    CarInput b = game.phase == P_COUNTDOWN ? CarInput{} : aiDrive(game.player(), game.tr, game.cars, nullptr, dt);
                    static float tapT = 0;
                    tapT = fmodf(tapT + dt, 0.15f);
                    auto ctr = [](Rectangle r) { return Vector2{r.x + r.width / 2, r.y + r.height / 2}; };
                    if (fabsf(b.steer) > 0.08f && tapT < fabsf(b.steer) * 0.15f) touch.fake.push_back(ctr(b.steer > 0 ? touch.right : touch.left));
                    if (b.brake > 0.3f) touch.fake.push_back(ctr(touch.brake));
                    if (b.handbrake) touch.fake.push_back(ctr(touch.drift));
                    if (b.nitro) touch.fake.push_back(ctr(touch.nitro));
                }
                CarInput t = touch.read(dt);
                if (touch.pausePressed) pauseKey = true;
                touchIn = t;
            }
            if (!paused && pauseKey && game.phase != P_RESULTS && !test) { paused = true; menu.sel = 0; mi = MenuInput(); }
            if (!paused) {
                CarInput in = readDriving(dt, steerKey);
                if (touchUI && (android || test || GetTouchPointCount() > 0)) {  // touch drives; keys still work on a desktop
                    in.steer = fabsf(in.steer) > fabsf(touchIn.steer) ? in.steer : touchIn.steer;
                    in.throttle = std::max(in.throttle, touchIn.throttle) * (touchIn.brake > 0 ? 0.f : 1.f);
                    in.brake = std::max(in.brake, touchIn.brake);
                    in.handbrake = in.handbrake || touchIn.handbrake;
                    in.nitro = in.nitro || touchIn.nitro;
                }
                if ((IsKeyPressed(KEY_R) || (IsGamepadAvailable(0) && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_UP))) && game.phase == P_RACE)
                    game.resetCar(game.player());
                if (test && !touchUI) {
                    Car &pl = game.player();
                    pl.aiDrifter = true;
                    in = game.phase == P_COUNTDOWN ? CarInput{1, 0, 0, false, false} : aiDrive(pl, game.tr, game.cars, nullptr, dt);
                    if (opt.keys) {  // drive like a keyboard: every control is on or off
                        // tap the key like a person: held for |steer| of each 0.15 s
                        static float tapT = 0;
                        tapT = fmodf(tapT + dt, 0.15f);
                        float k = fabsf(in.steer) > 0.08f && tapT < fabsf(in.steer) * 0.15f ? signf(in.steer) : 0.f;
                        static float botSteer = 0;  // its own filter: readDriving() already moved steerKey this frame
                        in.steer = keySteer(k, botSteer, dt);
                        in.throttle = in.throttle > 0.5f ? 1.f : 0.f;
                        in.brake = in.brake > 0.3f ? 1.f : 0.f;
                    }
                }
                if (test && touchUI) game.player().aiDrifter = true;
                game.update(dt, in, false);
                if (test) {  // the bot's input must be what the game used
                    if (game.ev.nitroStart) st.nitroUses++;
                }
            }
            rd.followCar(game.player(), game.tr, game.shake, paused ? 0 : dt, snapCam);
            snapCam = false;
            if (game.phase == P_RESULTS && !recorded && !test) {
                recorded = true;
                Car &pl = game.player();
                rec.races++;
                if (pl.finished && pl.place == 1) rec.wins++;
                if (pl.bestLap > 0 && (rec.bestLap == 0 || pl.bestLap < rec.bestLap)) { rec.bestLap = pl.bestLap; newBestLap = true; }
                if (game.score > rec.bestScore) { rec.bestScore = game.score; newBestScore = true; }
                rec.save();
                menu.sel = 0;
            }
        }
        audio.master = prefs.volume / 10.f;
        audio.update(state == ST_RACE ? game : demo, dt, state == ST_RACE, paused || (state == ST_RACE && game.phase == P_RESULTS));

        // ---------------- draw
        BeginDrawing();
        ClearBackground(BLACK);
        if (state == ST_MENU) {
            rd.draw(demo, false);
            MenuAct a = menu.main(mi, prefs, rec, rd, true);
            if (mi.confirm || mi.click || mi.up || mi.down || mi.left || mi.right) audio.click();
            if (a == MA_START) startRace();
            if (a == MA_QUIT) quit = true;
            if (a == MA_FULLSCREEN) ToggleBorderlessWindowed();
        } else {
            rd.draw(game, false);
            if (game.phase != P_RESULTS) drawHUD(game, touchUI);
            if (touchUI && !paused && game.phase != P_RESULTS) touch.draw(game.player(), game.phase == P_COUNTDOWN);
            if (paused) {
                MenuAct a = menu.pause(mi, game);
                if (mi.confirm || mi.click || mi.up || mi.down) audio.click();
                if (a == MA_RESUME) paused = false;
                if (a == MA_RESTART) startRace();
                if (a == MA_TO_MENU) { state = ST_MENU; paused = false; menu.go(SC_MAIN); snapCam = true; }
            } else if (game.phase == P_RESULTS) {
                MenuAct a = menu.results(mi, game, newBestLap, newBestScore);
                if (mi.confirm || mi.click || mi.up || mi.down) audio.click();
                if (a == MA_RESTART) startRace();
                if (a == MA_TO_MENU) { state = ST_MENU; menu.go(SC_MAIN); snapCam = true; }
            }
        }
        EndDrawing();

        // ---------------- autotest
        if (test) {
            st.frames++;
            st.simT += dt;
            float ms = (float)((GetTime() - frameStart) * 1000);
            st.frameMs += ms;
            if (st.frames > 30) st.maxFrameMs = std::max(st.maxFrameMs, ms);
            const float L = game.tr.length;
            for (size_t i = 0; i < game.cars.size(); i++) {
                Car &c = game.cars[i];
                if (!finite2(c.p) || !finite2(c.v) || !std::isfinite(c.yaw)) {
                    if (!st.nanFail) printf("  FAIL: car %zu has a non-finite position\n", i);
                    st.nanFail = true;
                }
                if (fabsf(c.lat) > WALL + 0.3f) {
                    if (!st.wallFail) printf("  FAIL: car %zu (%s) is %.1f from the centre line, past the barrier\n", i, c.name.c_str(), c.lat);
                    st.wallFail = true;
                }
                if (c.isRacer() && game.phase == P_RACE && !c.finished) {
                    float d = c.raceDist(L);
                    if (d > lastProgress[i] + 5) { lastProgress[i] = d; progressT[i] = 0; }
                    else progressT[i] += dt;
                    if (progressT[i] > 20 && !st.stallFail) {
                        printf("  FAIL: %s made no progress for 20 s at s=%.0f lat=%.1f speed %.1f\n", c.name.c_str(), c.s, c.lat, c.speed());
                        st.stallFail = true;
                    }
                }
            }
            if (getenv("SR_TRACE") && st.frames % 30 == 0) {
                Car &q = game.player();
                printf("  t %.1f s %.0f lat %.1f v %.1f yaw %.2f steer %.2f thr %.0f brk %.0f hb %d drift %d\n", st.simT, q.s, q.lat, q.fwdSpeed(), q.yaw,
                       game.lastPlayerIn.steer, game.lastPlayerIn.throttle, game.lastPlayerIn.brake, game.lastPlayerIn.handbrake, q.drifting);
            }
            if (game.player().impact > 6) st.wallHits++;
            if (game.ev.pursuitE) st.pursuits++;
            if (game.ev.escapedE) st.escapes++;
            if (game.ev.nearMiss) st.nearMisses++;
            if (!opt.shots.empty() && st.simT >= nextShot && game.phase != P_RESULTS) {
                char b[64];
                snprintf(b, sizeof b, "race%d_%02d_%s.png", st.races + 1, shotN++, game.pursuit ? "pursuit" : "race");
                shot(b);
                nextShot = st.simT + std::max(6.f, opt.autotest / 14);
            }
            if (!pauseShot && game.phase == P_RACE && game.raceT > 20 && !opt.shots.empty()) {
                paused = true;
                BeginDrawing();
                ClearBackground(BLACK);
                rd.draw(game, false);
                drawHUD(game, touchUI);
                MenuInput none;
                menu.pause(none, game);
                EndDrawing();
                shot("pause.png");
                paused = false; pauseShot = true;
            }
            if (game.phase == P_RACE && game.raceT > 300 && !st.slowFail) {
                printf("  FAIL: race still running after 300 s\n");
                st.slowFail = true;
            }
            if (game.phase == P_RESULTS && game.phaseT > 1.0f) {
                Car &pl = game.player();
                st.races++;
                bool busted = game.bust >= 1;
                if (busted) st.busts++;
                if (pl.finished) { st.finishes++; st.places[std::min(4, pl.place)]++; if (pl.place == 1) st.wins++; }
                st.drift += game.driftTotal;
                for (auto &c : game.cars) {
                    if (!c.isRacer() || c.bestLap <= 0) continue;
                    if (st.bestLap == 0 || c.bestLap < st.bestLap) st.bestLap = c.bestLap;
                    st.worstLap = std::max(st.worstLap, c.bestLap);
                    if (c.bestLap < 12.f && !st.lapFail) { printf("  FAIL: %s lapped in %.1f s (impossible)\n", c.name.c_str(), c.bestLap); st.lapFail = true; }
                }
                printf("  race %d: %s, %s, time %s, best lap %s, score %lld (drift %lld, near %d, escapes %d), heat max %.1f\n", st.races,
                       busted ? "BUSTED" : pl.finished ? ordinal(pl.place) : "DNF", SPECS[game.set.car].name, lapTime(game.raceT).c_str(),
                       lapTime(pl.bestLap).c_str(), game.score, game.driftTotal, game.nearMisses, game.escapes, game.maxHeat);
                if (st.races == 1) shot("results.png");
                raceStartSim = st.simT;
                (void)raceStartSim;
                std::fill(lastProgress.begin(), lastProgress.end(), -1e9f);
                std::fill(progressT.begin(), progressT.end(), 0.f);
                if (opt.car < 0) prefs.race.car = (prefs.race.car + 1) % M_COUNT;  // try every car
                startRace();
            }
            if (st.simT >= opt.autotest || st.nanFail) quit = true;
        }
    }

    if (test) {
        bool fail = st.nanFail || st.wallFail || st.stallFail || st.lapFail || st.slowFail || st.races == 0;
        printf("autotest result: %s\n", fail ? "FAIL" : "PASS");
        printf("  simulated %.0f s over %d frames, avg frame %.2f ms, worst %.1f ms\n", st.simT, st.frames, st.frameMs / std::max(1, st.frames), st.maxFrameMs);
        printf("  races %d, finished %d (1st %d, 2nd %d, 3rd %d, 4th %d), busted %d\n", st.races, st.finishes, st.places[1], st.places[2],
               st.places[3], st.places[4], st.busts);
        printf("  laps: best %s, slowest best-lap %s; pursuits %d, escapes %d, near misses %d, nitro uses %d, drift pts %lld, hard wall hits %d\n",
               lapTime(st.bestLap).c_str(), lapTime(st.worstLap).c_str(), st.pursuits, st.escapes, st.nearMisses, st.nitroUses, st.drift, st.wallHits);
        printf("  audio device: %s\n", audio.ok ? "ok" : "none");
        audio.unload();
        rd.unload();
        CloseWindow();
        return fail ? 2 : 0;
    }
    prefs.save();
    audio.unload();
    rd.unload();
    UnloadFont(gFont);
    CloseWindow();
    return 0;
}
