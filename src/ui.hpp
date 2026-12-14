// HUD and menus. Everything is laid out for 1280x720 and scaled to the window.
#pragma once
#include "render.hpp"

extern Font gFont;

struct MenuInput {
    bool up = false, down = false, left = false, right = false, confirm = false, back = false;
    Vector2 mouse{0, 0};
    bool mouseMoved = false, click = false;
};

struct Records {
    float bestLap = 0;
    long long bestScore = 0;
    int races = 0, wins = 0;
    std::string path;
    void load();
    void save() const;
};

struct Prefs {
    RaceSettings race;
    int volume = 8;
    bool fullscreen = false;
    std::string path;
    void load();
    void save() const;
};

enum Screen { SC_MAIN, SC_CAR, SC_SETTINGS, SC_HELP };
enum MenuAct { MA_NONE, MA_START, MA_QUIT, MA_RESUME, MA_RESTART, MA_TO_MENU, MA_FULLSCREEN };

struct Menu {
    Screen screen = SC_MAIN;
    int sel = 0;
    float t = 0;
    MenuAct main(MenuInput &in, Prefs &p, const Records &r, Renderer &rd, bool desktop);
    MenuAct pause(MenuInput &in, const Game &g);
    MenuAct results(MenuInput &in, const Game &g, bool newBestLap, bool newBestScore);
    void go(Screen s) { screen = s; sel = 0; }
};

float uiScale();
void text(const std::string &s, float x, float y, float size, Color c, int align = 0);  // align 0 left, 1 centre, 2 right
void drawHUD(const Game &g, bool touch);
std::string lapTime(float t);
