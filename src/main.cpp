// Street Rats: entry point.
//
//   ./street_rats                          play
//   ./street_rats --autotest 300 [--seed N] [--shots DIR] [--no-cops] [--laps N] [--car N] [--track N]
//        a bot drives the player car through races back to back and prints a report
//   ./street_rats --gallery DIR            contact sheets of every car and a look at every track
//   ./street_rats --bench                  lap times of every car on every track (no window drawing)
#include <sys/stat.h>

#include <cstring>

#include "audio.hpp"
#include "demo.hpp"
#include "platform.hpp"
#include "plugins.hpp"
#include "touch.hpp"
#include "ui.hpp"

static std::string gAssetRoot;
std::string assetPath(const std::string &rel) { return gAssetRoot + rel; }

struct Options {
    float autotest = 0;
    unsigned seed = 1;
    std::string shots, gallery, record;
    bool cops = true, windowed = false, keys = false, touch = false, bench = false, checkPlugins = false;
    std::vector<std::string> pluginDirs;
    std::string iconDir;
    int laps = 0, car = -1, track = -1, ai = -1, diff = -1, rivals = -1, traffic = -1, w = 1280, h = 720;
};

static Options parseArgs(int argc, char **argv) {
    Options o;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        bool more = i + 1 < argc;
        if (a == "--autotest" && more) o.autotest = (float)atof(argv[++i]);
        else if (a == "--seed" && more) o.seed = (unsigned)atoi(argv[++i]);
        else if (a == "--shots" && more) o.shots = argv[++i];
        else if (a == "--gallery" && more) o.gallery = argv[++i];
        else if (a == "--bench") o.bench = true;
        else if (a == "--record" && more) o.record = argv[++i];
        else if (a == "--no-cops") o.cops = false;
        else if (a == "--keys") o.keys = true;
        else if (a == "--touch") o.touch = true;
        else if (a == "--make-icons" && more) o.iconDir = argv[++i];
        else if (a == "--laps" && more) o.laps = atoi(argv[++i]);
        else if (a == "--car" && more) o.car = atoi(argv[++i]);
        else if (a == "--track" && more) o.track = atoi(argv[++i]);
        else if (a == "--ai" && more) o.ai = atoi(argv[++i]);
        else if (a == "--diff" && more) o.diff = atoi(argv[++i]) - 1;
        else if (a == "--rivals" && more) o.rivals = atoi(argv[++i]);
        else if (a == "--traffic" && more) o.traffic = atoi(argv[++i]);
        else if (a == "--plugins" && more) { std::string d = argv[++i]; if (!d.empty() && d.back() != '/') d += '/'; o.pluginDirs.push_back(d); }
        else if (a == "--check-plugins") o.checkPlugins = true;
        else if (a == "--windowed") o.windowed = true;
        else if (a == "--size" && more) sscanf(argv[++i], "%dx%d", &o.w, &o.h);
        else {
            printf("street_rats [--windowed] [--size WxH]\n"
                   "  [--autotest SECONDS [--seed N] [--shots DIR] [--no-cops] [--keys] [--touch] [--laps N]\n"
                   "     [--car 0-%d] [--track 0-%d] [--ai 1-10] [--diff 1-5] [--rivals 0-5] [--traffic 0-2]]\n"
                   "  [--gallery DIR] [--bench] [--record OUT.mp4] [--make-icons DIR]\n"
                   "  [--plugins DIR] (more than once is fine)  [--check-plugins]\n",
                   numCars() - 1, numTracks() - 1);
            exit(a == "--help" ? 0 : 1);
        }
    }
    return o;
}

static void ensureDir(const std::string &d) { makeDir(d); }

static Camera3D orbitCam(float yawDeg, float elev, float distance, Vector3 target, float fovy) {
    Camera3D c{};
    float y = yawDeg * DEG2RAD;
    c.position = {target.x + sinf(y) * distance * cosf(elev), target.y + distance * sinf(elev), target.z + cosf(y) * distance * cosf(elev)};
    c.target = target;
    c.up = {0, 1, 0};
    c.fovy = fovy;
    c.projection = CAMERA_PERSPECTIVE;
    return c;
}

