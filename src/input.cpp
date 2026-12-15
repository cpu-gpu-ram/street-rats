#include "input.hpp"

#include <cctype>
#include <cstring>

#include "platform.hpp"

// raylib's desktop (GLFW) backend cannot rumble a gamepad, so on Linux we talk to the kernel's
// force-feedback interface directly. The desktop session gives the logged-in user access to
// plugged-in gamepads, so this needs no special permissions.
#if defined(__linux__) && !defined(PLATFORM_ANDROID)
#define EVDEV_RUMBLE 1
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

Input gInput;

#ifdef EVDEV_RUMBLE
namespace {
int ffFd = -1, ffId = -1;

bool testBit(const unsigned long *bits, int bit) {
    const int per = 8 * (int)sizeof(unsigned long);
    return (bits[bit / per] >> (bit % per)) & 1UL;
}

void ffClose() {
    if (ffFd >= 0) {
        if (ffId >= 0) ioctl(ffFd, EVIOCRMFF, ffId);
        close(ffFd);
    }
    ffFd = -1;
    ffId = -1;
}

bool ffOpen() {
    ffClose();
    DIR *d = opendir("/dev/input");
    if (!d) return false;
    while (dirent *e = readdir(d)) {
        if (strncmp(e->d_name, "event", 5) != 0) continue;
        std::string path = std::string("/dev/input/") + e->d_name;
        int fd = open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        unsigned long ff[FF_MAX / (8 * sizeof(unsigned long)) + 1] = {};
        unsigned long keys[KEY_MAX / (8 * sizeof(unsigned long)) + 1] = {};
        bool ok = ioctl(fd, EVIOCGBIT(EV_FF, sizeof ff), ff) >= 0 && testBit(ff, FF_RUMBLE) &&
                  ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) >= 0 && testBit(keys, BTN_GAMEPAD);
        if (ok) { ffFd = fd; break; }
        close(fd);
    }
    closedir(d);
    return ffFd >= 0;
}

void ffPlay(float strong, float weak, int ms) {
    if (ffFd < 0) return;
    ff_effect e{};
    e.type = FF_RUMBLE;
    e.id = (short)ffId;
    e.u.rumble.strong_magnitude = (unsigned short)(clampf(strong, 0, 1) * 0xFFFF);
    e.u.rumble.weak_magnitude = (unsigned short)(clampf(weak, 0, 1) * 0xFFFF);
    e.replay.length = (unsigned short)std::min(ms, 5000);
    e.replay.delay = 0;
    if (ioctl(ffFd, EVIOCSFF, &e) < 0) { ffClose(); return; }
    ffId = e.id;
    input_event ev{};
    ev.type = EV_FF;
    ev.code = (unsigned short)ffId;
    ev.value = 1;
    if (write(ffFd, &ev, sizeof ev) < 0) ffClose();
}

void ffStop() {
    if (ffFd < 0 || ffId < 0) return;
    input_event ev{};
    ev.type = EV_FF;
    ev.code = (unsigned short)ffId;
    ev.value = 0;
    if (write(ffFd, &ev, sizeof ev) < 0) ffClose();
}
}  // namespace
#endif

// a few rumble requests can overlap (a crash during a drift); the strongest wins
namespace {
struct Rumble { float s, w; double until; };
Rumble rums[8];
#ifdef EVDEV_RUMBLE
double rumSentAt = -1;  // what the motors were last told, so the device is not flooded
float sentS = -1, sentW = -1;
#endif
}

void Input::init() {
    std::string path = platformDataDir() + "gamecontrollerdb.txt";  // optional: newer SDL mappings
    if (FileExists(path.c_str())) {
        char *txt = LoadFileText(path.c_str());
        if (txt) {
            SetGamepadMappings(txt);
            UnloadFileText(txt);
        }
    }
    for (auto &r : rums) r = {0, 0, 0};
}

static std::string upper(std::string s) {
    for (auto &ch : s) ch = (char)toupper((unsigned char)ch);
    return s;
}

