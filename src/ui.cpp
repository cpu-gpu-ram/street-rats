#include "ui.hpp"

#include <fstream>

#include "rlgl.h"

Font gFont;

float uiScale() { return GetScreenHeight() / 720.f; }

void text(const std::string &s, float x, float y, float size, Color c, int align) {
    Vector2 m = MeasureTextEx(gFont, s.c_str(), size, size * 0.02f);
    if (align == 1) x -= m.x / 2;
    else if (align == 2) x -= m.x;
    DrawTextEx(gFont, s.c_str(), {roundf(x + size * 0.04f), roundf(y + size * 0.05f)}, size, size * 0.02f, fadeC(BLACK, c.a / 255.f * 0.55f));
    DrawTextEx(gFont, s.c_str(), {roundf(x), roundf(y)}, size, size * 0.02f, c);
}

std::string lapTime(float t) {
    if (t <= 0) return "--:--.--";
    int m = (int)(t / 60);
    char b[32];
    snprintf(b, sizeof b, "%d:%05.2f", m, t - m * 60);
    return b;
}

static std::string commas(long long v) {
    std::string s = std::to_string(v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ",");
    return s;
}

// ------------------------------------------------------------------ records and prefs
void Records::load() {
    std::ifstream f(path);
    f >> bestLap >> bestScore >> races >> wins;
}
void Records::save() const {
    if (path.empty()) return;
    std::ofstream f(path);
    f << bestLap << " " << bestScore << " " << races << " " << wins << "\n";
}
void Prefs::load() {
    std::ifstream f(path);
    int cops = 1, fs = 0, traffic = 1;
    if (f >> race.laps >> race.rivals >> race.car >> race.difficulty >> cops >> volume >> fs) {
        race.cops = cops != 0;
        fullscreen = fs != 0;
        if (f >> traffic) race.traffic = traffic != 0;
    }
    race.laps = std::max(1, std::min(5, race.laps));
    race.rivals = std::max(0, std::min(3, race.rivals));
    race.car = std::max(0, std::min(M_COUNT - 1, race.car));
    race.difficulty = std::max(0, std::min(2, race.difficulty));
    volume = std::max(0, std::min(10, volume));
}
void Prefs::save() const {
    if (path.empty()) return;
    std::ofstream f(path);
    f << race.laps << " " << race.rivals << " " << race.car << " " << race.difficulty << " " << race.cops << " " << volume << " "
      << fullscreen << " " << race.traffic << "\n";
}

// ------------------------------------------------------------------ generic list
struct Row {
    std::string label, value;
    Color col = C_WHITE;
    Row(std::string l, std::string v = "", Color c = C_WHITE) : label(std::move(l)), value(std::move(v)), col(c) {}
};

// Draws a vertical list and handles keys, mouse and pad. Returns the row confirmed, or -1.
// delta: -1/+1 when left/right (or a click on the value) changes the selected row's value.
static int list(MenuInput &in, int &sel, const std::vector<Row> &rows, float cx, float y0, float w, int &delta) {
    float k = uiScale(), rh = 54 * k, gap = 10 * k;
    int n = (int)rows.size();
    delta = 0;
    if (in.up) sel = (sel + n - 1) % n;
    if (in.down) sel = (sel + 1) % n;
    int hit = -1;
    for (int i = 0; i < n; i++) {
        Rectangle r = {cx - w / 2, y0 + i * (rh + gap), w, rh};
        bool over = CheckCollisionPointRec(in.mouse, r);
        if (over && in.mouseMoved) sel = i;
        if (over && in.click) {
            sel = i;
            if (rows[i].value.empty()) hit = i;
            else delta = in.mouse.x > r.x + r.width / 2 ? 1 : -1;
        }
        bool hl = i == sel;
        DrawRectangleRec(r, hl ? Color{255, 60, 160, 70} : Color{10, 8, 24, 170});
        DrawRectangleLinesEx(r, hl ? 3 * k : 1.5f * k, hl ? C_PINK : fadeC(C_WHITE, 0.25f));
        if (hl) DrawRectangle((int)r.x, (int)r.y, (int)(6 * k), (int)r.height, C_PINK);
        if (rows[i].value.empty()) {
            text(rows[i].label, cx, r.y + (rh - 30 * k) / 2, 30 * k, rows[i].col, 1);
        } else {
            text(rows[i].label, r.x + 26 * k, r.y + (rh - 26 * k) / 2, 26 * k, rows[i].col);
            text("<  " + rows[i].value + "  >", r.x + r.width - 24 * k, r.y + (rh - 26 * k) / 2, 26 * k, hl ? C_YELLOW : C_CYAN, 2);
        }
    }
    if (in.confirm && hit < 0) {
        if (rows[sel].value.empty()) hit = sel;
        else delta = 1;
    }
    if (in.left) delta = -1;
    if (in.right) delta = 1;
    if (delta != 0 && rows[sel].value.empty()) delta = 0;
    return hit;
}

