// Arcade car physics and the AI driver (rivals, cops, and the autotest bot).
#pragma once
#include "track.hpp"

struct CarInput {
    float throttle = 0, brake = 0, steer = 0;  // steer: -1 left .. +1 right
    bool handbrake = false, nitro = false;
};

enum ModelId { M_RED, M_GREEN, M_YELLOW, M_PURPLE, M_BIKE, M_COUNT };

struct CarSpec {
    const char *name, *blurb;
    int model;
    float accel, top, grip, driftGrip, steer;
};
extern const CarSpec SPECS[M_COUNT];

enum Role { R_PLAYER, R_RIVAL, R_COP, R_TRAFFIC };

struct Car {
    // identity
    int id = 0, role = R_RIVAL;
    CarSpec spec{};
    Color tint = WHITE;
    std::string name;

    // physics
    Vector2 p{0, 0}, v{0, 0};
    float yaw = 0, yawRate = 0;
    float slip = 0;        // angle between heading and travel, radians
    bool drifting = false;
    bool nitroOn = false;
    float nitro = 0.35f;   // 0..1
    float topMul = 1, gripMul = 1, accelMul = 1;
    float impact = 0;      // strongest wall/car hit this frame (normal speed)
    float wallT = 0;       // time since the last wall hit was < this, for effects
    float boostT = 0;      // drafting boost

    // visuals
    float steerVis = 0, wheelSpin = 0, roll = 0, pitch = 0;

    // track position and race progress
    int hint = -1;
    float s = 0, prevS = 0, lat = 0;
    int lap = -1;          // completed laps; -1 on the grid behind the line
    bool halfway = true;
    bool finished = false;
    float finishTime = 0, lapStart = 0, bestLap = 0, lastLap = 0;
    int place = 0;

    // AI
    float aiLane = 0, aiSkill = 1, stuckT = 0, reverseT = 0;
    bool patrol = false;   // cops: cruising, lights off; traffic always
    float cruise = 12;     // speed while patrolling
    bool isRacer() const { return role == R_PLAYER || role == R_RIVAL; }
    bool aiDrifter = false;  // throws the car into tight bends with the handbrake

    float speed() const { return len(v); }
    float fwdSpeed() const { return dot(v, fwdOf(yaw)); }
    float raceDist(float lapLen) const { return lap * lapLen + s; }
    void place3(Vector2 pos, float yawRad, const Track &tr);
    void physics(float dt, const CarInput &in, const Track &tr);
    // returns true when a lap was completed this frame
    bool updateLaps(const Track &tr);
};

// Digital steering (keys, touch buttons) eases in so the car doesn't twitch; letting go centres quickly.
inline float keySteer(float target, float &state, float dt) {
    float rate = target == 0 ? 14.f : (signf(target) != signf(state) ? 16.f : 10.f);
    state = approach(state, target, rate, dt);
    return state;
}

// Drive along the racing line. chase: a car to hunt down (cops), or null.
CarInput aiDrive(Car &c, const Track &tr, const std::vector<Car> &cars, const Car *chase, float dt);