void Input::update(float dt) {
    toastT = std::max(0.f, toastT - dt);
    padLost = false;
    if (pad >= 0 && !IsGamepadAvailable(pad)) {
        toast = "CONTROLLER DISCONNECTED";
        toastT = 2.5f;
        pad = -1;
        padLost = true;
        if (lastDevice == DEV_PAD) lastDevice = DEV_KEYS;
#ifdef EVDEV_RUMBLE
        ffClose();
#endif
    }
    if (pad < 0) {
        for (int i = 0; i < 4; i++) {
            if (!IsGamepadAvailable(i)) continue;
            pad = i;
            const char *nm = GetGamepadName(i);
            padName = nm && *nm ? nm : "Gamepad";
            std::string u = upper(padName);
            padStyle = (u.find("PS") != std::string::npos || u.find("SONY") != std::string::npos || u.find("DUALSENSE") != std::string::npos ||
                        u.find("DUALSHOCK") != std::string::npos || u.find("PLAYSTATION") != std::string::npos)
                           ? PAD_PLAYSTATION
                           : (u.find("NINTENDO") != std::string::npos || u.find("SWITCH") != std::string::npos) ? PAD_NINTENDO : PAD_XBOX;
            toast = "CONTROLLER: " + u;
            toastT = 2.5f;
            trigSeenRest[0] = trigSeenRest[1] = false;
            lastDevice = DEV_PAD;
#ifdef EVDEV_RUMBLE
            ffOpen();
#endif
            break;
        }
    }

    // which device the player is using now
    if (isAndroid() && GetTouchPointCount() > 0) lastDevice = DEV_TOUCH;
    if (GetKeyPressed() != 0) lastDevice = DEV_KEYS;
    Vector2 md = GetMouseDelta();
    if (fabsf(md.x) + fabsf(md.y) > 4 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) lastDevice = isAndroid() ? DEV_TOUCH : DEV_KEYS;
    if (pad >= 0) {
        for (int b = 1; b <= GAMEPAD_BUTTON_RIGHT_THUMB; b++)
            if (IsGamepadButtonPressed(pad, b)) { lastDevice = DEV_PAD; break; }
        if (fabsf(axis(GAMEPAD_AXIS_LEFT_X)) > 0.5f || fabsf(axis(GAMEPAD_AXIS_LEFT_Y)) > 0.5f || trigger(1) > 0.3f) lastDevice = DEV_PAD;
    }
    applyRumble();
}

float Input::axis(int a) const {
    if (pad < 0) return 0;
    float v = GetGamepadAxisMovement(pad, a);
    return fabsf(v) < 0.15f ? 0.f : v;
}

// Triggers rest at -1 and read +1 fully pressed. Some pads report 0 until the trigger is first
// touched, which would read as half throttle, so until a rest value has been seen only the
// positive half counts. Pads with digital triggers (and some Android pads, whose triggers arrive
// on an axis raylib does not read) also press the L2/R2 buttons, so those count as fully pressed.
float Input::trigger(int side) {
    if (pad < 0) return 0;
    int ax = side ? GAMEPAD_AXIS_RIGHT_TRIGGER : GAMEPAD_AXIS_LEFT_TRIGGER;
    float v = GetGamepadAxisMovement(pad, ax);
    if (v < -0.9f) trigSeenRest[side] = true;
    float t = trigSeenRest[side] ? (v + 1) / 2 : std::max(0.f, v);
    if (padDown(side ? GAMEPAD_BUTTON_RIGHT_TRIGGER_2 : GAMEPAD_BUTTON_LEFT_TRIGGER_2)) t = 1;
    return clampf(t, 0, 1);
}

MenuInput Input::menu(Vector2 &lastMouse, float dt) {
    MenuInput m;
    m.up = IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W) || padPressed(GAMEPAD_BUTTON_LEFT_FACE_UP);
    m.down = IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S) || padPressed(GAMEPAD_BUTTON_LEFT_FACE_DOWN);
    m.left = IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A) || padPressed(GAMEPAD_BUTTON_LEFT_FACE_LEFT);
    m.right = IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D) || padPressed(GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
    // the left stick moves through menus too, repeating while held
    int dir = 0;
    float sx = axis(GAMEPAD_AXIS_LEFT_X), sy = axis(GAMEPAD_AXIS_LEFT_Y);
    if (sy < -0.6f) dir = 1;
    else if (sy > 0.6f) dir = 2;
    else if (sx < -0.6f) dir = 3;
    else if (sx > 0.6f) dir = 4;
    bool fire = false;
    if (dir != stickDir) { stickDir = dir; stickT = 0.38f; fire = dir != 0; }
    else if (dir) { stickT -= dt; if (stickT <= 0) { stickT = 0.12f; fire = true; } }
    if (fire) {
        m.up |= dir == 1; m.down |= dir == 2; m.left |= dir == 3; m.right |= dir == 4;
    }
    m.confirm = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_SPACE) || padPressed(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    m.back = IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE) || IsKeyPressed(KEY_BACK) || padPressed(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) ||
             padPressed(GAMEPAD_BUTTON_MIDDLE_RIGHT);
    m.prevTab = IsKeyPressed(KEY_Q) || padPressed(GAMEPAD_BUTTON_LEFT_TRIGGER_1);
    m.nextTab = IsKeyPressed(KEY_E) || padPressed(GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
    m.mouse = GetMousePosition();
    m.mouseMoved = dist(m.mouse, lastMouse) > 0.5f;
    lastMouse = m.mouse;
    m.click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    return m;
}

