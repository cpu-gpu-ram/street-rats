// The trailer: `street_rats --record OUT.mp4` plays a scripted tour of the game in real time (menus, then
// every track with the bot driving) and records it. Frames go to ffmpeg through a pipe; the game's own
// audio mix is tapped from raylib and saved as a WAV; ffmpeg then joins the two into a 1080p MP4.
// A thumbnail PNG is written next to it. Desktop only (needs ffmpeg on the PATH).
#include <atomic>
#include <cstdio>
#include <mutex>

#include "audio.hpp"
#include "demo.hpp"
#include "ui.hpp"
#include "rlgl.h"

namespace {

std::mutex gAudioM;
std::vector<float> gAudio;  // stereo float samples, as raylib mixes them
std::atomic<bool> gCapture{false};

void audioTap(void *buffer, unsigned int frames) {
    if (!gCapture.load()) return;
    const float *f = (const float *)buffer;
    std::lock_guard<std::mutex> lk(gAudioM);
    gAudio.insert(gAudio.end(), f, f + frames * 2);
}

// Video frames on a fixed 30 fps timeline of recorded wall-clock time: a slow frame is written twice,
// a fast one skipped, so picture and sound stay in step.
struct Recorder {
    FILE *pipe = nullptr;
    int w = 0, h = 0, fps = 30;
    long long written = 0, unique = 0;  // frames sent to ffmpeg; frames that were not repeats
    double base = 0, segStart = 0;  // recorded seconds before this segment; when this segment began
    bool on = false;

    bool open(const std::string &path) {
        w = GetRenderWidth();
        h = GetRenderHeight();
        char cmd[1024];
        snprintf(cmd, sizeof cmd,
                 "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -r %d -i - -c:v libx264 -preset ultrafast -crf 14 "
                 "-pix_fmt yuv420p '%s'",
                 w, h, fps, path.c_str());
        pipe = popen(cmd, "w");
        return pipe != nullptr;
    }
    void resume() { if (!on) { on = true; segStart = GetTime(); gCapture = true; } }
    void pause() { if (on) { base += GetTime() - segStart; on = false; gCapture = false; } }
    double seconds() const { return base + (on ? GetTime() - segStart : 0); }
    // call after drawing, before EndDrawing
    void tick() {
        if (!on || !pipe) return;
        long long due = (long long)(seconds() * fps) + 1 - written;
        if (due <= 0) return;
        rlDrawRenderBatchActive();
        unsigned char *px = rlReadScreenPixels(w, h);
        for (long long i = 0; i < due; i++) fwrite(px, 1, (size_t)w * h * 4, pipe);
        RL_FREE(px);
        written += due;
        unique++;
    }
    void close() { pause(); if (pipe) pclose(pipe); pipe = nullptr; }
};

bool writeWav(const std::string &path, const std::vector<float> &s, int rate) {
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return false;
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    uint32_t bytes = (uint32_t)(s.size() * 2);
    fwrite("RIFF", 1, 4, f); u32(36 + bytes); fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32((uint32_t)rate); u32((uint32_t)rate * 4); u16(4); u16(16);
    fwrite("data", 1, 4, f); u32(bytes);
    std::vector<int16_t> pcm(s.size());
    for (size_t i = 0; i < s.size(); i++) pcm[i] = (int16_t)(tanhf(s[i] * 1.1f) * 30000.f);  // soft limit
    fwrite(pcm.data(), 2, pcm.size(), f);
    fclose(f);
    return true;
}

void caption(const char *title, const char *sub, float t, float dur, bool top) {
    if (!title) return;
    float k = uiScale(), sh = GetScreenHeight();
    float in = clampf(t / 0.35f, 0, 1), out = clampf((dur - t) / 0.35f, 0, 1), a = std::min(in, out);
    float slide = (1 - in) * -60 * k;
    float tw = MeasureTextEx(gFont, title, 40 * k, 0.8f * k).x, sw2 = sub ? MeasureTextEx(gFont, sub, 22 * k, 0.4f * k).x : 0;
    float w = std::max(tw, sw2) + 56 * k, hgt = sub ? 92 * k : 62 * k;
    float x = 34 * k + slide, y = top ? 26 * k : sh - hgt - 36 * k;
    DrawRectangleRec({x, y, w, hgt}, fadeC(C_INK, 0.78f * a));
    DrawRectangleRec({x, y, 7 * k, hgt}, fadeC(C_PINK, a));
    text(title, x + 26 * k, y + 10 * k, 40 * k, fadeC(C_YELLOW, a));
    if (sub) text(sub, x + 27 * k, y + 56 * k, 22 * k, fadeC(C_WHITE, 0.92f * a));
}

CarInput botInput(Game &g, float dt) {
    Car &pl = g.player();
    pl.aiDrifter = true;
    if (g.phase == P_COUNTDOWN) return CarInput{1, 0, 0, false, false};
    return aiDrive(pl, g.tr, g.cars, nullptr, dt, g.set.laps);
}

}  // namespace