static void dim(float a) { DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), fadeC(C_INK, a)); }

static void title(const std::string &s, float y, float size) {
    float k = uiScale(), cx = GetScreenWidth() / 2.f;
    text(s, cx + 4 * k, y + 3 * k, size * k, fadeC(C_CYAN, 0.8f), 1);
    text(s, cx, y, size * k, C_PINK, 1);
}

static void statBar(const char *name, float v, float x, float y, float w) {
    float k = uiScale();
    text(name, x, y, 20 * k, fadeC(C_WHITE, 0.8f));
    Rectangle r = {x + 130 * k, y + 5 * k, w - 130 * k, 12 * k};
    DrawRectangleRec(r, fadeC(C_WHITE, 0.15f));
    DrawRectangleRec({r.x, r.y, r.width * clampf(v, 0.05f, 1), r.height}, C_CYAN);
}

// ------------------------------------------------------------------ main menu
MenuAct Menu::main(MenuInput &in, Prefs &p, const Records &r, Renderer &rd, bool desktop) {
    float k = uiScale(), sw = GetScreenWidth(), sh = GetScreenHeight(), cx = sw / 2;
    t += GetFrameTime();
    int delta = 0;
    MenuAct act = MA_NONE;

    if (screen == SC_MAIN) {
        dim(0.35f);
        title("STREET RATS", 70 * k, 110);
        text("street racing after sundown", cx, 190 * k, 26 * k, C_CYAN, 1);
        std::vector<Row> rows = {{"RACE"}, {"CAR: " + std::string(SPECS[p.race.car].name)}, {"SETTINGS"}, {"HOW TO PLAY"}};
        if (desktop) rows.push_back({"QUIT", "", C_PINK});
        int h = list(in, sel, rows, cx, 270 * k, 420 * k, delta);
        if (h == 0) act = MA_START;
        if (h == 1) go(SC_CAR), sel = p.race.car;
        if (h == 2) go(SC_SETTINGS);
        if (h == 3) go(SC_HELP);
        if (h == 4) act = MA_QUIT;
        std::string rec = "BEST LAP " + lapTime(r.bestLap) + "     BEST SCORE " + commas(r.bestScore) + "     WINS " +
                          std::to_string(r.wins) + " / " + std::to_string(r.races);
        text(rec, cx, sh - 60 * k, 22 * k, fadeC(C_WHITE, 0.75f), 1);
        if (in.back && desktop) act = MA_QUIT;
    } else if (screen == SC_CAR) {
        // a showroom of its own: wipe the race behind (colour and depth) so nothing cuts through the car
        rlDrawRenderBatchActive();
        rlClearScreenBuffers();
        DrawRectangleGradientV(0, 0, (int)sw, (int)sh, {30, 18, 58, 255}, {10, 8, 22, 255});
        title("CHOOSE YOUR RIDE", 40 * k, 64);
        int n = M_COUNT;
        if (in.left) sel = (sel + n - 1) % n;
        if (in.right) sel = (sel + 1) % n;
        Rectangle lb = {cx - 520 * k, 330 * k, 80 * k, 80 * k}, rb = {cx + 440 * k, 330 * k, 80 * k, 80 * k};
        if (in.click && CheckCollisionPointRec(in.mouse, lb)) sel = (sel + n - 1) % n;
        if (in.click && CheckCollisionPointRec(in.mouse, rb)) sel = (sel + 1) % n;
        text("<", lb.x + lb.width / 2, lb.y, 80 * k, C_PINK, 1);
        text(">", rb.x + rb.width / 2, rb.y, 80 * k, C_PINK, 1);

        // turntable
        Camera3D c{};
        c.position = {5.6f, 2.9f, 5.6f};
        c.target = {0, -0.15f, 0};
        c.up = {0, 1, 0};
        c.fovy = 38;
        c.projection = CAMERA_PERSPECTIVE;
        Car show;
        show.spec = SPECS[sel];
        show.yaw = t * 0.7f;
        SetShaderValue(rd.lit, rd.locCam, &c.position, SHADER_UNIFORM_VEC3);
        BeginMode3D(c);
        DrawCylinder({0, -0.06f, 0}, 2.4f, 2.4f, 0.05f, 48, {40, 30, 70, 255});
        DrawCylinderWires({0, -0.01f, 0}, 2.4f, 2.4f, 0.01f, 48, C_PINK);
        rd.drawCar(show, t);
        EndMode3D();

        const CarSpec &s = SPECS[sel];
        text(s.name, cx, 470 * k, 54 * k, C_YELLOW, 1);
        text(s.blurb, cx, 530 * k, 24 * k, fadeC(C_WHITE, 0.85f), 1);
        float x = cx - 230 * k, w = 460 * k;
        statBar("SPEED", (s.top - 26) / 7, x, 570 * k, w);
        statBar("ACCEL", (s.accel - 12) / 8, x, 596 * k, w);
        statBar("GRIP", (s.grip - 7) / 5, x, 622 * k, w);
        statBar("DRIFT", (3.4f - s.driftGrip) / 1.7f, x, 648 * k, w);
        text("ENTER to choose  -  ESC back", cx, sh - 34 * k, 20 * k, fadeC(C_WHITE, 0.6f), 1);
        if (in.confirm || (in.click && in.mouse.y > 450 * k && in.mouse.y < 560 * k)) { p.race.car = sel; p.save(); go(SC_MAIN); sel = 1; }
        if (in.back) { go(SC_MAIN); sel = 1; }
    } else if (screen == SC_SETTINGS) {
        dim(0.7f);
        title("SETTINGS", 50 * k, 72);
        static const char *diff[] = {"EASY", "NORMAL", "HARD"};
        std::vector<Row> rows = {{"Laps", std::to_string(p.race.laps)},
                                 {"Rivals", std::to_string(p.race.rivals)},
                                 {"Cops", p.race.cops ? "ON" : "OFF"},
                                 {"Traffic", p.race.traffic ? "ON" : "OFF"},
                                 {"Rival skill", diff[p.race.difficulty]},
                                 {"Volume", std::to_string(p.volume * 10) + "%"}};
        if (desktop) rows.push_back({"Fullscreen", p.fullscreen ? "ON" : "OFF"});
        rows.push_back({"BACK"});
        int h = list(in, sel, rows, cx, 170 * k, 560 * k, delta);
        if (delta) {
            switch (sel) {
                case 0: p.race.laps = (p.race.laps + delta + 4) % 5 + 1; break;
                case 1: p.race.rivals = (p.race.rivals + delta + 4) % 4; break;
                case 2: p.race.cops = !p.race.cops; break;
                case 3: p.race.traffic = !p.race.traffic; break;
                case 4: p.race.difficulty = (p.race.difficulty + delta + 3) % 3; break;
                case 5: p.volume = std::max(0, std::min(10, p.volume + delta)); break;
                case 6: if (desktop) { p.fullscreen = !p.fullscreen; act = MA_FULLSCREEN; } break;
            }
            p.save();
        }
        if (h == (int)rows.size() - 1 || in.back) { p.save(); go(SC_MAIN); sel = 2; }
    } else if (screen == SC_HELP) {
        dim(0.8f);
        title("HOW TO PLAY", 40 * k, 64);
        float x = cx - 520 * k, y = 140 * k, ls = 34 * k;
        auto line = [&](const char *a, const char *b) {
            text(a, x + 300 * k, y, 24 * k, C_CYAN, 2);
            text(b, x + 330 * k, y, 24 * k, C_WHITE);
            y += ls;
        };
        line("W / UP / RT", "accelerate");
        line("S / DOWN / LT", "brake, then reverse");
        line("A D / LEFT RIGHT / stick", "steer");
        line("SPACE / (A)", "handbrake: throw it into a drift");
        line("SHIFT / N / (X)", "nitro");
        line("R / (Y)", "back onto the road");
        line("ESC / START", "pause");
        y += 16 * k;
        line("NITRO", "fills when you drift, draft behind a rival, near-miss traffic or escape cops");
        line("DRIFT", "hold the slide: points grow with angle and speed, x5 combo. A wall loses it");
        line("COPS", "speed past a patrol car and the chase is on. Heat rises over time");
        line("", "BUSTED: stopped next to a cop.  ESCAPE: stay out of sight until the bar fills");
        text("ESC back", cx, sh - 40 * k, 20 * k, fadeC(C_WHITE, 0.6f), 1);
        if (in.back || in.confirm || in.click) { go(SC_MAIN); sel = 3; }
    }
    return act;
}

