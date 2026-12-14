// Keyboard, mouse, gamepad and touch: which gamepad is in use (hot-plug), which device was used
// last (so menus show the right button prompts), driving and menu input, and rumble.
#pragma once
#include "car.hpp"

enum Device { DEV_KEYS, DEV_PAD, DEV_TOUCH };
enum PadStyle { PAD_XBOX, PAD_PLAYSTATION, PAD_NINTENDO };

struct MenuInput {
    bool up = false, down = false, left = false, right = false, confirm = false, back = false;
    bool prevTab = false, nextTab = false;  // shoulder buttons / Q E: flip through cars and tracks
    Vector2 mouse{0, 0};
    bool mouseMoved = false, click = false;
};

struct DriveExtras {  // things that are not CarInput
    bool reset = false, pause = false, camera = false, lookBack = false;
};

struct Input {
    int pad = -1;               // active gamepad, -1 when none
    std::string padName;
    int padStyle = PAD_XBOX;
    int lastDevice = DEV_KEYS;
    bool rumbleOn = true;
    std::string toast;
    float toastT = 0;
    bool padLost = false;       // the active pad was unplugged this frame

    void init();                // loads gamecontrollerdb.txt from the data folder if there is one
    void update(float dt);
    MenuInput menu(Vector2 &lastMouse, float dt);
    CarInput drive(float dt, float &steerKey, DriveExtras &x);
    // rumble: strong (low) motor, weak (high) motor, 0..1, for a while
    void rumble(float strong, float weak, float seconds);
    void stopRumble();
    void shutdown();

    bool padDown(int b) const { return pad >= 0 && IsGamepadButtonDown(pad, b); }
    bool padPressed(int b) const { return pad >= 0 && IsGamepadButtonPressed(pad, b); }
    float axis(int a) const;
    float trigger(int side);    // 0 left, 1 right; 0..1

  private:
    bool trigSeenRest[2] = {false, false};
    float stickT = 0;
    int stickDir = 0;
    void applyRumble();
};

extern Input gInput;