CarInput Input::drive(float dt, float &steerKey, DriveExtras &x) {
    CarInput in;
    bool l = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT) || padDown(GAMEPAD_BUTTON_LEFT_FACE_LEFT);
    bool r = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT) || padDown(GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
    in.steer = keySteer((r ? 1.f : 0.f) - (l ? 1.f : 0.f), steerKey, dt);
    in.throttle = (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) ? 1.f : 0.f;
    in.brake = (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) ? 1.f : 0.f;
    // no drift button: drifting comes from a really hard turn at speed (see Car::physics)
    in.nitro = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT) || IsKeyDown(KEY_N) || IsKeyDown(KEY_SPACE);
    x.reset = IsKeyPressed(KEY_R);
    x.camera = IsKeyPressed(KEY_C);
    x.lookBack = IsKeyDown(KEY_B) || IsKeyDown(KEY_Q);
    x.pause = IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P) || IsKeyPressed(KEY_BACK);
    if (pad >= 0) {
        float sx = axis(GAMEPAD_AXIS_LEFT_X);
        if (sx != 0) in.steer = sx * fabsf(sx) * 0.6f + sx * 0.4f;
        float rt = trigger(1), lt = trigger(0);
        if (rt > 0.05f) in.throttle = std::max(in.throttle, rt);
        if (lt > 0.05f) in.brake = std::max(in.brake, lt);
        if (padDown(GAMEPAD_BUTTON_RIGHT_FACE_DOWN) || padDown(GAMEPAD_BUTTON_RIGHT_FACE_LEFT) || padDown(GAMEPAD_BUTTON_RIGHT_TRIGGER_1)) in.nitro = true;
        if (padPressed(GAMEPAD_BUTTON_RIGHT_FACE_UP)) x.reset = true;
        if (padPressed(GAMEPAD_BUTTON_MIDDLE_LEFT)) x.camera = true;
        if (padDown(GAMEPAD_BUTTON_LEFT_TRIGGER_1) || padDown(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)) x.lookBack = true;
        if (padPressed(GAMEPAD_BUTTON_MIDDLE_RIGHT)) x.pause = true;
    }
    return in;
}

void Input::rumble(float strong, float weak, float seconds) {
    if (!rumbleOn || pad < 0) return;
    double now = GetTime();
    Rumble *slot = &rums[0];
    for (auto &r : rums) {
        if (r.until <= now) { slot = &r; break; }
        if (r.until < slot->until) slot = &r;
    }
    *slot = {strong, weak, now + seconds};
}

void Input::stopRumble() {
    for (auto &r : rums) r.until = 0;
    applyRumble();
}

void Input::applyRumble() {
    double now = GetTime();
    float s = 0, w = 0;
    double until = now;
    for (auto &r : rums)
        if (r.until > now) { s = std::max(s, r.s); w = std::max(w, r.w); until = std::max(until, r.until); }
#ifdef EVDEV_RUMBLE
    if (s <= 0 && w <= 0) {
        if (sentS > 0 || sentW > 0) { ffStop(); sentS = sentW = 0; }
        return;
    }
    if (fabsf(s - sentS) > 0.04f || fabsf(w - sentW) > 0.04f || now - rumSentAt > 0.25) {
        ffPlay(s, w, (int)((until - now) * 1000) + 40);
        sentS = s; sentW = w; rumSentAt = now;
    }
#else
    (void)until;
#endif
}

void Input::shutdown() {
    stopRumble();
#ifdef EVDEV_RUMBLE
    ffClose();
#endif
}
