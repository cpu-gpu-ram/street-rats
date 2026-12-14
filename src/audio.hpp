// Engine and tyre loops from the Kenney kit, plus synthesised siren, beeps and nitro whoosh.
#pragma once
#include "game.hpp"

struct Audio {
    bool ok = false;
    Music engine{}, engineBike{}, skid{};
    Sound impact{}, impactAlias[3]{}, beep{}, go{}, whoosh{}, siren{}, chime{}, bustS{};
    float master = 0.8f;
    int nextImpact = 0;

    void load();
    void unload();
    // active: a race is on screen (engine runs); paused: silence the loops
    void update(const Game &g, float dt, bool active, bool paused);
    void click();
};