// ------------------------------------------------------------------ gallery: pictures to check the art
static void gallery(Renderer &rd, const std::string &dir) {
    ensureDir(dir);
    const int CW = 400, CH = 280, COLS = 5, ROWS = (M_COUNT + COLS - 1) / COLS;
    RenderTexture2D cell = LoadRenderTexture(CW, CH);
    RenderTexture2D sheet = LoadRenderTexture(CW * COLS, CH * ROWS);
    const char *names[M_COUNT] = {"RAT ROD (kenney)", "BANDIT (kenney)", "HORNET (kenney)", "PHANTOM (kenney)", "ALLEY CAT (kenney)",
                                  "KAZE R", "TAIYO", "KITSUNE", "HACHI", "RONIN", "MOCHI", "STURM 9", "STURM RS", "OBSIDIAN", "HALO X",
                                  "sedan", "van", "taxi", "pickup", "police"};
    struct View { const char *file; float yaw, elev; } views[3] = {{"cars_front.png", 40, 0.32f}, {"cars_rear.png", 220, 0.30f}, {"cars_side.png", 90, 0.08f}};
    for (auto &v : views) {
        BeginTextureMode(sheet);
        ClearBackground({24, 20, 40, 255});
        EndTextureMode();
        for (int m = 0; m < M_COUNT; m++) {
            Car c;
            c.spec = CARS[0];
            c.spec.model = m;
            c.paint = defaultPaint(m);
            if (m == M_POLICE) c.paint = {24, 26, 34, 255};
            c.yaw = 0;
            const ModelGeom &g = modelGeom(m);
            Camera3D cam = orbitCam(v.yaw, v.elev, 6.4f, {0, g.height * 0.42f, 0}, 34);
            BeginTextureMode(cell);
            ClearBackground({58, 50, 84, 255});
            BeginMode3D(cam);
            DrawPlane({0, -0.01f, 0}, {8, 8}, {84, 78, 104, 255});
            rd.drawShowroomCar(c, cam.position);
            EndMode3D();
            DrawText(names[m], 8, 8, 20, RAYWHITE);
            EndTextureMode();
            BeginTextureMode(sheet);
            int x = (m % COLS) * CW, y = (m / COLS) * CH;
            DrawTextureRec(cell.texture, {0, 0, (float)CW, (float)-CH}, {(float)x, (float)y}, WHITE);
            DrawRectangleLines(x, y, CW, CH, {0, 0, 0, 255});
            EndTextureMode();
        }
        Image im = LoadImageFromTexture(sheet.texture);
        ImageFlipVertical(&im);
        ExportImage(im, (dir + "/" + v.file).c_str());
        UnloadImage(im);
        printf("gallery: %s/%s\n", dir.c_str(), v.file);
    }
    // tracks: the chase camera in a demo race, and a high view over the scenery
    for (int t = 0; t < numTracks(); t++) {
        Game g;
        g.menuDemo = true;
        g.set.track = t;
        g.set.rivals = 5;
        g.set.cops = true;
        g.set.traffic = TR_TWOWAY;
        g.newRace();
        rd.camMode = CAM_CHASE;
        for (int f = 0; f < 60 * 9; f++) {
            g.update(1 / 60.f, CarInput(), true);
            g.focus = 0;
            rd.followCar(g.cars[0], g.tr, 0, 1 / 60.f, f == 0);
        }
        auto grab = [&](const std::string &name) {
            BeginDrawing();
            ClearBackground(BLACK);
            rd.draw(g, false, 1 / 60.f);
            EndDrawing();
            Image im = LoadImageFromScreen();
            ExportImage(im, (dir + "/" + name).c_str());
            UnloadImage(im);
            printf("gallery: %s/%s\n", dir.c_str(), name.c_str());
        };
        grab("track" + std::to_string(t) + "_chase.png");
        // a high orbit over the middle of the track
        Vector3 mid = {(g.tr.minX + g.tr.maxX) / 2, 0, (g.tr.minZ + g.tr.maxZ) / 2};
        float ext = std::max(g.tr.maxX - g.tr.minX, g.tr.maxZ - g.tr.minZ);
        rd.cam = orbitCam(30, 0.62f, ext * 0.95f, mid, 50);
        grab("track" + std::to_string(t) + "_high.png");
        // low, near the start line, looking along the road (scenery at eye level)
        Vector2 s0 = g.tr.pointAt(g.tr.length * 0.15f), tt = g.tr.tangentAt(g.tr.length * 0.15f);
        rd.cam.position = {s0.x, 2.2f, s0.y};
        rd.cam.target = {s0.x + tt.x * 20, 1.5f, s0.y + tt.y * 20};
        rd.cam.fovy = 62;
        grab("track" + std::to_string(t) + "_road.png");
    }
    UnloadRenderTexture(cell);
    UnloadRenderTexture(sheet);
}

