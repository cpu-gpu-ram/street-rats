// On-screen controls for phones: steer left/right on the left thumb; brake, drift and nitro on the
// right. The car accelerates by itself (unless you brake), like most mobile racers.
#pragma once
#include "car.hpp"

struct TouchControls {
    Rectangle left{}, right{}, brake{}, drift{}, nitro{}, pause{};
    float steerSm = 0;
    bool pausePressed = false;
    // the test can inject touch points instead of reading the screen
    std::vector<Vector2> fake;
    bool useFake = false;

    void layout();
    CarInput read(float dt);
    void draw(const Car &pl, bool countdown) const;
};
