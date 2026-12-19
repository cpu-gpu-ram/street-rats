#include "ui.hpp"

#include "plugins.hpp"

#include <fstream>
#include <map>
#include <sstream>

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

static float textW(const std::string &s, float size) { return MeasureTextEx(gFont, s.c_str(), size, size * 0.02f).x; }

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

// ------------------------------------------------------------------ records and prefs (key=value files)
static std::map<std::string, std::string> readKV(const std::string &path, bool &oldFormat, std::string &raw) {
    std::map<std::string, std::string> kv;
    std::ifstream f(path);
    std::stringstream ss;
    ss << f.rdbuf();
    raw = ss.str();
    oldFormat = !raw.empty() && raw.find('=') == std::string::npos;
    std::istringstream lines(raw);
    std::string line;
    while (std::getline(lines, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        kv[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return kv;
}

void Records::load() {
    bool old = false;
    std::string raw;
    auto kv = readKV(path, old, raw);
    if (old) {  // version 0.1: "bestLap bestScore races wins", all on the dusk circuit
        std::istringstream f(raw);
        f >> bestLap[0] >> bestScore >> races >> wins;
        return;
    }
    if (kv.count("races")) races = atoi(kv["races"].c_str());
    if (kv.count("wins")) wins = atoi(kv["wins"].c_str());
    if (kv.count("score")) bestScore = atoll(kv["score"].c_str());
    for (int i = 0; i < numTracks(); i++) {
        auto it = kv.find("lap." + std::to_string(i));
        if (it == kv.end()) continue;
        std::istringstream f(it->second);
        f >> bestLap[i];
        std::getline(f >> std::ws, bestLapCar[i]);
    }
}

void Records::save() const {
    if (path.empty()) return;
    std::ofstream f(path);
    f << "races=" << races << "\nwins=" << wins << "\nscore=" << bestScore << "\n";
    for (int i = 0; i < numTracks(); i++)
        if (bestLap[i] > 0) f << "lap." << i << "=" << bestLap[i] << " " << bestLapCar[i] << "\n";
}

void Prefs::load() {
    bool old = false;
    std::string raw;
    auto kv = readKV(path, old, raw);
    if (old) {  // version 0.1: "laps rivals car difficulty cops volume fullscreen traffic"
        std::istringstream f(raw);
        int cops = 1, fs = 0, traffic = 1, diff = 1;
        if (f >> race.laps >> race.rivals >> race.car >> diff >> cops >> volume >> fs) {
            race.cops = cops != 0;
            fullscreen = fs != 0;
            if (f >> traffic) race.traffic = traffic ? TR_TWOWAY : TR_OFF;
            static const int map[3] = {3, 5, 8};
            race.ai = map[std::max(0, std::min(2, diff))];
        }
    } else {
        auto geti = [&](const char *k, int &v) { if (kv.count(k)) v = atoi(kv[k].c_str()); };
        auto getb = [&](const char *k, bool &v) { if (kv.count(k)) v = atoi(kv[k].c_str()) != 0; };
        geti("laps", race.laps); geti("rivals", race.rivals); geti("car", race.car); geti("track", race.track);
        geti("ai", race.ai); geti("diff", race.diff); getb("cops", race.cops); geti("traffic", race.traffic); geti("density", race.density);
        getb("drive_left", race.driveLeft); geti("volume", volume); getb("fullscreen", fullscreen); getb("rumble", rumble);
        geti("camera", camera);
    }
    race.laps = std::max(1, std::min(5, race.laps));
    race.rivals = std::max(0, std::min(5, race.rivals));
    race.car = std::max(0, std::min(numCars() - 1, race.car));
    race.track = std::max(0, std::min(numTracks() - 1, race.track));
    race.ai = std::max(1, std::min(10, race.ai));
    race.diff = std::max(0, std::min(numDiffs() - 1, race.diff));
    race.traffic = std::max(0, std::min(2, race.traffic));
    race.density = std::max(0, std::min(2, race.density));
    volume = std::max(0, std::min(10, volume));
    camera = std::max(0, std::min(CAM_COUNT - 1, camera));
}

void Prefs::save() const {
    if (path.empty()) return;
    std::ofstream f(path);
    f << "laps=" << race.laps << "\nrivals=" << race.rivals << "\ncar=" << race.car << "\ntrack=" << race.track << "\nai=" << race.ai << "\ndiff=" << race.diff
      << "\ncops=" << race.cops << "\ntraffic=" << race.traffic << "\ndensity=" << race.density << "\ndrive_left=" << race.driveLeft
      << "\nvolume=" << volume << "\nfullscreen=" << fullscreen << "\nrumble=" << rumble << "\ncamera=" << camera << "\n";
}

// ------------------------------------------------------------------ button prompts
static void keyCap(const std::string &label, float x, float y, float size) {
    float k = size / 22.f, w = std::max(size * 1.3f, textW(label, size * 0.72f) + 12 * k);
    Rectangle r = {x, y - size * 0.62f, w, size * 1.24f};
    DrawRectangleRounded(r, 0.3f, 6, {20, 16, 40, 220});
    DrawRectangleRoundedLinesEx(r, 0.3f, 6, 1.5f * k, fadeC(C_WHITE, 0.7f));
    text(label, x + w / 2, y - size * 0.44f, size * 0.72f, C_WHITE, 1);
}
static float keyCapW(const std::string &label, float size) {
    float k = size / 22.f;
    return std::max(size * 1.3f, textW(label, size * 0.72f) + 12 * k);
}

// pad: a GAMEPAD_BUTTON_*, or 100 left stick, 101 d-pad
static float padGlyphW(int b, float size) {
    if (b == GAMEPAD_BUTTON_RIGHT_FACE_DOWN || b == GAMEPAD_BUTTON_RIGHT_FACE_RIGHT || b == GAMEPAD_BUTTON_RIGHT_FACE_LEFT ||
        b == GAMEPAD_BUTTON_RIGHT_FACE_UP || b == 100 || b == 101)
        return size * 1.24f;
    return size * 1.9f;
}
static void padGlyph(int b, float x, float y, float size) {
    float r = size * 0.62f, cx = x + r, k = size / 22.f;
    int st = gInput.padStyle;
    auto face = [&](Color col, const char *xbox, const char *nin, int shape) {
        DrawCircleV({cx, y}, r, {20, 16, 40, 230});
        DrawRing({cx, y}, r - 1.8f * k, r, 0, 360, 24, col);
        if (st == PAD_PLAYSTATION) {
            float q = r * 0.45f;
            if (shape == 0) { DrawLineEx({cx - q, y - q}, {cx + q, y + q}, 2.4f * k, col); DrawLineEx({cx - q, y + q}, {cx + q, y - q}, 2.4f * k, col); }
            else if (shape == 1) DrawRing({cx, y}, q * 0.75f, q * 1.05f, 0, 360, 20, col);
            else if (shape == 2) DrawRectangleLinesEx({cx - q * 0.85f, y - q * 0.85f, q * 1.7f, q * 1.7f}, 2.2f * k, col);
            else { Vector2 a = {cx, y - q}, b2 = {cx - q, y + q * 0.75f}, c = {cx + q, y + q * 0.75f}; DrawLineEx(a, b2, 2.2f * k, col); DrawLineEx(b2, c, 2.2f * k, col); DrawLineEx(c, a, 2.2f * k, col); }
        } else {
            text(st == PAD_NINTENDO ? nin : xbox, cx, y - size * 0.42f, size * 0.74f, col, 1);
        }
    };
    auto pill = [&](const char *xbox, const char *ps, const char *nin) {
        const char *l = st == PAD_PLAYSTATION ? ps : st == PAD_NINTENDO ? nin : xbox;
        Rectangle rr = {x, y - r, size * 1.9f, 2 * r};
        DrawRectangleRounded(rr, 0.5f, 8, {20, 16, 40, 230});
        DrawRectangleRoundedLinesEx(rr, 0.5f, 8, 1.5f * k, fadeC(C_WHITE, 0.75f));
        text(l, x + size * 0.95f, y - size * 0.36f, size * 0.6f, C_WHITE, 1);
    };
    bool ps = st == PAD_PLAYSTATION;
    switch (b) {
        case GAMEPAD_BUTTON_RIGHT_FACE_DOWN: face(ps ? Color{120, 160, 255, 255} : C_GREEN, "A", "B", 0); break;
        case GAMEPAD_BUTTON_RIGHT_FACE_RIGHT: face(ps ? Color{255, 90, 100, 255} : C_RED, "B", "A", 1); break;
        case GAMEPAD_BUTTON_RIGHT_FACE_LEFT: face(ps ? Color{255, 120, 200, 255} : Color{90, 150, 255, 255}, "X", "Y", 2); break;
        case GAMEPAD_BUTTON_RIGHT_FACE_UP: face(ps ? Color{90, 230, 170, 255} : C_YELLOW, "Y", "X", 3); break;
        case GAMEPAD_BUTTON_LEFT_TRIGGER_1: pill("LB", "L1", "L"); break;
        case GAMEPAD_BUTTON_RIGHT_TRIGGER_1: pill("RB", "R1", "R"); break;
        case GAMEPAD_BUTTON_LEFT_TRIGGER_2: pill("LT", "L2", "ZL"); break;
        case GAMEPAD_BUTTON_RIGHT_TRIGGER_2: pill("RT", "R2", "ZR"); break;
        case GAMEPAD_BUTTON_MIDDLE_RIGHT: pill("MENU", "OPT", "+"); break;
        case GAMEPAD_BUTTON_MIDDLE_LEFT: pill("VIEW", "SHARE", "-"); break;
        case 100:
            DrawCircleV({cx, y}, r, {20, 16, 40, 230});
            DrawRing({cx, y}, r - 1.8f * k, r, 0, 360, 24, fadeC(C_WHITE, 0.8f));
            text("L", cx, y - size * 0.42f, size * 0.7f, C_WHITE, 1);
            break;
        case 101: {
            float q = r * 0.42f;
            DrawRectangleRec({cx - q, y - r * 0.95f, 2 * q, 1.9f * r}, fadeC(C_WHITE, 0.8f));
            DrawRectangleRec({cx - r * 0.95f, y - q, 1.9f * r, 2 * q}, fadeC(C_WHITE, 0.8f));
            break;
        }
        default: break;
    }
}

void hints(const std::vector<Hint> &h, float x, float y, float size) {
    bool pad = gInput.lastDevice == DEV_PAD && gInput.pad >= 0;
    bool touch = gInput.lastDevice == DEV_TOUCH;
    if (touch) return;  // on a touch screen you tap what you see: labels without buttons only add clutter
    float gap = size * 0.4f, sep = size * 1.3f, total = 0;
    std::vector<float> ws;
    for (auto &e : h) {
        float gw = touch ? 0 : pad ? padGlyphW(e.pad, size) : keyCapW(e.key, size);
        float w = gw + (gw > 0 ? gap : 0) + textW(e.action, size * 0.85f);
        ws.push_back(w);
        total += w;
    }
    total += sep * (h.size() - 1);
    float k = size / 22.f;
    DrawRectangleRounded({x - total / 2 - 16 * k, y - size * 0.95f, total + 32 * k, size * 1.9f}, 1, 12, fadeC(C_INK, 0.6f));
    float cx = x - total / 2;
    for (size_t i = 0; i < h.size(); i++) {
        float gx = cx;
        if (!touch) {
            if (pad) { padGlyph(h[i].pad, gx, y, size); gx += padGlyphW(h[i].pad, size) + gap; }
            else { keyCap(h[i].key, gx, y, size); gx += keyCapW(h[i].key, size) + gap; }
        }
        text(h[i].action, gx, y - size * 0.5f, size * 0.85f, fadeC(C_WHITE, 0.8f));
        cx += ws[i] + sep;
    }
}

void drawToast() {
    if (gInput.toastT <= 0) return;
    float k = uiScale(), cx = GetScreenWidth() / 2.f;
    float a = clampf(gInput.toastT / 0.4f, 0, 1);
    float w = textW(gInput.toast, 24 * k) + 40 * k;
    Rectangle r = {cx - w / 2, 14 * k, w, 44 * k};
    DrawRectangleRounded(r, 0.4f, 8, fadeC({14, 12, 30, 255}, 0.9f * a));
    DrawRectangleRoundedLinesEx(r, 0.4f, 8, 2 * k, fadeC(C_CYAN, a));
    text(gInput.toast, cx, r.y + 9 * k, 24 * k, fadeC(C_WHITE, a), 1);
}

// ------------------------------------------------------------------ bright menu style (0.3 phase C)
// Chunky stickers with thick ink outlines, sunny colours and springy motion. Our own look: no borrowed logos or layouts.
static const Color M_INK = {28, 22, 52, 255};
static const Color M_SKY_TOP = {64, 156, 255, 255}, M_SKY_LOW = {150, 228, 255, 255};
static const Color M_SUN = {255, 208, 40, 255}, M_TANGERINE = {255, 128, 32, 255}, M_BERRY = {240, 58, 120, 255};
static const Color M_MINT = {56, 214, 140, 255}, M_GRAPE = {128, 84, 232, 255}, M_PAPER = {255, 252, 240, 255};

// both windings, so a triangle shows whichever way round its corners are listed (one of the two is culled)
static void tri(Vector2 a, Vector2 b, Vector2 c, Color col) { DrawTriangle(a, b, c, col); DrawTriangle(a, c, b, col); }

// A spring: 1 at rest, overshoots after a change (t = seconds since the change).
static float spring(float t, float amount = 0.16f) { return 1 + amount * expf(-7 * t) * sinf(t * 22 + 0.6f) * (t < 2 ? 1 : 0); }

// text with no drop shadow, for dark text on light panels
static void ink(const std::string &s, float x, float y, float size, Color c, int align = 0) {
    Vector2 m = MeasureTextEx(gFont, s.c_str(), size, size * 0.02f);
    if (align == 1) x -= m.x / 2;
    else if (align == 2) x -= m.x;
    DrawTextEx(gFont, s.c_str(), {roundf(x), roundf(y)}, size, size * 0.02f, c);
}

// text with a thick ink outline and a hard drop shadow
static void outlined(const std::string &s, float x, float y, float size, Color fill, int align = 0, float rot = 0) {
    Vector2 m = MeasureTextEx(gFont, s.c_str(), size, size * 0.02f);
    Vector2 org = {align == 1 ? m.x / 2 : align == 2 ? m.x : 0, m.y / 2};
    float o = std::max(1.5f, size * 0.07f);
    Vector2 p = {x, y + m.y / 2};
    DrawTextPro(gFont, s.c_str(), {p.x + o * 0.9f, p.y + o * 1.6f}, org, rot, size, size * 0.02f, fadeC(M_INK, 0.6f));
    for (int i = 0; i < 12; i++) {
        float a = i * 2 * PI / 12;
        DrawTextPro(gFont, s.c_str(), {p.x + cosf(a) * o, p.y + sinf(a) * o}, org, rot, size, size * 0.02f, M_INK);
    }
    DrawTextPro(gFont, s.c_str(), p, org, rot, size, size * 0.02f, fill);
}

// a rounded sticker: hard shadow, ink outline, fill with a lighter top half
static void sticker(Rectangle r, Color fill, float k, float round = 0.35f) {
    float o = 3.5f * k;
    DrawRectangleRounded({r.x + 2 * k, r.y + 6 * k, r.width, r.height}, round, 10, fadeC(M_INK, 0.45f));
    DrawRectangleRounded({r.x - o, r.y - o, r.width + 2 * o, r.height + 2 * o}, round, 10, M_INK);
    DrawRectangleRounded(r, round, 10, fill);
    if (r.height > 90 * k) return;  // panels stay flat; the shine is for buttons
    Rectangle top = {r.x + r.height * 0.18f, r.y + r.height * 0.1f, r.width - r.height * 0.36f, r.height * 0.32f};
    DrawRectangleRounded(top, 1, 8, fadeC(WHITE, 0.32f));
}

static Rectangle scaled(Rectangle r, float s) {
    return {r.x + r.width * (1 - s) / 2, r.y + r.height * (1 - s) / 2, r.width * s, r.height * s};
}

// sky, slow diagonal stripes and a chequered band along the bottom
static void brightBackdrop(float t) {
    float sw = GetScreenWidth(), sh = GetScreenHeight(), k = uiScale();
    DrawRectangleGradientV(0, 0, (int)sw, (int)sh, M_SKY_TOP, M_SKY_LOW);
    float gap = 90 * k, w = 34 * k, off = fmodf(t * 30 * k, gap);
    for (float x = -sh - gap + off; x < sw + gap; x += gap) {
        Vector2 a = {x, sh}, b = {x + sh, 0}, c = {x + sh + w, 0}, d = {x + w, sh};
        tri(a, c, b, fadeC(WHITE, 0.08f));
        tri(a, d, c, fadeC(WHITE, 0.08f));
    }
    float cs = 16 * k, coff = fmodf(t * 40 * k, 2 * cs);  // chequered strips down both edges
    for (int side = 0; side < 2; side++) {
        float x0 = side ? sw - 2 * cs : 0;
        DrawRectangle((int)(side ? x0 - 4 * k : 2 * cs), 0, (int)(4 * k), (int)sh, M_INK);
        for (int col = 0; col < 2; col++)
            for (float y = -2 * cs + coff; y < sh; y += cs) {
                int iy = (int)lroundf((y - coff) / cs);
                DrawRectangleRec({x0 + col * cs, y, cs + 1, cs + 1}, ((iy + col) & 1) ? M_INK : M_PAPER);
            }
    }
}

// rays turning slowly behind something
static void sunburst(Vector2 c, float radius, float rot, Color a, Color b) {
    const int n = 18;
    DrawCircleV(c, radius, b);
    for (int i = 0; i < n; i += 2) {
        float a0 = rot + i * 2 * PI / n, a1 = rot + (i + 1) * 2 * PI / n;
        tri(c, {c.x + cosf(a1) * radius, c.y + sinf(a1) * radius}, {c.x + cosf(a0) * radius, c.y + sinf(a0) * radius}, a);
    }
}

// a round arrow button that nods in its direction
static bool arrowButton(Vector2 c, float r, int dir, float t, const MenuInput &in, float k) {
    c.x += dir * sinf(t * 6) * 4 * k;
    bool over = CheckCollisionPointCircle(in.mouse, c, r * 1.2f);
    float s = over ? 1.1f : 1;
    DrawCircleV({c.x + 2 * k, c.y + 6 * k}, r * s, fadeC(M_INK, 0.45f));
    DrawCircleV(c, r * s + 3.5f * k, M_INK);
    DrawCircleV(c, r * s, M_SUN);
    float q = r * 0.45f;
    Vector2 tip = {c.x + dir * q * 1.1f, c.y}, u = {c.x - dir * q * 0.7f, c.y - q}, d = {c.x - dir * q * 0.7f, c.y + q};
    tri(tip, u, d, M_INK);
    return in.click && over;
}

// ------------------------------------------------------------------ generic list
struct Row {
    std::string label, value;
    Color col = C_WHITE;
    float bar = -1;  // 0..1 draws a slider
    Row(std::string l, std::string v = "", Color c = C_WHITE, float b = -1) : label(std::move(l)), value(std::move(v)), col(c), bar(b) {}
};

// Draws a vertical list and handles keys, mouse and pad. Returns the row confirmed, or -1.
// delta: -1/+1 when left/right (or a click on the value) changes the selected row's value.
// Rows are chunky stickers; the selected one turns sunny yellow and springs when it is picked.
static float sListPop = 9;
static int sListSel = -1;
static int list(MenuInput &in, int &sel, const std::vector<Row> &rows, float cx, float y0, float w, int &delta, float rowH = 54, float rowGap = 10) {
    float k = uiScale(), rh = rowH * k, gap = rowGap * k;
    int n = (int)rows.size();
    delta = 0;
    sel = std::max(0, std::min(n - 1, sel));
    if (in.up) sel = (sel + n - 1) % n;
    if (in.down) sel = (sel + 1) % n;
    if (sel != sListSel) { sListSel = sel; sListPop = 0; }
    sListPop += GetFrameTime();
    int hit = -1;
    float ts = std::min(26.f, rowH * 0.5f) * k;
    for (int i = 0; i < n; i++) {
        Rectangle r = {cx - w / 2, y0 + i * (rh + gap), w, rh};
        bool over = CheckCollisionPointRec(in.mouse, r);
        if (over && in.mouseMoved) sel = i;
        if (over && in.click) {
            sel = i;
            if (rows[i].value.empty()) hit = i;
            else delta = in.mouse.x > r.x + r.width / 2 ? 1 : -1;
        }
    }
    for (int i = 0; i < n; i++) {
        Rectangle r = {cx - w / 2, y0 + i * (rh + gap), w, rh};
        bool hl = i == sel;
        if (hl) r = scaled(r, spring(sListPop, 0.07f) + 0.03f);
        sticker(r, hl ? M_SUN : M_PAPER, k, 0.45f);
        Color tc = rows[i].col.r == C_WHITE.r && rows[i].col.g == C_WHITE.g ? M_INK : rows[i].col.r == C_PINK.r && rows[i].col.g == C_PINK.g ? M_BERRY : rows[i].col;
        float ty = r.y + (r.height - ts) / 2 - 1 * k;
        if (hl) {  // a little ink pointer that nods towards the row
            float px = r.x - 22 * k + sinf(sListPop * 7) * 4 * k, py = r.y + r.height / 2;
            tri({px + 14 * k, py}, {px, py - 10 * k}, {px, py + 10 * k}, M_INK);
        }
        if (rows[i].value.empty()) {
            ink(rows[i].label, cx, r.y + (r.height - ts * 1.15f) / 2 - 1 * k, ts * 1.15f, tc, 1);
        } else if (rows[i].bar >= 0) {
            ink(rows[i].label, r.x + 26 * k, ty, ts, tc);
            float bw = w * 0.34f, bx = r.x + r.width - 24 * k - bw - textW(rows[i].value, ts) - 18 * k, by = r.y + r.height / 2 - 8 * k;
            for (int s2 = 0; s2 < 10; s2++) {
                float sx = bx + s2 * bw / 10;
                bool on = (s2 + 0.5f) / 10.f < rows[i].bar;
                Rectangle seg = {sx, by, bw / 10 - 3 * k, 16 * k};
                DrawRectangleRounded(seg, 0.4f, 4, on ? (s2 < 5 ? mixC(M_MINT, M_SUN, s2 / 4.f) : mixC(M_TANGERINE, M_BERRY, (s2 - 5) / 4.f)) : fadeC(M_INK, 0.12f));
                if (on) DrawRectangleRoundedLinesEx(seg, 0.4f, 4, 1.5f * k, M_INK);
            }
            ink(rows[i].value, r.x + r.width - 24 * k, ty, ts, hl ? M_INK : M_GRAPE, 2);
        } else {
            ink(rows[i].label, r.x + 26 * k, ty, ts, tc);
            ink("<  " + rows[i].value + "  >", r.x + r.width - 24 * k, ty, ts, hl ? M_INK : M_GRAPE, 2);
        }
    }
    if (in.confirm && hit < 0) {
        if (rows[sel].value.empty()) hit = sel;
        else delta = 1;
    }
    if (in.left) delta = -1;
    if (in.right) delta = 1;
    if (delta != 0 && rows[sel].value.empty()) delta = 0;
    if (delta != 0) sListPop = 0.05f;  // a small kick when a value changes
    return hit;
}

static void dim(float a) { DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), fadeC(C_INK, a)); }

// The heading: every letter bobs on its own beat, in turns of sunny colours, with an ink outline.
static void title(const std::string &s, float y, float size) {
    float k = uiScale(), cx = GetScreenWidth() / 2.f, sz = size * k, t = (float)GetTime();
    static const Color cols[] = {M_SUN, M_TANGERINE, M_BERRY, M_MINT, {90, 200, 255, 255}};
    float total = textW(s, sz), x = cx - total / 2;
    int ci = 0;
    for (size_t i = 0; i < s.size(); i++) {
        std::string ch(1, s[i]);
        float cw = textW(ch, sz) + sz * 0.02f;
        if (s[i] != ' ') {
            float bob = sinf(t * 4 + i * 0.55f) * 5 * k, rot = sinf(t * 3 + i * 0.8f) * 4;
            outlined(ch, x + cw / 2, y + bob, sz, cols[ci++ % 5], 1, rot);
        }
        x += cw;
    }
}

static void statBar(const char *name, const std::string &val, float v, float x, float y, float w, Color col = M_MINT) {
    float k = uiScale();
    ink(name, x, y, 19 * k, fadeC(M_INK, 0.75f));
    float lx = x + 112 * k, lw = w - 112 * k - (val.empty() ? 0 : 92 * k);
    Rectangle r = {lx, y + 4 * k, lw, 15 * k};
    DrawRectangleRounded(r, 1, 8, fadeC(M_INK, 0.12f));
    Rectangle f = {r.x, r.y, r.width * clampf(v, 0.06f, 1), r.height};
    DrawRectangleRounded(f, 1, 8, col);
    DrawRectangleRounded({f.x + 4 * k, f.y + 2 * k, std::max(0.f, f.width - 8 * k), f.height * 0.3f}, 1, 6, fadeC(WHITE, 0.4f));
    DrawRectangleRoundedLinesEx(f, 1, 8, 2 * k, M_INK);
    if (!val.empty()) ink(val, x + w, y, 19 * k, M_INK, 2);
}

// splits text into lines no wider than w
static std::vector<std::string> wrap(const std::string &s, float size, float w) {
    std::vector<std::string> out;
    std::istringstream words(s);
    std::string word, line;
    while (words >> word) {
        std::string tryL = line.empty() ? word : line + " " + word;
        if (!line.empty() && textW(tryL, size) > w) { out.push_back(line); line = word; }
        else line = tryL;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

void trackMap(const Track &tr, Rectangle box, float lineW, Color col, bool raceLine) {
    float sx = box.width / (tr.maxX - tr.minX), sz = box.height / (tr.maxZ - tr.minZ), s = std::min(sx, sz);
    float ox = box.x + box.width / 2 - (tr.minX + tr.maxX) / 2 * s, oz = box.y + box.height / 2 - (tr.minZ + tr.maxZ) / 2 * s;
    auto P = [&](Vector2 p) { return Vector2{ox + p.x * s, oz + p.y * s}; };
    int n = (int)tr.pts.size();
    for (int i = 0; i < n; i++) DrawLineEx(P(tr.pts[i]), P(tr.pts[(i + 1) % n]), lineW, col);
    for (int i = 0; i < n; i++) DrawCircleV(P(tr.pts[i]), lineW / 2, col);
    if (raceLine) {
        for (int i = 0; i < n; i++) {
            int j = (i + 1) % n;
            Vector2 a = tr.pts[i] + rightOfDir(tr.tan[i]) * tr.rl[i], b = tr.pts[j] + rightOfDir(tr.tan[j]) * tr.rl[j];
            DrawLineEx(P(a), P(b), std::max(1.f, lineW * 0.18f), fadeC(C_PINK, 0.9f));
        }
    }
    Vector2 f0 = P(tr.pointAt(0)), t0 = tr.tangentAt(0);
    Vector2 side = {-t0.y, t0.x};
    DrawLineEx(f0 - side * (lineW * 0.9f), f0 + side * (lineW * 0.9f), lineW * 0.45f, C_YELLOW);
}

// stat ranges across the roster, for the bars
struct StatRange { float lo = 1e9f, hi = -1e9f; void add(float v) { lo = std::min(lo, v); hi = std::max(hi, v); } float of(float v) const { return 0.08f + 0.92f * (v - lo) / std::max(1e-4f, hi - lo); } };

// a small preview of every track, built once
static Track &previewTrack(int id) {
    static Track t[MAX_TRACKS];
    static bool built[MAX_TRACKS] = {};
    if (!built[id]) { t[id].buildDef(id); built[id] = true; }
    return t[id];
}

// ------------------------------------------------------------------ main menu
MenuAct Menu::main(MenuInput &in, Prefs &p, const Records &r, Renderer &rd, bool desktop) {
    float k = uiScale(), sw = GetScreenWidth(), sh = GetScreenHeight(), cx = sw / 2;
    t += GetFrameTime();
    int delta = 0;
    MenuAct act = MA_NONE;
    previewTrack = screen == SC_TRACK ? sel : -1;

    if (sel != popSel || screen != popScreen) { popSel = sel; popScreen = screen; popT = 0; }
    popT += GetFrameTime();
    auto skyVeil = [&](float depth) {  // daylight pouring over the top of the race behind
        dim(0.15f);
        DrawRectangleGradientV(0, 0, (int)sw, (int)(depth * k), fadeC(M_SKY_TOP, 0.9f), fadeC(M_SKY_TOP, 0));
    };

    if (screen == SC_MAIN) {
        skyVeil(260);
        title("STREET RATS", 30 * k, 100);
        std::string sub = "street racing after dark";
        float subW = textW(sub, 24 * k) + 40 * k;
        Rectangle chip = scaled({cx - subW / 2, 140 * k, subW, 38 * k}, 1 + 0.03f * sinf(t * 3));
        sticker(chip, M_BERRY, k, 1);
        ink(sub, cx, chip.y + chip.height / 2 - 13 * k, 24 * k, M_PAPER, 1);
        std::vector<Row> rows = {{"RACE"}, {"TRACK: " + std::string(TRACKS[p.race.track].name)}, {"CAR: " + std::string(CARS[p.race.car].name)},
                                 {"RACE SETUP"}, {"OPTIONS"}, {"HOW TO PLAY"}};
        if (desktop) rows.push_back({"QUIT", "", C_PINK});
        int h = list(in, sel, rows, cx, 204 * k, 440 * k, delta, 50, 9);
        if (h == 0) act = MA_START;
        if (h == 1) { go(SC_TRACK); sel = p.race.track; }
        if (h == 2) { go(SC_CAR); sel = p.race.car; }
        if (h == 3) go(SC_SETUP);
        if (h == 4) go(SC_OPTIONS);
        if (h == 5) go(SC_HELP);
        if (h == 6) act = MA_QUIT;
        std::string rec = "BEST SCORE " + commas(r.bestScore) + "     WINS " + std::to_string(r.wins) + " / " + std::to_string(r.races);
        float rw = textW(rec, 20 * k) + 36 * k;
        sticker({cx - rw / 2, sh - 96 * k, rw, 32 * k}, M_PAPER, k, 1);
        ink(rec, cx, sh - 96 * k + 5 * k, 20 * k, M_INK, 1);
        hints({{"select", "ENTER", GAMEPAD_BUTTON_RIGHT_FACE_DOWN}, {"move", "ARROWS", 101}, {desktop ? "quit" : "back", "ESC", GAMEPAD_BUTTON_RIGHT_FACE_RIGHT}},
              cx, sh - 30 * k, 22 * k);
        if (in.back && desktop) act = MA_QUIT;
    } else if (screen == SC_TRACK) {
        int n = numTracks();
        if (in.left || in.prevTab || in.up) sel = (sel + n - 1) % n;
        if (in.right || in.nextTab || in.down) sel = (sel + 1) % n;
        bool choose = in.confirm;
        // postcards along the bottom; the chosen one hops up and turns sunny
        float cw = 196 * k, ch = 150 * k, gap = 22 * k, cy = 500 * k, x0 = cx - (n * cw + (n - 1) * gap) / 2;
        for (int i = 0; i < n; i++) {
            Rectangle cr = {x0 + i * (cw + gap), cy, cw, ch};
            if (in.click && CheckCollisionPointRec(in.mouse, cr)) {
                if (i == sel) choose = true;
                else sel = i;
            }
        }
        Rectangle info = {cx + 70 * k, 100 * k, 540 * k, 370 * k};
        if (in.click && CheckCollisionPointRec(in.mouse, info)) choose = true;
        previewTrack = sel;
        skyVeil(200);
        title("CHOOSE TRACK", 22 * k, 60);
        for (int i = 0; i < n; i++) {
            bool on = i == sel;
            Rectangle cr = {x0 + i * (cw + gap), cy, cw, ch};
            if (on) { cr = scaled(cr, spring(popT, 0.1f) + 0.1f); cr.y -= 16 * k + sinf(t * 4) * 3 * k; }
            sticker(cr, on ? M_SUN : M_PAPER, k, 0.18f);
            trackMap(::previewTrack(i), {cr.x + 18 * k, cr.y + 12 * k, cr.width - 36 * k, cr.height - 50 * k}, (on ? 5.f : 4.f) * k, M_INK);
            ink(TRACKS[i].name, cr.x + cr.width / 2, cr.y + cr.height - 32 * k, 16 * k, on ? M_INK : fadeC(M_INK, 0.75f), 1);
        }
        const Track &tr = ::previewTrack(sel);
        const TrackDef &d = TRACKS[sel];
        Rectangle ib = scaled(info, spring(popT, 0.03f));
        sticker(ib, M_PAPER, k, 0.08f);
        float x = ib.x + 28 * k, y = ib.y + 18 * k, iw = ib.width - 56 * k;
        outlined(d.name, x, y, 42 * k, M_SUN);
        y += 56 * k;
        for (auto &ln : wrap(d.blurb, 20 * k, iw)) { ink(ln, x, y, 20 * k, M_INK); y += 26 * k; }
        float condW = textW(d.conditions, 17 * k) + 24 * k;
        sticker({x, y + 4 * k, condW, 28 * k}, M_GRAPE, k, 1);
        ink(d.conditions, x + 12 * k, y + 8 * k, 17 * k, M_PAPER);
        y += 44 * k;
        auto line = [&](const char *a, const std::string &b) {
            ink(a, x, y, 19 * k, fadeC(M_INK, 0.6f));
            ink(b, x + iw, y, 19 * k, M_INK, 2);
            y += 27 * k;
        };
        char b[64];
        snprintf(b, sizeof b, "%.2f km", tr.length * METRES / 1000.f);
        line("LENGTH", b);
        line("CORNERS", std::to_string(tr.corners) + (tr.hairpins ? "   (" + std::to_string(tr.hairpins) + " hairpins)" : std::string()));
        snprintf(b, sizeof b, "%d m", (int)(tr.longestStraight * TILE * METRES));
        line("LONGEST STRAIGHT", b);
        snprintf(b, sizeof b, "%d%%", (int)lroundf(d.grip * 100));
        line("GRIP", b);
        static const char *busy[] = {"QUIET", "NORMAL", "BUSY"};
        line("TRAFFIC", busy[d.traffic]);
        std::string rec = r.bestLap[sel] > 0 ? lapTime(r.bestLap[sel]) + "  (" + r.bestLapCar[sel] + ")" : "no lap yet";
        line("YOUR RECORD", rec);
        hints({{"choose", "ENTER", GAMEPAD_BUTTON_RIGHT_FACE_DOWN}, {"browse", "< >", GAMEPAD_BUTTON_RIGHT_TRIGGER_1}, {"back", "ESC", GAMEPAD_BUTTON_RIGHT_FACE_RIGHT}},
              cx, sh - 24 * k, 20 * k);
        if (choose) { p.race.track = sel; p.save(); go(SC_MAIN); sel = 1; }
        else if (in.back) { go(SC_MAIN); sel = 1; }
    } else if (screen == SC_CAR) {
        // a showroom of its own: wipe the race behind (colour and depth) so nothing cuts through the car
        rlDrawRenderBatchActive();
        rlClearScreenBuffers();
        brightBackdrop(t);
        int n = numCars();
        if (in.left || in.prevTab) sel = (sel + n - 1) % n;
        if (in.right || in.nextTab) sel = (sel + 1) % n;
        if (arrowButton({cx - 520 * k, 250 * k}, 38 * k, -1, t, in, k)) sel = (sel + n - 1) % n;
        if (arrowButton({cx + 520 * k, 250 * k}, 38 * k, 1, t, in, k)) sel = (sel + 1) % n;
        if (sel != popSel) { popSel = sel; popT = 0; }

        // the turntable gets its own viewport, the same shape as the screen, above the stats
        float vh = 330 * k, vw = vh * sw / sh, vx = (sw - vw) / 2, vy = 70 * k;
        sunburst({cx, vy + vh * 0.55f}, 330 * k, t * 0.12f, fadeC(WHITE, 0.28f), fadeC(WHITE, 0.1f));
        title("CHOOSE YOUR RIDE", 18 * k, 56);

        Camera3D c{};
        c.position = {4.3f, 2.1f, 4.3f};
        c.target = {0, 0.35f, 0};
        c.up = {0, 1, 0};
        c.fovy = 36;
        c.projection = CAMERA_PERSPECTIVE;
        const CarSpec &s = CARS[sel];
        Car show;
        show.spec = s;
        show.paint = defaultPaint(s.model);
        show.yaw = t * 0.7f;
        float hop = popT < 0.42f ? sinf(popT / 0.42f * PI) * 0.45f : 0;  // a new car drops in with a hop
        float px = GetRenderWidth() / sw, py = GetRenderHeight() / sh;  // high-DPI screens
        rlDrawRenderBatchActive();
        rlViewport((int)(vx * px), (int)((sh - vy - vh) * py), (int)(vw * px), (int)(vh * py));
        BeginMode3D(c);
        DrawCylinder({0, -0.36f, 0}, 2.86f, 2.9f, 0.06f, 48, M_INK);
        DrawCylinder({0, -0.3f, 0}, 2.6f, 2.78f, 0.26f, 48, M_SUN);
        DrawCylinderWires({0, -0.3f, 0}, 2.78f, 2.78f, 0.0f, 48, M_INK);
        DrawCylinder({0, -0.05f, 0}, 2.45f, 2.45f, 0.02f, 48, M_PAPER);
        DrawCylinderWires({0, -0.04f, 0}, 2.45f, 2.45f, 0.01f, 48, M_INK);
        rlPushMatrix();
        rlTranslatef(0, hop, 0);
        rd.drawShowroomCar(show, c.position);
        rlPopMatrix();
        EndMode3D();
        rlViewport(0, 0, GetRenderWidth(), GetRenderHeight());

        int pi = perfIndex(s);
        float y = 404 * k;
        std::string nm = s.name;
        float nw = textW(nm, 50 * k), bw = 100 * k;
        float x0 = cx - (nw + bw + 22 * k) / 2;
        Rectangle badge = scaled({x0, y + 6 * k, bw, 44 * k}, spring(popT, 0.25f));
        sticker(badge, classColor(pi), k, 0.4f);
        ink(std::string(perfClass(pi)) + " " + std::to_string(pi), badge.x + badge.width / 2, badge.y + badge.height / 2 - 13 * k, 26 * k, M_INK, 1);
        outlined(nm, x0 + bw + 22 * k, y + 2 * k + (1 - spring(popT, 0.4f)) * 30 * k, 50 * k, M_SUN);

        Rectangle panel = {cx - 480 * k, 470 * k, 960 * k, 180 * k};
        sticker(panel, M_PAPER, k, 0.12f);
        y = panel.y + 12 * k;
        char info[96];
        snprintf(info, sizeof info, "%s   -   %s   -   %d kg   -   %d / %d", s.family, driveName(s.drive), (int)(s.mass * 1000), sel + 1, n);
        ink(info, cx, y, 19 * k, M_GRAPE, 1);
        y += 26 * k;
        ink(s.blurb, cx, y, 21 * k, M_INK, 1);
        y += 40 * k;

        static StatRange top, acc, han, grp, brk, dri;
        static bool ranged = false;
        if (!ranged) {
            for (auto &q : CARS) { top.add(q.top); acc.add(q.accel); han.add(q.steer); grp.add(q.grip); brk.add(q.brake); dri.add(1 / q.driftGrip); }
            ranged = true;
        }
        float colW = 430 * k, lx = cx - colW - 20 * k, rx = cx + 20 * k;
        char kmh[32];
        snprintf(kmh, sizeof kmh, "%d km/h", (int)lroundf(s.top * KMH));
        statBar("TOP SPEED", kmh, top.of(s.top), lx, y, colW, M_BERRY);
        statBar("ACCEL", "", acc.of(s.accel), lx, y + 28 * k, colW, M_TANGERINE);
        statBar("HANDLING", "", han.of(s.steer), lx, y + 56 * k, colW, M_SUN);
        statBar("GRIP", "", grp.of(s.grip), rx, y, colW, M_MINT);
        statBar("BRAKES", "", brk.of(s.brake), rx, y + 28 * k, colW, {90, 200, 255, 255});
        statBar("DRIFT", "", dri.of(1 / s.driftGrip), rx, y + 56 * k, colW, M_GRAPE);
        hints({{"choose", "ENTER", GAMEPAD_BUTTON_RIGHT_FACE_DOWN}, {"browse", "< >", GAMEPAD_BUTTON_RIGHT_TRIGGER_1}, {"back", "ESC", GAMEPAD_BUTTON_RIGHT_FACE_RIGHT}},
              cx, sh - 26 * k, 20 * k);
        if (in.confirm || (in.click && in.mouse.y > 390 * k && in.mouse.y < 660 * k)) { p.race.car = sel; p.save(); go(SC_MAIN); sel = 2; }
        if (in.back) { go(SC_MAIN); sel = 2; }
    } else if (screen == SC_SETUP) {
        brightBackdrop(t);
        title("RACE SETUP", 36 * k, 64);
        static const char *traffic[] = {"OFF", "ONE-WAY", "TWO-WAY"}, *dens[] = {"LIGHT", "NORMAL", "HEAVY"};
        char ai[48];
        snprintf(ai, sizeof ai, "%d  %s", p.race.ai, aiLabel(p.race.ai));
        const DiffInfo &di = DIFFS[p.race.diff];
        std::vector<Row> rows = {{"Difficulty", di.name, di.col, (p.race.diff + 1) / (float)numDiffs()},
                                 {"Laps", std::to_string(p.race.laps)},
                                 {"Rivals", std::to_string(p.race.rivals)},
                                 {"Rival skill", ai, C_WHITE, p.race.ai / 10.f},
                                 {"Cops", p.race.cops ? "ON" : "OFF"},
                                 {"Traffic", traffic[p.race.traffic]},
                                 {"Traffic density", dens[p.race.density]},
                                 {"Traffic keeps", p.race.driveLeft ? "LEFT" : "RIGHT"},
                                 {"BACK"}};
        int h = list(in, sel, rows, cx, 140 * k, 640 * k, delta, 48, 8);
        if (delta) {
            switch (sel) {
                case 0: p.race.diff = std::max(0, std::min(numDiffs() - 1, p.race.diff + delta)); break;
                case 1: p.race.laps = (p.race.laps + delta + 4) % 5 + 1; break;
                case 2: p.race.rivals = (p.race.rivals + delta + 6) % 6; break;
                case 3: p.race.ai = std::max(1, std::min(10, p.race.ai + delta)); break;
                case 4: p.race.cops = !p.race.cops; break;
                case 5: p.race.traffic = (p.race.traffic + delta + 3) % 3; break;
                case 6: p.race.density = (p.race.density + delta + 3) % 3; break;
                case 7: p.race.driveLeft = !p.race.driveLeft; break;
            }
            p.save();
        }
        static const char *help[] = {di.desc, "How many laps.", "How many AI racers line up with you (0 to 5).",
                                     "1-2 rookie ... 9-10 legend. Faster lines, later braking, better racecraft, faster cars.",
                                     "Speed past a patrol car and the chase is on.", "Two-way puts oncoming cars in the other lanes. Near misses with them pay double.",
                                     "How many civilian cars are out.", "Which side of the road traffic drives on (Jamaica and Japan keep left).", ""};
        ink(help[std::max(0, std::min(8, sel))], cx, 604 * k, 20 * k, M_INK, 1);
        hints({{"change", "< >", 101}, {"back", "ESC", GAMEPAD_BUTTON_RIGHT_FACE_RIGHT}}, cx, sh - 34 * k, 22 * k);
        if (h == (int)rows.size() - 1 || in.back) { p.save(); go(SC_MAIN); sel = 3; }
    } else if (screen == SC_OPTIONS) {
        brightBackdrop(t);
        title("OPTIONS", 40 * k, 64);
        static const char *cams[] = {"CHASE", "FAR", "HOOD"};
        std::vector<Row> rows = {{"Volume", std::to_string(p.volume * 10) + "%"}, {"Camera", cams[p.camera]}, {"Controller rumble", p.rumble ? "ON" : "OFF"}};
        if (desktop) rows.push_back({"Fullscreen", p.fullscreen ? "ON" : "OFF"});
        const int plugRow = (int)rows.size();
        rows.push_back({"Plugins", std::to_string(plugins().size()) + " found"});
        rows.push_back({"BACK"});
        int h = list(in, sel, rows, cx, 160 * k, 600 * k, delta, 52, 10);
        if (delta) {
            switch (sel) {
                case 0: p.volume = std::max(0, std::min(10, p.volume + delta)); break;
                case 1: p.camera = (p.camera + delta + CAM_COUNT) % CAM_COUNT; break;
                case 2: p.rumble = !p.rumble; gInput.rumbleOn = p.rumble; if (p.rumble) gInput.rumble(0.6f, 0.6f, 0.25f); break;
                case 3: if (desktop) { p.fullscreen = !p.fullscreen; act = MA_FULLSCREEN; } break;
            }
            p.save();
        }
        std::string pad = gInput.pad >= 0 ? "Controller: " + gInput.padName : "No controller connected. Plug one in at any time.";
        ink(pad, cx, 520 * k, 22 * k, fadeC(M_INK, gInput.pad >= 0 ? 1.f : 0.7f), 1);
        hints({{"change", "< >", 101}, {"back", "ESC", GAMEPAD_BUTTON_RIGHT_FACE_RIGHT}}, cx, sh - 34 * k, 22 * k);
        if (h == plugRow) { go(SC_PLUGINS); return act; }
        if (h == (int)rows.size() - 1 || in.back) { p.save(); go(SC_MAIN); sel = 4; }
    } else if (screen == SC_PLUGINS) {
        // every plugin folder that was found: switch one on or off (it applies on the next start),
        // and see what it added or why parts of it were skipped
        brightBackdrop(t);
        title("PLUGINS", 40 * k, 64);
        auto &pl = plugins();
        std::vector<Row> rows;
        for (auto &pi : pl) {
            std::string v = !pi.loaded ? "BROKEN" : pi.enabled ? "ON" : "OFF";
            if (pi.loaded && !pi.errors.empty()) v += "  (" + std::to_string(pi.errors.size()) + " skipped)";
            rows.push_back({pi.name.substr(0, 24) + "  v" + pi.version, v, pi.errors.empty() ? C_WHITE : C_PINK});
        }
        rows.push_back({"BACK"});
        int show = std::min((int)rows.size(), 7);  // the list scrolls around the selection
        int first = std::max(0, std::min(sel - show / 2, (int)rows.size() - show));
        std::vector<Row> vis(rows.begin() + first, rows.begin() + first + show);
        int vsel = sel - first, vdelta = 0;
        int h = list(in, vsel, vis, cx, 130 * k, 820 * k, vdelta, 48, 8);
        sel = std::max(0, std::min((int)rows.size() - 1, vsel + first));
        if (h >= 0) h += first;
        bool onPlugin = sel < (int)pl.size();
        if (onPlugin && (vdelta || (h == sel && h < (int)pl.size()))) {
            PluginInfo &pi = pl[sel];
            if (pi.loaded) setPluginEnabled(pi.id, !pi.enabled);
        }
        std::string info, info2;
        if (onPlugin) {
            const PluginInfo &pi = pl[sel];
            info = "by " + pi.author + ".  " + std::to_string(pi.cars) + " cars, " + std::to_string(pi.tracks) + " tracks, " +
                   std::to_string(pi.diffs) + " difficulty levels" + (pi.rivals ? ", rival names" : "") + ".  " + pi.description;
            info2 = !pi.errors.empty() ? pi.errors[0] : !pi.warnings.empty() ? pi.warnings[0] : "Switching a plugin on or off takes effect the next time you start the game.";
        } else {
            info = pl.empty() ? "No plugins yet. Put plugin folders in:" : "Plugin folders:";
            for (auto &d : pluginDirs()) info2 += (info2.empty() ? "" : "   ") + d;
        }
        if (info.size() > 110) info = info.substr(0, 107) + "...";
        if (info2.size() > 120) info2 = info2.substr(0, 117) + "...";
        ink(info, cx, 560 * k, 20 * k, M_INK, 1);
        ink(info2, cx, 592 * k, 18 * k, fadeC(M_INK, 0.7f), 1);
        hints({{"on / off", "ENTER", GAMEPAD_BUTTON_RIGHT_FACE_DOWN}, {"back", "ESC", GAMEPAD_BUTTON_RIGHT_FACE_RIGHT}}, cx, sh - 34 * k, 22 * k);
        if ((h == (int)rows.size() - 1) || in.back) { go(SC_OPTIONS); sel = 0; }
    } else if (screen == SC_HELP) {
        brightBackdrop(t);
        sticker({cx - 570 * k, 96 * k, 1140 * k, 500 * k}, M_PAPER, k, 0.06f);
        title("HOW TO PLAY", 26 * k, 56);
        float x = cx - 540 * k, y = 104 * k, ls = 31 * k;
        ink("KEYBOARD", x + 470 * k, y, 20 * k, fadeC(M_INK, 0.55f), 2);
        ink("CONTROLLER", x + 520 * k, y, 20 * k, fadeC(M_INK, 0.55f));
        y += 30 * k;
        auto line = [&](const char *act, const char *keys, const char *pad) {
            ink(act, x, y, 22 * k, M_GRAPE);
            ink(keys, x + 470 * k, y, 22 * k, M_INK, 2);
            ink(pad, x + 520 * k, y, 22 * k, M_INK);
            y += ls;
        };
        line("Accelerate", "W / UP", "RT");
        line("Brake, reverse", "S / DOWN", "LT");
        line("Steer", "A D / LEFT RIGHT", "left stick or d-pad");
        line("Drift", "turn hard at speed", "full lock at speed");
        line("Nitro", "SHIFT / SPACE / N", "A, X or RB");
        line("Back onto the road", "R", "Y");
        line("Look back", "B / Q", "LB or B");
        line("Change camera", "C", "VIEW / SELECT");
        line("Pause", "ESC / P", "START");
        y += 12 * k;
        auto tip = [&](const char *a, const char *b) {
            ink(a, x, y, 20 * k, M_BERRY);
            ink(b, x + 150 * k, y, 20 * k, M_INK);
            y += 27 * k;
        };
        tip("NITRO", "fills when you drift, draft behind a rival, near-miss traffic or escape the cops");
        tip("DRIFT", "steer at full lock at speed to break loose; hold the slide, up to x5. A wall loses it");
        tip("TRAFFIC", "two-way streets: oncoming near misses pay double. Head-on hits hurt");
        tip("COPS", "speed past a patrol car and the chase is on. Stopped next to a cop = BUSTED");
        tip("CARS", "every stat counts: grip for bends, brakes for late braking, AWD for snow");
        if (in.back || in.confirm || in.click) { go(SC_MAIN); sel = 5; }
        hints({{"back", "ESC", GAMEPAD_BUTTON_RIGHT_FACE_RIGHT}}, cx, sh - 26 * k, 20 * k);
    }
    return act;
}

// ------------------------------------------------------------------ pause
MenuAct Menu::pause(MenuInput &in, const Game &g) {
    float k = uiScale(), cx = GetScreenWidth() / 2.f, sh = GetScreenHeight();
    dim(0.6f);
    title("PAUSED", 120 * k, 80);
    int delta = 0;
    std::vector<Row> rows = {{"RESUME"}, {"RESTART RACE"}, {"QUIT TO MENU", "", C_PINK}};
    int h = list(in, sel, rows, cx, 260 * k, 420 * k, delta);
    char b[160];
    snprintf(b, sizeof b, "%s   -   Lap %d/%d   %s   %s   -   rivals: %s %d", TRACKS[g.tr.id].name, std::max(1, std::min(g.set.laps, g.cars[0].lap + 1)),
             g.set.laps, ordinal(g.cars[0].place), lapTime(g.raceT).c_str(), aiLabel(g.set.ai), g.set.ai);
    text(b, cx, 480 * k, 22 * k, fadeC(C_WHITE, 0.7f), 1);
    hints({{"select", "ENTER", GAMEPAD_BUTTON_RIGHT_FACE_DOWN}, {"resume", "ESC", GAMEPAD_BUTTON_RIGHT_FACE_RIGHT}}, cx, sh - 40 * k, 22 * k);
    if (h == 0 || in.back) return MA_RESUME;
    if (h == 1) return MA_RESTART;
    if (h == 2) return MA_TO_MENU;
    return MA_NONE;
}

// ------------------------------------------------------------------ results
MenuAct Menu::results(MenuInput &in, const Game &g, bool newBestLap, bool newBestScore) {
    float k = uiScale(), cx = GetScreenWidth() / 2.f, sh = GetScreenHeight();
    t += GetFrameTime();
    dim(0.72f);
    bool busted = g.phase == P_RESULTS && g.bust >= 1;
    const Car &pl = g.cars[0];
    if (busted) title("BUSTED", 30 * k, 90);
    else title(pl.place == 1 ? "YOU WIN" : std::string("FINISHED ") + ordinal(pl.place), 30 * k, 80);
    text(TRACKS[g.tr.id].name, cx, 124 * k, 20 * k, C_CYAN, 1);

    // standings
    std::vector<const Car *> r;
    for (auto &c : g.cars) if (c.isRacer()) r.push_back(&c);
    std::sort(r.begin(), r.end(), [](const Car *a, const Car *b) { return a->place < b->place; });
    float x = cx - 600 * k, y = 160 * k;
    text("POS", x, y, 18 * k, fadeC(C_WHITE, 0.5f));
    text("DRIVER", x + 64 * k, y, 18 * k, fadeC(C_WHITE, 0.5f));
    text("BEST LAP", x + 470 * k, y, 18 * k, fadeC(C_WHITE, 0.5f), 2);
    text("TIME", x + 600 * k, y, 18 * k, fadeC(C_WHITE, 0.5f), 2);
    y += 30 * k;
    for (auto *c : r) {
        Color col = c->role == R_PLAYER ? C_YELLOW : C_WHITE;
        int pi = perfIndex(c->spec);
        text(ordinal(c->place), x, y, 25 * k, col);
        DrawRectangleRounded({x + 64 * k, y + 4 * k, 24 * k, 22 * k}, 0.3f, 4, classColor(pi));
        text(perfClass(pi), x + 76 * k, y + 4 * k, 18 * k, C_INK, 1);
        text(c->name + "  " + c->spec.name, x + 96 * k, y, 25 * k, col);
        text(lapTime(c->bestLap), x + 470 * k, y, 25 * k, col, 2);
        std::string tm = c->finished ? lapTime(c->finishTime) : (c->role == R_PLAYER && busted ? "BUSTED" : "DNF");
        text(tm, x + 600 * k, y, 25 * k, col, 2);
        y += 36 * k;
    }

    // score
    float sx = cx + 70 * k, sy = 160 * k;
    auto line = [&](const std::string &a, long long v, Color c) {
        text(a, sx, sy, 22 * k, fadeC(C_WHITE, 0.75f));
        text(commas(v), sx + 500 * k, sy, 22 * k, c, 2);
        sy += 32 * k;
    };
    text("SCORE", sx, sy, 18 * k, fadeC(C_WHITE, 0.5f));
    sy += 30 * k;
    line("Finishing position", g.placePts, C_CYAN);
    line("Drifting", g.driftTotal, C_PINK);
    line("Near misses (" + std::to_string(g.nearMisses) + ", " + std::to_string(g.oncomingMisses) + " oncoming)", g.nearPts, C_YELLOW);
    line("Police escapes (" + std::to_string(g.escapes) + ")", g.escapePts, C_CYAN);
    DrawLine((int)sx, (int)sy, (int)(sx + 500 * k), (int)sy, fadeC(C_WHITE, 0.4f));
    sy += 10 * k;
    text("TOTAL", sx, sy, 30 * k, C_WHITE);
    text(commas(g.score), sx + 500 * k, sy, 30 * k, C_YELLOW, 2);
    sy += 46 * k;
    char b[128];
    snprintf(b, sizeof b, "Best drift %s   Top heat %d   Crashes %d", commas(g.bestDrift).c_str(), (int)ceilf(g.maxHeat), g.crashes);
    text(b, sx, sy, 19 * k, fadeC(C_WHITE, 0.6f));
    bool blink = fmodf(t * 2, 1.f) < 0.6f;
    if (newBestLap && blink) text("NEW TRACK RECORD", sx, sy + 30 * k, 22 * k, C_GREEN);
    if (newBestScore && blink) text("NEW HIGH SCORE", sx + 260 * k, sy + 30 * k, 22 * k, C_GREEN);

    int delta = 0;
    std::vector<Row> rows = {{"RACE AGAIN"}, {"MAIN MENU"}};
    int h = list(in, sel, rows, cx, 556 * k, 380 * k, delta, 48, 8);
    hints({{"select", "ENTER", GAMEPAD_BUTTON_RIGHT_FACE_DOWN}, {"menu", "ESC", GAMEPAD_BUTTON_RIGHT_FACE_RIGHT}}, cx, sh - 22 * k, 20 * k);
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
    Rectangle box = {x + 12 * k, y + 12 * k, w - 24 * k, h - 24 * k};
    trackMap(tr, box, 5 * k, fadeC(C_WHITE, 0.35f));
    float sx = box.width / (tr.maxX - tr.minX), sz = box.height / (tr.maxZ - tr.minZ), s = std::min(sx, sz);
    float ox = box.x + box.width / 2 - (tr.minX + tr.maxX) / 2 * s, oz = box.y + box.height / 2 - (tr.minZ + tr.maxZ) / 2 * s;
    auto P = [&](Vector2 p) { return Vector2{ox + p.x * s, oz + p.y * s}; };
    for (size_t i = g.cars.size(); i-- > 0;) {
        const Car &c = g.cars[i];
        Color col = c.role == R_PLAYER ? C_YELLOW : c.role == R_COP ? (fmodf(g.t * 4, 1.f) < 0.5f ? C_RED : C_BLUE) : C_WHITE;
        if (c.role == R_COP && c.patrol) col = {120, 140, 255, 255};
        if (c.role == R_TRAFFIC) col = fadeC(c.dir < 0 ? C_ORANGE : C_WHITE, 0.4f);
        DrawCircleV(P(c.p), (c.role == R_PLAYER ? 5.5f : c.role == R_TRAFFIC ? 3.f : 4.f) * k, col);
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
    float frac = clampf(spd / 40.f, 0, 1);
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
        float grow = 1 + clampf(1 - (it->max - it->t) * 6, 0, 1) * 0.3f;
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
        bool pad = gInput.lastDevice == DEV_PAD && gInput.pad >= 0;
        text(touch ? "get ready" : pad ? "hold RT to rev" : "hold W to rev", cx, sh * 0.55f, 22 * k, fadeC(C_WHITE, 0.6f), 1);
    }
}