// ------------------------------------------------------------------ bench: every car, every track, a bot alone
static void bench() {
    printf("%-10s %4s %-3s", "car", "PI", "cls");
    for (int t = 0; t < numTracks(); t++) printf(" %10.10s", TRACKS[t].name);
    printf("\n");
    for (int ci = 0; ci < numCars(); ci++) {
        printf("%-10s %4d %-3s", CARS[ci].name, perfIndex(CARS[ci]), perfClass(perfIndex(CARS[ci])));
        for (int t = 0; t < numTracks(); t++) {
            Game g;
            g.set.track = t; g.set.car = ci; g.set.rivals = 0; g.set.cops = false; g.set.traffic = TR_OFF; g.set.laps = 3;
            g.newRace();
            Car &pl = g.player();
            pl.aiDrifter = false;
            float simT = 0;
            int walls = 0;
            while (g.phase != P_RESULTS && simT < 600) {
                CarInput in = g.phase == P_COUNTDOWN ? CarInput{1, 0, 0, false, false} : aiDrive(pl, g.tr, g.cars, nullptr, 1 / 60.f, g.set.laps);
                g.update(1 / 60.f, in, false);
                if (pl.impact > 6) walls++;
                simT += 1 / 60.f;
            }
            printf(" %7s%s%2d", lapTime(pl.bestLap).c_str(), walls ? "w" : " ", std::min(99, walls));
        }
        printf("\n");
        fflush(stdout);
    }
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
    // Plugins load before the settings, so a saved plugin car or track is still valid. The autotest and
    // the bench only see plugin folders named with --plugins, so their results stay comparable.
    auto startPlugins = [&](const std::string &dataDir) {
        std::vector<std::string> dirs = opt.pluginDirs;
        bool clean = test || opt.bench || opt.checkPlugins;
        if (!clean || (opt.checkPlugins && dirs.empty())) {
            if (!android) dirs.push_back(std::string(GetApplicationDirectory()) + "plugins/");
            dirs.push_back(dataDir + "plugins/");
        }
        loadPlugins(dirs, test || opt.bench ? "" : dataDir + "plugins_off.txt");
    };
    if (!android) startPlugins(dd);
    if (opt.checkPlugins) return printPluginReport() > 0 ? 1 : 0;
    if (opt.bench) { bench(); return 0; }

    Prefs prefs;
    prefs.path = test ? "" : dd + "settings.txt";
    if (!test) prefs.load();
    Records rec;
    rec.path = test ? "" : dd + "records.txt";
    if (!test) rec.load();

    SetTraceLogLevel(LOG_WARNING);
    // no MSAA on Android: some GPUs have no multisampled config and the window would fail
    unsigned flags = (android ? 0 : FLAG_MSAA_4X_HINT) | FLAG_WINDOW_RESIZABLE | (test || !opt.gallery.empty() ? 0 : FLAG_VSYNC_HINT);
    // SR_HIDDEN_WINDOW=1: tests and recordings on a locked screen. X11 never reports a new window as visible behind a
    // lock screen and GLFW waits for that forever; a hidden window skips the wait and still renders.
    if ((test || !opt.record.empty() || !opt.gallery.empty()) && getenv("SR_HIDDEN_WINDOW")) flags |= FLAG_WINDOW_HIDDEN;
    SetConfigFlags(flags);
    InitWindow(android ? 0 : opt.w, android ? 0 : opt.h, "Street Rats");
    platformInit();
    SetExitKey(KEY_NULL);
    if (android) {  // the internal data path is only known once the activity exists
        dd = platformDataDir();
        startPlugins(dd);
        prefs.path = dd + "settings.txt"; prefs.load();
        rec.path = dd + "records.txt"; rec.load();
    }
    if (!test) SetTargetFPS(android ? 60 : (GetMonitorRefreshRate(GetCurrentMonitor()) > 0 ? GetMonitorRefreshRate(GetCurrentMonitor()) : 60));
    if (prefs.fullscreen && !opt.windowed && !test && !android && opt.gallery.empty() && opt.record.empty()) ToggleBorderlessWindowed();

    gFont = LoadFontEx(assetPath("fonts/NotoSans-Bold.ttf").c_str(), 96, nullptr, 0);
    SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);
    Renderer rd;
    if (!rd.load()) { printf("could not load the models or shader from %s\n", gAssetRoot.c_str()); CloseWindow(); return 1; }
    if (!opt.gallery.empty()) {
        gallery(rd, opt.gallery);
        rd.unload();
        UnloadFont(gFont);
        CloseWindow();
        return 0;
    }
    if (!opt.iconDir.empty()) {  // the launcher icon: the HORNET on a dusk badge, at every Android size
        const int S = 512;
        RenderTexture2D rt = LoadRenderTexture(S, S);
        BeginTextureMode(rt);
        ClearBackground(BLANK);
        DrawRectangleGradientV(0, 0, S, S, {255, 60, 160, 255}, {40, 20, 80, 255});
        DrawCircleGradient({S / 2.f, S * 0.78f}, S * 0.55f, {255, 210, 80, 140}, {255, 210, 80, 0});
        Camera3D c = orbitCam(45, 0.4f, 6.2f, {0, 0.6f, 0}, 36);
        BeginMode3D(c);
        Car show;
        show.spec = CARS[2];
        show.yaw = 0.35f;
        rd.drawShowroomCar(show, c.position);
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
    gInput.init();
    gInput.rumbleOn = prefs.rumble;
    if (!opt.record.empty()) {  // the trailer
        int rc = runDemoVideo(rd, audio, opt.record);
        audio.unload();
        rd.unload();
        UnloadFont(gFont);
        CloseWindow();
        return rc;
    }
    rd.camMode = prefs.camera;

    if (test) {
        if (opt.track >= 0) prefs.race.track = opt.track % numTracks();
        if (opt.car >= 0) prefs.race.car = opt.car % numCars();
        if (opt.ai > 0) prefs.race.ai = std::max(1, std::min(10, opt.ai));
        if (opt.diff >= 0) prefs.race.diff = std::max(0, std::min(numDiffs() - 1, opt.diff));
        if (opt.rivals >= 0) prefs.race.rivals = std::min(5, opt.rivals);
        if (opt.traffic >= 0) prefs.race.traffic = std::min(2, opt.traffic);
    }

    Game game;  // the race you drive
    Game demo;  // the race running behind the menu
    demo.menuDemo = true;
    auto demoRace = [&](int track) {
        demo.set.track = track;
        demo.set.cops = false;
        demo.set.rivals = 5;
        demo.set.ai = 7;
        demo.set.traffic = TR_TWOWAY;
        demo.set.driveLeft = prefs.race.driveLeft;
        demo.newRace();
        for (int i = 0; i < 60 * 6; i++) demo.update(1 / 60.f, CarInput(), true);  // open on racing, not on the grid
    };
    demoRace(prefs.race.track);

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
        }
        game.newRace();
        state = ST_RACE; paused = false; snapCam = true; recorded = false; newBestLap = newBestScore = false;
        menu.sel = 0;
        rd.lookBack = false;
    };
    if (test) startRace();

    // ---- autotest bookkeeping
    struct Stats {
        int races = 0, finishes = 0, wins = 0, busts = 0, pursuits = 0, escapes = 0, nearMisses = 0, oncoming = 0, nitroUses = 0;
        int places[7] = {}, frames = 0, wallHits = 0, crashes = 0;
        long long drift = 0;
        float simT = 0, frameMs = 0, maxFrameMs = 0;
        bool nanFail = false, wallFail = false, stallFail = false, lapFail = false, slowFail = false;
    } st;
    std::vector<float> lastProgress(64, -1e9f), progressT(64, 0);
    float nextShot = 4;
    int shotN = 0;
    auto shot = [&](const std::string &name) {
        if (opt.shots.empty()) return;
        Image im = LoadImageFromScreen();
        ExportImage(im, (opt.shots + "/" + name).c_str());
        UnloadImage(im);
        printf("  screenshot: %s/%s\n", opt.shots.c_str(), name.c_str());
    };
    auto leaderOf = [](const Game &g) {
        int lead = 0;
        for (size_t i = 0; i < g.cars.size(); i++)
            if (g.cars[i].isRacer() && g.cars[i].place == 1) lead = (int)i;
        return lead;
    };
    if (test && !opt.shots.empty()) {
        ensureDir(opt.shots);
        const Screen scr[6] = {SC_MAIN, SC_TRACK, SC_CAR, SC_SETUP, SC_OPTIONS, SC_HELP};
        const char *names[6] = {"menu_main.png", "menu_track.png", "menu_car.png", "menu_setup.png", "menu_options.png", "menu_help.png"};
        for (int i = 0; i < 6; i++) {
            menu.go(scr[i]);
            if (scr[i] == SC_CAR) menu.sel = 9;
            if (scr[i] == SC_TRACK) menu.sel = 1;
            for (int f = 0; f < 40; f++) {
                if (menu.previewTrack >= 0 && menu.previewTrack != demo.tr.id) { demoRace(menu.previewTrack); snapCam = true; }
                demo.update(1 / 60.f, CarInput(), true);
                demo.focus = leaderOf(demo);
                rd.followCar(demo.cars[demo.focus], demo.tr, 0, 1 / 60.f, snapCam);
                snapCam = false;
                BeginDrawing();
                ClearBackground(BLACK);
                rd.draw(demo, false);
                MenuInput none;
                none.mouse = {-100, -100};
                menu.main(none, prefs, rec, rd, true);
                EndDrawing();
            }
            shot(names[i]);
        }
        menu.go(SC_MAIN);
    }
    bool pauseShot = false;
    if (test)
        printf("autotest: %.0f s simulated, seed %u, cops %d, laps %d, track %s, car %s, ai %d, difficulty %s, rivals %d, traffic %d\n", opt.autotest, opt.seed,
               game.set.cops, game.set.laps, TRACKS[game.set.track].name, CARS[game.set.car].name, game.set.ai, game.D().name, game.set.rivals, game.set.traffic);

    bool quit = false;
    while (!quit && !WindowShouldClose()) {
        double frameStart = GetTime();
        float dt = test ? 1 / 60.f : std::min(GetFrameTime(), 1 / 20.f);
        if (IsKeyPressed(KEY_F11)) { ToggleBorderlessWindowed(); prefs.fullscreen = !prefs.fullscreen; prefs.save(); }
        if (IsKeyPressed(KEY_F12)) TakeScreenshot("street_rats_shot.png");
        gInput.update(dt);
        MenuInput mi = gInput.menu(lastMouse, dt);
        if (test) { mi = MenuInput(); mi.mouse = {-100, -100}; }
        const bool padDriving = gInput.lastDevice == DEV_PAD && gInput.pad >= 0;
        const bool touchActive = touchUI && !padDriving;

        // ---------------- update
        if (state == ST_MENU) {
            gInput.stopRumble();
            int want = menu.previewTrack >= 0 ? menu.previewTrack : prefs.race.track;
            if (want != demo.tr.id || demo.set.driveLeft != prefs.race.driveLeft) { demoRace(want); snapCam = true; }
            demo.update(dt, CarInput(), true);
            if (demo.phase == P_RESULTS || demo.raceT > 200) demoRace(want);
            // follow whoever leads the background race
            demo.focus = leaderOf(demo);
            rd.lookBack = false;
            int keepCam = rd.camMode;
            rd.camMode = CAM_CHASE;
            rd.followCar(demo.cars[demo.focus], demo.tr, 0, dt, snapCam);
            rd.camMode = keepCam;
            snapCam = false;
        } else {
            DriveExtras ex;
            CarInput in = gInput.drive(dt, steerKey, ex);
            bool pauseKey = ex.pause || platformInBackground() || gInput.padLost;
            if (touchActive && !paused && game.phase != P_RESULTS) {
                if (test) {  // the bot presses the on-screen buttons like a thumb would
                    touch.layout();
                    touch.useFake = true;
                    touch.fake.clear();
                    CarInput b = game.phase == P_COUNTDOWN ? CarInput{} : aiDrive(game.player(), game.tr, game.cars, nullptr, dt, game.set.laps);
                    static float tapT = 0;
                    tapT = fmodf(tapT + dt, 0.15f);
                    auto ctr = [](Rectangle r) { return Vector2{r.x + r.width / 2, r.y + r.height / 2}; };
                    if (fabsf(b.steer) > 0.08f && tapT < fabsf(b.steer) * 0.15f) touch.fake.push_back(ctr(b.steer > 0 ? touch.right : touch.left));
                    if (b.brake > 0.3f) touch.fake.push_back(ctr(touch.brake));
                    else if (b.throttle > 0.3f) touch.fake.push_back(ctr(touch.gas));
                    if (b.nitro) touch.fake.push_back(ctr(touch.nitro));
                }
                CarInput t = touch.read(dt);
                if (touch.pausePressed) pauseKey = true;
                touchIn = t;
            }
            if (!paused && pauseKey && game.phase != P_RESULTS && !test) {
                paused = true; menu.sel = 0; mi = MenuInput(); gInput.stopRumble();
            }
            if (!paused) {
                if (touchActive && (android || test || GetTouchPointCount() > 0)) {  // touch drives; keys still work on a desktop
                    in.steer = fabsf(in.steer) > fabsf(touchIn.steer) ? in.steer : touchIn.steer;
                    in.throttle = std::max(in.throttle, touchIn.throttle) * (touchIn.brake > 0 ? 0.f : 1.f);
                    in.brake = std::max(in.brake, touchIn.brake);
                    in.nitro = in.nitro || touchIn.nitro;
                }
                if (ex.reset && game.phase == P_RACE) game.resetCar(game.player());
                if (ex.camera) {
                    rd.camMode = (rd.camMode + 1) % CAM_COUNT;
                    prefs.camera = rd.camMode;
                    prefs.save();
                    static const char *cn[] = {"CHASE CAMERA", "FAR CAMERA", "HOOD CAMERA"};
                    gInput.toast = cn[rd.camMode];
                    gInput.toastT = 1.2f;
                    snapCam = true;
                }
                rd.lookBack = ex.lookBack && game.phase == P_RACE;
                if (test && !touchActive) {
                    Car &pl = game.player();
                    pl.aiDrifter = true;
                    in = game.phase == P_COUNTDOWN ? CarInput{1, 0, 0, false, false} : aiDrive(pl, game.tr, game.cars, nullptr, dt, game.set.laps);
                    if (opt.keys) {  // drive like a keyboard: every control is on or off
                        static float tapT = 0;
                        tapT = fmodf(tapT + dt, 0.15f);
                        float k = fabsf(in.steer) > 0.08f && tapT < fabsf(in.steer) * 0.15f ? signf(in.steer) : 0.f;
                        static float botSteer = 0;
                        in.steer = keySteer(k, botSteer, dt);
                        in.throttle = in.throttle > 0.5f ? 1.f : 0.f;
                        in.brake = in.brake > 0.3f ? 1.f : 0.f;
                    }
                }
                if (test && touchActive) game.player().aiDrifter = true;
                game.update(dt, in, false);
                if (test && game.ev.nitroStart) st.nitroUses++;

                // ---- rumble
                const Car &pl = game.player();
                const Events &e = game.ev;
                if (e.crash) gInput.rumble(1.f, 0.8f, 0.35f);
                else if (e.impact > 3) gInput.rumble(clampf(e.impact / 16, 0.2f, 1.f), clampf(e.impact / 24, 0.1f, 0.6f), 0.18f);
                if (e.beep == 2) gInput.rumble(0.35f, 0.35f, 0.18f);
                if (e.bustedE) gInput.rumble(0.8f, 0.8f, 0.6f);
                if (e.nearMiss) gInput.rumble(0.f, 0.45f, 0.12f);
                if (game.phase == P_RACE) {
                    if (pl.drifting) gInput.rumble(0.f, 0.12f + 0.25f * clampf(fabsf(pl.slip), 0, 1), 0.08f);
                    if (pl.nitroOn) gInput.rumble(0.12f, 0.22f, 0.08f);
                    if (pl.scrape > 0.05f) gInput.rumble(0.3f * pl.scrape, 0.5f * pl.scrape, 0.08f);
                }
            }
            if (paused) rd.lookBack = false;
            rd.followCar(game.player(), game.tr, game.shake, paused ? 0 : dt, snapCam);
            snapCam = false;
            if (game.phase == P_RESULTS && !recorded && !test) {
                recorded = true;
                gInput.stopRumble();
                Car &pl = game.player();
                int tid = game.tr.id;
                rec.races++;
                if (pl.finished && pl.place == 1) rec.wins++;
                if (pl.bestLap > 0 && (rec.bestLap[tid] == 0 || pl.bestLap < rec.bestLap[tid])) {
                    rec.bestLap[tid] = pl.bestLap;
                    rec.bestLapCar[tid] = CARS[game.set.car].name;
                    newBestLap = true;
                }
                if (game.score > rec.bestScore) { rec.bestScore = game.score; newBestScore = true; }
                rec.save();
                menu.sel = 0;
            }
        }
        audio.master = prefs.volume / 10.f;
        bool showroom = state == ST_MENU && menu.screen == SC_CAR;
        audio.showroomFrame = showroom;
        audio.update(state == ST_RACE ? game : demo, dt, state == ST_RACE, paused || (state == ST_RACE && game.phase == P_RESULTS));
        if (showroom) audio.showroom(menu.sel, dt);

        // ---------------- draw
        BeginDrawing();
        ClearBackground(BLACK);
        bool moved = mi.up || mi.down || mi.left || mi.right || mi.prevTab || mi.nextTab;
        if (state == ST_MENU) {
            rd.draw(demo, false, dt);
            MenuAct a = menu.main(mi, prefs, rec, rd, !android);
            if (moved) audio.uiMove();
            if (mi.confirm || mi.click) audio.uiSelect();
            else if (mi.back) audio.uiBack();
            gInput.rumbleOn = prefs.rumble;
            if (a == MA_START) startRace();
            if (a == MA_QUIT) quit = true;
            if (a == MA_FULLSCREEN) ToggleBorderlessWindowed();
        } else {
            rd.draw(game, false, paused ? 0 : dt);
            if (game.phase != P_RESULTS) drawHUD(game, touchActive);
            if (touchActive && !paused && game.phase != P_RESULTS) touch.draw(game.player(), game.phase == P_COUNTDOWN);
            if (paused) {
                MenuAct a = menu.pause(mi, game);
                if (moved) audio.uiMove();
                if (mi.confirm || mi.click) audio.uiSelect();
                if (a == MA_RESUME) paused = false;
                if (a == MA_RESTART) startRace();
                if (a == MA_TO_MENU) { state = ST_MENU; paused = false; menu.go(SC_MAIN); snapCam = true; }
            } else if (game.phase == P_RESULTS) {
                MenuAct a = menu.results(mi, game, newBestLap, newBestScore);
                if (moved) audio.uiMove();
                if (mi.confirm || mi.click) audio.uiSelect();
                if (a == MA_RESTART) startRace();
                if (a == MA_TO_MENU) { state = ST_MENU; menu.go(SC_MAIN); snapCam = true; }
            }
        }
        drawToast();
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
                if (i < lastProgress.size() && c.isRacer() && game.phase == P_RACE && !c.finished) {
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
            if (game.ev.nearMiss) { st.nearMisses++; if (game.ev.nearOncoming) st.oncoming++; }
            if (game.ev.crash) st.crashes++;
            if (!opt.shots.empty() && st.simT >= nextShot && game.phase != P_RESULTS) {
                char b[96];
                snprintf(b, sizeof b, "race%d_%02d_t%d_%s.png", st.races + 1, shotN++, game.tr.id, game.pursuit ? "pursuit" : "race");
                shot(b);
                nextShot = st.simT + std::max(6.f, opt.autotest / 14);
            }
            if (!pauseShot && game.phase == P_RACE && game.raceT > 20 && !opt.shots.empty()) {
                paused = true;
                BeginDrawing();
                ClearBackground(BLACK);
                rd.draw(game, false, 0);
                drawHUD(game, touchActive);
                MenuInput none;
                none.mouse = {-100, -100};
                menu.pause(none, game);
                EndDrawing();
                shot("pause.png");
                paused = false; pauseShot = true;
            }
            if (game.phase == P_RACE && game.raceT > 120.f * game.set.laps + 60 && !st.slowFail) {
                printf("  FAIL: race still running after %.0f s\n", game.raceT);
                st.slowFail = true;
            }
            if (game.phase == P_RESULTS && game.phaseT > 1.0f) {
                Car &pl = game.player();
                st.races++;
                bool busted = game.bust >= 1;
                if (busted) st.busts++;
                if (pl.finished) { st.finishes++; st.places[std::min(6, pl.place)]++; if (pl.place == 1) st.wins++; }
                st.drift += game.driftTotal;
                float minLap = game.tr.length / 70.f;  // faster than any car can lap
                for (auto &c : game.cars) {
                    if (!c.isRacer() || c.bestLap <= 0) continue;
                    if (c.bestLap < minLap && !st.lapFail) { printf("  FAIL: %s lapped in %.1f s (impossible)\n", c.name.c_str(), c.bestLap); st.lapFail = true; }
                }
                std::string field;
                std::vector<const Car *> order;
                for (auto &c : game.cars) if (c.isRacer()) order.push_back(&c);
                std::sort(order.begin(), order.end(), [](const Car *a, const Car *b) { return a->place < b->place; });
                for (auto *c : order) field += std::string(" ") + c->spec.name + (c->role == R_PLAYER ? "*" : "");
                printf("  race %d: %-14s %-9s %s, time %s, best lap %s, score %lld (drift %lld, near %d/%d oncoming, crashes %d, escapes %d), heat %.1f |%s\n",
                       st.races, TRACKS[game.tr.id].name, CARS[game.set.car].name, busted ? "BUSTED" : pl.finished ? ordinal(pl.place) : "DNF",
                       lapTime(game.raceT).c_str(), lapTime(pl.bestLap).c_str(), game.score, game.driftTotal, game.nearMisses, game.oncomingMisses,
                       game.crashes, game.escapes, game.maxHeat, field.c_str());
                if (st.races == 1) shot("results.png");
                std::fill(lastProgress.begin(), lastProgress.end(), -1e9f);
                std::fill(progressT.begin(), progressT.end(), 0.f);
                if (opt.car < 0) prefs.race.car = (prefs.race.car + 1) % numCars();          // try every car
                if (opt.track < 0) prefs.race.track = (prefs.race.track + 1) % numTracks();  // on every track
                startRace();
            }
            if (st.simT >= opt.autotest || st.nanFail) quit = true;
        }
    }

    if (test) {
        bool fail = st.nanFail || st.wallFail || st.stallFail || st.lapFail || st.slowFail || st.races == 0;
        printf("autotest result: %s\n", fail ? "FAIL" : "PASS");
        printf("  simulated %.0f s over %d frames, avg frame %.2f ms, worst %.1f ms\n", st.simT, st.frames, st.frameMs / std::max(1, st.frames), st.maxFrameMs);
        printf("  races %d, finished %d (1st %d, 2nd %d, 3rd %d, 4th %d, 5th %d, 6th %d), busted %d\n", st.races, st.finishes, st.places[1], st.places[2],
               st.places[3], st.places[4], st.places[5], st.places[6], st.busts);
        printf("  pursuits %d, escapes %d, near misses %d (%d oncoming), crashes %d, nitro uses %d, drift pts %lld, hard wall hits %d\n", st.pursuits,
               st.escapes, st.nearMisses, st.oncoming, st.crashes, st.nitroUses, st.drift, st.wallHits);
        printf("  audio device: %s, controller: %s\n", audio.ok ? "ok" : "none", gInput.pad >= 0 ? gInput.padName.c_str() : "none");
        gInput.shutdown();
        audio.unload();
        rd.unload();
        CloseWindow();
        return fail ? 2 : 0;
    }
    prefs.save();
    gInput.shutdown();
    audio.unload();
    rd.unload();
    UnloadFont(gFont);
    CloseWindow();
    return 0;
}