// ------------------------------------------------------------------ pause
MenuAct Menu::pause(MenuInput &in, const Game &g) {
    float k = uiScale(), cx = GetScreenWidth() / 2.f;
    dim(0.6f);
    title("PAUSED", 120 * k, 80);
    int delta = 0;
    std::vector<Row> rows = {{"RESUME"}, {"RESTART RACE"}, {"QUIT TO MENU", "", C_PINK}};
    int h = list(in, sel, rows, cx, 260 * k, 420 * k, delta);
    char b[96];
    snprintf(b, sizeof b, "Lap %d/%d   %s   %s", std::max(1, std::min(g.set.laps, g.cars[0].lap + 1)), g.set.laps,
             ordinal(g.cars[0].place), lapTime(g.raceT).c_str());
    text(b, cx, 480 * k, 24 * k, fadeC(C_WHITE, 0.7f), 1);
    if (h == 0 || in.back) return MA_RESUME;
    if (h == 1) return MA_RESTART;
    if (h == 2) return MA_TO_MENU;
    return MA_NONE;
}

// ------------------------------------------------------------------ results
MenuAct Menu::results(MenuInput &in, const Game &g, bool newBestLap, bool newBestScore) {
    float k = uiScale(), cx = GetScreenWidth() / 2.f;
    t += GetFrameTime();
    dim(0.72f);
    bool busted = g.phase == P_RESULTS && g.bust >= 1;
    const Car &pl = g.cars[0];
    if (busted) title("BUSTED", 40 * k, 96);
    else title(pl.place == 1 ? "YOU WIN" : std::string("FINISHED ") + ordinal(pl.place), 40 * k, 86);

    // standings
    std::vector<const Car *> r;
    for (auto &c : g.cars) if (c.isRacer()) r.push_back(&c);
    std::sort(r.begin(), r.end(), [](const Car *a, const Car *b) { return a->place < b->place; });
    float x = cx - 560 * k, y = 160 * k;
    text("POS", x, y, 20 * k, fadeC(C_WHITE, 0.5f));
    text("DRIVER", x + 80 * k, y, 20 * k, fadeC(C_WHITE, 0.5f));
    text("BEST LAP", x + 400 * k, y, 20 * k, fadeC(C_WHITE, 0.5f), 2);
    text("TIME", x + 540 * k, y, 20 * k, fadeC(C_WHITE, 0.5f), 2);
    y += 34 * k;
    for (auto *c : r) {
        Color col = c->role == R_PLAYER ? C_YELLOW : C_WHITE;
        text(ordinal(c->place), x, y, 28 * k, col);
        text(c->name + "  (" + c->spec.name + ")", x + 80 * k, y, 28 * k, col);
        text(lapTime(c->bestLap), x + 400 * k, y, 28 * k, col, 2);
        std::string tm = c->finished ? lapTime(c->finishTime) : (c->role == R_PLAYER && busted ? "BUSTED" : "DNF");
        text(tm, x + 540 * k, y, 28 * k, col, 2);
        y += 42 * k;
    }

    // score
    float sx = cx + 80 * k, sy = 160 * k;
    auto line = [&](const char *a, long long v, Color c) {
        text(a, sx, sy, 24 * k, fadeC(C_WHITE, 0.75f));
        text(commas(v), sx + 470 * k, sy, 24 * k, c, 2);
        sy += 36 * k;
    };
    text("SCORE", sx, sy, 20 * k, fadeC(C_WHITE, 0.5f));
    sy += 34 * k;
    line("Finishing position", g.placePts, C_CYAN);
    line("Drifting", g.driftTotal, C_PINK);
    line(("Near misses (" + std::to_string(g.nearMisses) + ")").c_str(), g.nearPts, C_YELLOW);
    line(("Police escapes (" + std::to_string(g.escapes) + ")").c_str(), g.escapePts, C_CYAN);
    DrawLine((int)sx, (int)sy, (int)(sx + 470 * k), (int)sy, fadeC(C_WHITE, 0.4f));
    sy += 10 * k;
    text("TOTAL", sx, sy, 32 * k, C_WHITE);
    text(commas(g.score), sx + 470 * k, sy, 32 * k, C_YELLOW, 2);
    sy += 50 * k;
    char b[96];
    snprintf(b, sizeof b, "Best drift %s   Top heat %d", commas(g.bestDrift).c_str(), (int)ceilf(g.maxHeat));
    text(b, sx, sy, 20 * k, fadeC(C_WHITE, 0.6f));
    bool blink = fmodf(t * 2, 1.f) < 0.6f;
    if (newBestLap && blink) text("NEW BEST LAP", sx, sy + 32 * k, 24 * k, C_GREEN);
    if (newBestScore && blink) text("NEW HIGH SCORE", sx + 250 * k, sy + 32 * k, 24 * k, C_GREEN);

    int delta = 0;
    std::vector<Row> rows = {{"RACE AGAIN"}, {"MAIN MENU"}};
    int h = list(in, sel, rows, cx, 540 * k, 380 * k, delta);
    if (h == 0) return MA_RESTART;
    if (h == 1 || in.back) return MA_TO_MENU;
    return MA_NONE;
}