int runDemoVideo(Renderer &rd, Audio &audio, const std::string &outPath) {
    std::string tmp = outPath + ".parts";
    MakeDirectory(tmp.c_str());
    std::string vpath = tmp + "/video.mkv", apath = tmp + "/audio.wav", thumb = outPath.substr(0, outPath.find_last_of('.')) + "-thumbnail.png";
    SetTargetFPS(60);
    // the tap sits before raylib's master volume, so the speakers stay silent while the video gets full sound
    audio.master = 0.f;
    AttachAudioMixedProcessor(audioTap);
    Recorder rec;
    if (!rec.open(vpath)) { printf("record: could not start ffmpeg\n"); return 1; }
    printf("record: %dx%d -> %s\n", rec.w, rec.h, outPath.c_str());

    Prefs prefs;  // a private copy: the player's own settings file is never touched
    Records records;
    Menu menu;
    Game demo;
    demo.menuDemo = true;
    auto demoRace = [&](int track) {
        demo.set = RaceSettings();
        demo.set.track = track; demo.set.rivals = 5; demo.set.ai = 7; demo.set.cops = false;
        demo.newRace();
        for (int i = 0; i < 60 * 6; i++) demo.update(1 / 60.f, CarInput(), true);  // already racing
    };
    bool snap = true;

    // ---- menus over the race behind them
    auto menuShot = [&](Screen scr, int sel0, float dur, float every, int steps, const char *cap, const char *sub) {
        menu.go(scr);
        menu.sel = sel0;
        float t = 0, next = every;
        int done = 0;
        rec.resume();
        while (t < dur && !WindowShouldClose()) {
            float dt = std::min(GetFrameTime(), 1 / 20.f);
            t += dt;
            MenuInput mi;
            mi.mouse = {-100, -100};
            if (t >= next && done < steps) { mi.right = true; next += every; done++; audio.uiMove(); }
            int want = menu.previewTrack >= 0 ? menu.previewTrack : prefs.race.track;
            if (want != demo.tr.id) { demoRace(want); snap = true; }
            demo.update(dt, CarInput(), true);
            int lead = 0;
            for (size_t i = 0; i < demo.cars.size(); i++) if (demo.cars[i].isRacer() && demo.cars[i].place == 1) lead = (int)i;
            demo.focus = lead;
            rd.camMode = CAM_CHASE;
            rd.followCar(demo.cars[lead], demo.tr, 0, dt, snap);
            snap = false;
            audio.update(demo, dt, false, false);
            BeginDrawing();
            ClearBackground(BLACK);
            rd.draw(demo, false, dt);
            menu.main(mi, prefs, records, rd, true);
            caption(cap, sub, t, dur, true);
            rec.tick();
            EndDrawing();
        }
    };

    // ---- races: set up, fast-forward unrecorded to a good moment, then film
    Game game;
    struct Shot {
        int track, car;
        float skip, dur;
        const char *cap, *sub;
        bool cops = false, waitPursuit = false;
        int cam = CAM_CHASE, cam2 = -1;  // cam2: switch to it halfway
        bool thumb = false;
    };
    auto raceShot = [&](const Shot &s) {
        rec.pause();
        game.set = RaceSettings();
        game.set.track = s.track; game.set.car = s.car; game.set.rivals = 5; game.set.ai = 8; game.set.laps = 3;
        game.set.cops = s.cops; game.set.traffic = TR_TWOWAY; game.set.density = 1;
        game.newRace();
        audio.update(game, 0, true, true);  // silence while fast-forwarding
        float ff = 0;
        while (ff < s.skip || (s.waitPursuit && !game.pursuit && ff < 120)) {
            game.update(1 / 60.f, botInput(game, 1 / 60.f), false);
            ff += 1 / 60.f;
        }
        rd.camMode = s.cam;
        rd.lookBack = false;
        snap = true;
        float t = 0;
        bool thumbDone = false;
        rec.resume();
        while (t < s.dur && !WindowShouldClose()) {
            float dt = std::min(GetFrameTime(), 1 / 20.f);
            t += dt;
            if (s.cam2 >= 0 && t > s.dur / 2 && rd.camMode != s.cam2) { rd.camMode = s.cam2; snap = true; }
            game.update(dt, botInput(game, dt), false);
            rd.followCar(game.player(), game.tr, game.shake, dt, snap);
            snap = false;
            audio.update(game, dt, true, false);
            if (s.thumb && !thumbDone && t > s.dur * 0.55f) {  // the thumbnail: no HUD, big title
                thumbDone = true;
                BeginDrawing();
                ClearBackground(BLACK);
                rd.draw(game, false, 0);
                float k = uiScale(), sw = GetScreenWidth(), sh = GetScreenHeight();
                DrawRectangleGradientV(0, (int)(sh * 0.55f), (int)sw, (int)(sh * 0.45f), BLANK, fadeC(C_INK, 0.85f));
                text("STREET RATS", sw / 2 + 6 * k, sh * 0.62f + 5 * k, 150 * k, fadeC(C_CYAN, 0.9f), 1);
                text("STREET RATS", sw / 2, sh * 0.62f, 150 * k, C_PINK, 1);
                text("15 CARS  -  5 TRACKS  -  COPS  -  TWO-WAY TRAFFIC", sw / 2, sh * 0.86f, 34 * k, C_YELLOW, 1);
                rlDrawRenderBatchActive();
                Image im = LoadImageFromScreen();
                ExportImage(im, thumb.c_str());
                UnloadImage(im);
                EndDrawing();
                continue;  // that frame is not part of the video
            }
            BeginDrawing();
            ClearBackground(BLACK);
            rd.draw(game, false, dt);
            if (game.phase != P_RESULTS) drawHUD(game, false);
            caption(s.cap, s.sub, t, s.dur, false);
            rec.tick();
            EndDrawing();
        }
        rec.pause();
    };

    // ---- title and end cards
    auto card = [&](bool end, float dur) {
        float t = 0;
        rec.resume();
        while (t < dur && !WindowShouldClose()) {
            float dt = std::min(GetFrameTime(), 1 / 20.f);
            t += dt;
            demo.update(dt, CarInput(), true);
            int lead = 0;
            for (size_t i = 0; i < demo.cars.size(); i++) if (demo.cars[i].isRacer() && demo.cars[i].place == 1) lead = (int)i;
            demo.focus = lead;
            rd.camMode = CAM_FAR;
            rd.followCar(demo.cars[lead], demo.tr, 0, dt, snap);
            snap = false;
            audio.update(demo, dt, false, false);
            BeginDrawing();
            ClearBackground(BLACK);
            rd.draw(demo, false, dt);
            float k = uiScale(), sw = GetScreenWidth(), sh = GetScreenHeight();
            float a = clampf(t / 0.6f, 0, 1) * clampf((dur - t) / 0.5f, 0, 1);
            DrawRectangle(0, 0, (int)sw, (int)sh, fadeC(C_INK, 0.55f * a + (end ? 0.2f : 0)));
            text("STREET RATS", sw / 2 + 6 * k, sh * 0.30f + 5 * k, 140 * k, fadeC(C_CYAN, 0.85f * a), 1);
            text("STREET RATS", sw / 2, sh * 0.30f, 140 * k, fadeC(C_PINK, a), 1);
            if (!end) {
                text("a low-poly street racer", sw / 2, sh * 0.30f + 160 * k, 34 * k, fadeC(C_WHITE, a), 1);
            } else {
                text("FREE  -  LINUX + ANDROID  -  CONTROLLER SUPPORT", sw / 2, sh * 0.30f + 160 * k, 32 * k, fadeC(C_YELLOW, a), 1);
                text("github.com/cpu-gpu-ram/street-rats", sw / 2, sh * 0.30f + 214 * k, 34 * k, fadeC(C_WHITE, a), 1);
            }
            rec.tick();
            EndDrawing();
        }
    };

    // SR_BROLL=1: clean footage for an edited video: long shots, no captions, and a "SHOT name seconds"
    // line on stdout where each shot starts
    if (getenv("SR_BROLL")) {
        auto mark = [&](const char *name) { printf("SHOT %s %.3f\n", name, rec.seconds()); fflush(stdout); };
        demoRace(2);
        mark("title"); card(false, 6.0f);
        mark("menu"); menuShot(SC_MAIN, 0, 5.0f, 99, 0, nullptr, nullptr);
        mark("cars"); menuShot(SC_CAR, 0, 17.0f, 1.1f, 14, nullptr, nullptr);
        mark("tracks"); menuShot(SC_TRACK, 0, 10.0f, 2.0f, 4, nullptr, nullptr);
        mark("start"); raceShot({0, 9, 0, 20, nullptr, nullptr});
        mark("traffic"); raceShot({1, 7, 12, 22, nullptr, nullptr});
        mark("touge"); raceShot({2, 8, 8, 22, nullptr, nullptr});
        mark("cops"); raceShot({0, 11, 4, 22, nullptr, nullptr, true, true});
        mark("hood"); raceShot({3, 13, 6, 12, nullptr, nullptr, false, false, CAM_HOOD});
        mark("far"); raceShot({3, 13, 20, 10, nullptr, nullptr, false, false, CAM_FAR});
        mark("snow"); raceShot({4, 10, 6, 16, nullptr, nullptr});
        mark("dusk"); raceShot({0, 6, 10, 14, nullptr, nullptr});
        mark("hyper"); raceShot({1, 14, 15, 16, nullptr, nullptr});
        demoRace(0);
        snap = true;
        mark("end"); card(true, 7.0f);
        mark("done");
    } else {
    demoRace(2);
    card(false, 3.6f);
    menuShot(SC_MAIN, 0, 2.6f, 99, 0, nullptr, nullptr);
    menuShot(SC_CAR, 6, 9.0f, 0.95f, 8, "15 CARS", "JDM legends, Euro icons, hypercars");
    menuShot(SC_TRACK, 0, 7.6f, 1.5f, 4, "5 TRACKS", "dusk, neon city, mountain pass, desert, snow");
    raceShot({0, 9, 0, 7.5f, "RACE UP TO 5 RIVALS", "racing lines, late braking, defending, overtakes", true});
    raceShot({1, 7, 12, 9.5f, "TWO-WAY TRAFFIC", "oncoming near misses pay double", false, false, CAM_CHASE, -1, true});
    raceShot({2, 8, 8, 9.0f, "MIDNIGHT TOUGE", "hold the drift, build the multiplier"});
    raceShot({0, 11, 4, 8.5f, "OUTRUN THE COPS", "heat rises, more cops join the chase", true, true});
    raceShot({3, 13, 6, 8.5f, "THREE CAMERAS", "chase, far and hood view", false, false, CAM_HOOD, CAM_FAR});
    raceShot({4, 10, 6, 8.0f, "WHITEOUT", "low grip: four-wheel drive rules the snow"});
    raceShot({1, 14, 15, 7.5f, "ELECTRIC HYPERCAR", "nitro, drafting, rival skill 1 to 10"});
    demoRace(0);
    snap = true;
    card(true, 5.5f);
    }
    double secs = rec.seconds();
    rec.close();
    DetachAudioMixedProcessor(audioTap);
    audio.update(demo, 0, false, true);

    // the device's sample rate is not exposed: measure it, then snap to the usual rates
    size_t frames;
    {
        std::lock_guard<std::mutex> lk(gAudioM);
        frames = gAudio.size() / 2;
    }
    double measured = frames / std::max(1.0, secs);
    int rate = fabs(measured - 48000) < fabs(measured - 44100) ? 48000 : 44100;
    printf("record: %.1f s of video, %zu audio frames (%.0f Hz measured, using %d), %lld of %lld frames unique\n", secs, frames, measured,
           rate, rec.unique, rec.written);
    {
        std::lock_guard<std::mutex> lk(gAudioM);
        writeWav(apath, gAudio, rate);
    }
    char cmd[2048];
    snprintf(cmd, sizeof cmd,
             "nice -n 10 ffmpeg -loglevel error -y -i '%s' -i '%s' -vf scale=1920:1080:flags=lanczos -c:v libx264 -preset medium -crf 18 "
             "-pix_fmt yuv420p -threads 4 -c:a aac -b:a 192k -shortest -movflags +faststart '%s'",
             vpath.c_str(), apath.c_str(), outPath.c_str());
    printf("record: encoding the final video...\n");
    int rc = system(cmd);
    printf("record: %s (%s), thumbnail %s\n", outPath.c_str(), rc == 0 ? "ok" : "ffmpeg failed", thumb.c_str());
    return rc == 0 ? 0 : 1;
}
