#include "touch.hpp"

#include "ui.hpp"

void TouchControls::layout() {
    float sw = GetScreenWidth(), sh = GetScreenHeight(), k = uiScale();
    float b = 150 * k, m = 34 * k;
    left = {m, sh - b - m, b, b};
    right = {m * 1.6f + b, sh - b - m, b, b};
    gas = {sw - m - b, sh - b * 1.35f - m, b, b * 1.35f};           // tall pedal under the right thumb
    brake = {sw - m * 1.6f - b * 2, sh - b - m, b, b};
    nitro = {sw - m - b, sh - b * 1.35f - m * 1.6f - b * 0.7f, b, b * 0.7f};
    pause = {sw - 250 * k - 96 * k, 20 * k, 76 * k, 56 * k};  // beside the minimap, clear of the heat stars
}

CarInput TouchControls::read(float dt) {
    layout();
    std::vector<Vector2> pts;
    if (useFake) pts = fake;
    else
        for (int i = 0; i < GetTouchPointCount(); i++) pts.push_back(GetTouchPosition(i));
    bool l = false, r = false, ga = false, br = false, ni = false, pa = false;
    auto in = [&](Rectangle rc) {
        Rectangle g = {rc.x - 12, rc.y - 12, rc.width + 24, rc.height + 24};  // a little slack for thumbs
        for (auto &p : pts) if (CheckCollisionPointRec(p, g)) return true;
        return false;
    };
    l = in(left); r = in(right); ga = in(gas); br = in(brake); ni = in(nitro); pa = in(pause);
    static bool paWas = false;
    pausePressed = pa && !paWas;
    paWas = pa;

    CarInput c;
    c.steer = keySteer((r ? 1.f : 0.f) - (l ? 1.f : 0.f), steerSm, dt);
    c.brake = br ? 1.f : 0.f;
    c.throttle = ga && !br ? 1.f : 0.f;
    c.nitro = ni;
    return c;
}

static void button(Rectangle r, const char *label, Color c, bool on, float k) {
    DrawRectangleRounded(r, 0.35f, 8, fadeC(c, on ? 0.45f : 0.16f));
    DrawRectangleRoundedLinesEx(r, 0.35f, 8, 3 * k, fadeC(c, on ? 1.f : 0.6f));
    text(label, r.x + r.width / 2, r.y + r.height / 2 - 18 * k, 34 * k, fadeC(C_WHITE, on ? 1.f : 0.8f), 1);
}

void TouchControls::draw(const Car &pl, bool countdown) const {
    float k = uiScale();
    std::vector<Vector2> pts;
    if (useFake) pts = fake;
    else
        for (int i = 0; i < GetTouchPointCount(); i++) pts.push_back(GetTouchPosition(i));
    auto on = [&](Rectangle rc) {
        for (auto &p : pts) if (CheckCollisionPointRec(p, rc)) return true;
        return false;
    };
    button(left, "", C_CYAN, on(left), k);
    button(right, "", C_CYAN, on(right), k);
    for (int i = 0; i < 2; i++) {  // big arrows, drawn rather than typed
        Rectangle r = i ? right : left;
        float x = r.x + r.width / 2, y = r.y + r.height / 2, a = 30 * k, d = i ? 1.f : -1.f;
        Vector2 tip = {x + d * a, y}, t1 = {x - d * a * 0.6f, y - a}, t2 = {x - d * a * 0.6f, y + a};
        if (i) DrawTriangle(tip, t1, t2, fadeC(C_WHITE, 0.85f));
        else DrawTriangle(tip, t2, t1, fadeC(C_WHITE, 0.85f));
    }
    button(brake, "BRAKE", C_RED, on(brake), k);
    button(gas, "GAS", C_GREEN, on(gas), k);
    Rectangle nb = nitro;
    DrawRectangleRounded(nb, 0.35f, 8, fadeC(C_CYAN, 0.12f));
    DrawRectangleRounded({nb.x, nb.y + nb.height * (1 - pl.nitro), nb.width, nb.height * pl.nitro}, 0.35f, 8, fadeC(C_CYAN, 0.35f));
    DrawRectangleRoundedLinesEx(nb, 0.35f, 8, 3 * k, fadeC(C_CYAN, on(nitro) ? 1.f : 0.6f));
    text("NITRO", nb.x + nb.width / 2, nb.y + nb.height / 2 - 16 * k, 30 * k, C_WHITE, 1);
    DrawRectangleRounded(pause, 0.4f, 8, fadeC(C_INK, 0.55f));
    DrawRectangleRec({pause.x + pause.width / 2 - 12 * k, pause.y + 14 * k, 8 * k, pause.height - 28 * k}, C_WHITE);
    DrawRectangleRec({pause.x + pause.width / 2 + 4 * k, pause.y + 14 * k, 8 * k, pause.height - 28 * k}, C_WHITE);
    if (countdown) text("hold GAS to go  -  turn hard at speed to drift", GetScreenWidth() / 2.f, GetScreenHeight() * 0.62f, 22 * k, fadeC(C_WHITE, 0.7f), 1);
}
