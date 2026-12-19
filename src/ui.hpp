// HUD and menus. Everything is laid out for 1280x720 and scaled to the window.
#pragma once
#include "input.hpp"
#include "render.hpp"

extern Font gFont;

struct Records {
    float bestLap[MAX_TRACKS] = {};
    std::string bestLapCar[MAX_TRACKS];
    long long bestScore = 0;
    int races = 0, wins = 0;
    std::string path;
    void load();
    void save() const;
};

struct Prefs {
    RaceSettings race;
    int volume = 8, camera = CAM_CHASE;
    bool fullscreen = false, rumble = true;
    std::string path;
    void load();
    void save() const;
};

enum Screen { SC_MAIN, SC_TRACK, SC_CAR, SC_SETUP, SC_OPTIONS, SC_HELP, SC_PLUGINS };
enum MenuAct { MA_NONE, MA_START, MA_QUIT, MA_RESUME, MA_RESTART, MA_TO_MENU, MA_FULLSCREEN };

struct Menu {
    Screen screen = SC_MAIN;
    Screen popScreen = SC_MAIN;
    int popSel = -1;
    float popT = 9;  // seconds since the browsed car or track changed: drives the bounce
    int sel = 0;
    float t = 0;
    int previewTrack = -1;  // the track being browsed; the race behind the menu shows it
    MenuAct main(MenuInput &in, Prefs &p, const Records &r, Renderer &rd, bool desktop);
    MenuAct pause(MenuInput &in, const Game &g);
    MenuAct results(MenuInput &in, const Game &g, bool newBestLap, bool newBestScore);
    void go(Screen s) { screen = s; sel = 0; }
};

float uiScale();
void text(const std::string &s, float x, float y, float size, Color c, int align = 0);  // align 0 left, 1 centre, 2 right
void drawHUD(const Game &g, bool touch);
void drawToast();
std::string lapTime(float t);
// a line of button prompts, centred at x: pairs of (action, key label, pad button)
struct Hint { const char *action, *key; int pad; };
void hints(const std::vector<Hint> &h, float x, float y, float size);
void trackMap(const Track &tr, Rectangle box, float lineW, Color col, bool raceLine = false);