// ------------------------------------------------------------------ HUD
static void minimap(const Game &g, float x, float y, float w, float h) {
    float k = uiScale();
    DrawRectangleRec({x, y, w, h}, {10, 8, 24, 150});
    DrawRectangleLinesEx({x, y, w, h}, 1.5f * k, fadeC(C_WHITE, 0.25f));
    const Track &tr = g.tr;
    float sx = (w - 24 * k) / (tr.maxX - tr.minX), sz = (h - 24 * k) / (tr.maxZ - tr.minZ), s = std::min(sx, sz);
    float ox = x + w / 2 - (tr.minX + tr.maxX) / 2 * s, oz = y + h / 2 - (tr.minZ + tr.maxZ) / 2 * s;
    auto P = [&](Vector2 p) { return Vector2{ox + p.x * s, oz + p.y * s}; };
    int n = (int)tr.pts.size();
    for (int i = 0; i < n; i++) DrawLineEx(P(tr.pts[i]), P(tr.pts[(i + 1) % n]), 5 * k, fadeC(C_WHITE, 0.35f));
    Vector2 f0 = P(tr.pointAt(0));
    DrawRectangleV({f0.x - 4 * k, f0.y - 1.5f * k}, {8 * k, 3 * k}, C_YELLOW);
    for (size_t i = g.cars.size(); i-- > 0;) {
        const Car &c = g.cars[i];
        Color col = c.role == R_PLAYER ? C_YELLOW : c.role == R_COP ? (fmodf(g.t * 4, 1.f) < 0.5f ? C_RED : C_BLUE) : C_WHITE;
        if (c.role == R_COP && c.patrol) col = {120, 140, 255, 255};
        if (c.role == R_TRAFFIC) col = fadeC(C_WHITE, 0.35f);
        DrawCircleV(P(c.p), (c.role == R_PLAYER ? 5.5f : 4.f) * k, col);
    }
}

