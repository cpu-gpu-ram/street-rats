// Sound: the player's engine (a gearbox, a character per engine type, turbo, backfires), the engines
// of nearby cars with doppler and stereo pan, tyres, wind, nitro, barrier scrape, sirens, horns,
// crashes, race jingles and menu clicks. Everything except the Kenney loops is synthesised at start-up
// or live in an audio-thread callback.
#pragma once
#include "game.hpp"

struct Audio {
    bool ok = false;
    float master = 0.8f;

    void load();
    void unload();
    // active: a race is on screen (engines run); paused: silence the loops
    void update(const Game &g, float dt, bool active, bool paused);
    // car-select screen: call after update() every frame it is shown; the car idles and revs when it changes
    void showroom(int car, float dt);
    bool showroomFrame = false;  // set by the caller before update() on frames the showroom is shown
    void uiMove();
    void uiSelect();
    void uiBack();
};
