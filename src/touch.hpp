// On-screen controls for phones: steer left/right on the left thumb; gas, brake and nitro on the right.
// No auto-gas and no drift button: hold GAS to go, and a really hard turn at speed starts a drift.
#pragma once
#include "car.hpp"

struct TouchControls {
    Rectangle left{}, right{}, gas{}, brake{}, nitro{}, pause{};
    float steerSm = 0;
    bool pausePressed = false;
    // the test can inject touch points instead of reading the screen
    std::vector<Vector2> fake;
    bool useFake = false;

    void layout();
    CarInput read(float dt);
    void draw(const Car &pl, bool countdown) const;
};