void drawHUD(const Game &g, bool touch) {
    float k = uiScale(), sw = GetScreenWidth(), sh = GetScreenHeight(), cx = sw / 2;
    const Car &pl = g.cars[0];
    float spd = pl.speed();

    // speed lines at the edges
    if (spd > 26 || pl.nitroOn) {
        float a = clampf((spd - 26) / 8, 0, 1) * 0.5f + (pl.nitroOn ? 0.35f : 0);
        std::mt19937 r((unsigned)(g.t * 30));
        for (int i = 0; i < 26; i++) {
            float ang = std::uniform_real_distribution<float>(0, 2 * PI)(r);
            float r0 = std::uniform_real_distribution<float>(0.62f, 0.85f)(r), r1 = r0 + 0.25f;
            Vector2 d = {cosf(ang) * sw * 0.6f, sinf(ang) * sh * 0.6f};
            DrawLineEx({cx + d.x * r0, sh / 2 + d.y * r0}, {cx + d.x * r1, sh / 2 + d.y * r1}, 2 * k, fadeC(C_WHITE, a * 0.6f));
        }
    }

    // position, lap, time
    float x = 30 * k, y = 20 * k;
    int racers = g.racerCount();
    text(ordinal(pl.place), x, y, 76 * k, pl.place == 1 ? C_YELLOW : C_WHITE);
    text("/" + std::to_string(racers), x + MeasureTextEx(gFont, ordinal(pl.place), 76 * k, 1.5f * k).x + 6 * k, y + 38 * k, 30 * k,
         fadeC(C_WHITE, 0.7f));
    int lapShown = std::max(1, std::min(g.set.laps, pl.lap + 1));
    text("LAP " + std::to_string(lapShown) + "/" + std::to_string(g.set.laps), x, y + 92 * k, 30 * k, C_CYAN);
    float lt = g.phase == P_COUNTDOWN ? 0 : g.raceT - pl.lapStart;
    text(lapTime(lt), x, y + 128 * k, 26 * k, C_WHITE);
    if (pl.bestLap > 0) text("BEST " + lapTime(pl.bestLap), x, y + 160 * k, 20 * k, fadeC(C_WHITE, 0.6f));
    text("SCORE " + commas(g.score), x, y + 188 * k, 22 * k, C_YELLOW);

    // minimap
    minimap(g, sw - 250 * k, 20 * k, 230 * k, 175 * k);

    // speedo + nitro (bottom right; on touch screens move up above the pedals)
    // touch: the thumbs own both bottom corners, so the speedo sits between them
    float bx = touch ? cx : sw - 140 * k, by = sh - 120 * k;
    float kmh = spd * KMH;
    DrawRing({bx, by}, 78 * k, 90 * k, 135, 405, 48, fadeC(C_WHITE, 0.15f));
    float frac = clampf(spd / 38.f, 0, 1);
    DrawRing({bx, by}, 78 * k, 90 * k, 135, 135 + 270 * frac, 48, pl.nitroOn ? C_CYAN : (frac > 0.78f ? C_PINK : C_YELLOW));
    text(std::to_string((int)kmh), bx, by - 34 * k, 56 * k, C_WHITE, 1);
    text("KM/H", bx, by + 22 * k, 18 * k, fadeC(C_WHITE, 0.6f), 1);
    // nitro bar
    float nw = 220 * k, nx = bx - nw / 2, ny = by + 98 * k;
    DrawRectangleRec({nx, ny, nw, 16 * k}, fadeC(C_WHITE, 0.15f));
    DrawRectangleRec({nx, ny, nw * pl.nitro, 16 * k}, pl.nitroOn ? C_WHITE : C_CYAN);
    DrawRectangleLinesEx({nx, ny, nw, 16 * k}, 1.5f * k, fadeC(C_CYAN, 0.7f));
    text(pl.nitroOn ? "NITRO!" : "NITRO", nx, ny - 24 * k, 18 * k, C_CYAN);
    if (g.drafting) text("DRAFTING", nx + nw, ny - 24 * k, 18 * k, C_GREEN, 2);

    // police
    if (g.set.cops && (g.pursuit || g.heat > 0)) {
        float hy = 18 * k;
        int stars = (int)ceilf(g.heat);
        for (int i = 0; i < 5; i++) {
            Vector2 c = {cx - 80 * k + i * 40 * k, hy + 18 * k};
            Color col = i < stars ? (fmodf(g.t * 3, 1.f) < 0.5f ? C_RED : C_BLUE) : fadeC(C_WHITE, 0.2f);
            DrawPoly(c, 5, 14 * k, -90, col);
        }
        text("HEAT", cx - 120 * k, hy + 6 * k, 20 * k, fadeC(C_WHITE, 0.8f), 2);
        float bw = 300 * k, bxx = cx - bw / 2, byy = hy + 48 * k;
        if (g.bust > 0.01f) {
            DrawRectangleRec({bxx, byy, bw, 12 * k}, fadeC(C_WHITE, 0.15f));
            DrawRectangleRec({bxx, byy, bw * g.bust, 12 * k}, C_RED);
            text("BUSTED", cx, byy + 16 * k, 20 * k, C_RED, 1);
        } else {
            DrawRectangleRec({bxx, byy, bw, 12 * k}, fadeC(C_WHITE, 0.15f));
            DrawRectangleRec({bxx, byy, bw * g.evade, 12 * k}, C_CYAN);
            text(g.evade > 0.01f ? "EVADING" : "PURSUIT", cx, byy + 16 * k, 20 * k, g.evade > 0.01f ? C_CYAN : C_RED, 1);
        }
    }

    // live drift counter
    if (g.driftPts > 1) {
        std::string s = "DRIFT " + commas((long long)g.driftPts) + (g.driftMult > 1 ? "  x" + std::to_string(g.driftMult) : "");
        text(s, cx, sh * (touch ? 0.58f : 0.70f), 40 * k, C_PINK, 1);
    }

    // popups
    float py = sh * 0.26f;
    for (auto it = g.popups.rbegin(); it != g.popups.rend(); ++it) {
        float a = clampf(it->t / 0.4f, 0, 1);
        float grow = 1 + clampf((it->max - it->t) * 4, 0, 1) * 0 + clampf(1 - (it->max - it->t) * 6, 0, 1) * 0.3f;
        text(it->text, cx, py, it->size * k * grow, fadeC(it->c, a), 1);
        py += it->size * k * 0.95f;
    }

    // countdown
    if (g.phase == P_COUNTDOWN) {
        int n = (int)ceilf(g.countdown);
        if (n >= 1 && n <= 3) {
            float f = g.countdown - (n - 1);
            text(std::to_string(n), cx, sh * 0.3f, 150 * k * (0.8f + 0.3f * f), n == 1 ? C_YELLOW : C_WHITE, 1);
        }
        text("hold W to rev", cx, sh * 0.55f, 22 * k, fadeC(C_WHITE, 0.6f), 1);
    }
}
