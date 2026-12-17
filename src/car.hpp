// Arcade car physics and the AI drivers (rivals, cops, traffic, and the autotest bot).
#pragma once
#include "track.hpp"

#include <vector>

struct CarInput {
    float throttle = 0, brake = 0, steer = 0;  // steer: -1 left .. +1 right
    bool handbrake = false, nitro = false;
};

// Render models. The first five are the Kenney kit's; the rest are built in meshgen.cpp.
enum ModelId {
    M_RED, M_GREEN, M_YELLOW, M_PURPLE, M_BIKE,
    M_KAZE, M_TAIYO, M_KITSUNE, M_HACHI, M_RONIN, M_MOCHI, M_STURM, M_STURM_RS, M_OBSIDIAN, M_HALO,
    M_SEDAN, M_VAN, M_TAXI, M_PICKUP, M_POLICE,
    M_COUNT
};

enum Drive { RWD, AWD, FWD };
// engine sound character
enum Engine { E_V8, E_I4, E_I4T, E_I6T, E_ROTARY, E_FLAT6, E_V12, E_EV, E_BIKE };

struct CarSpec {
    const char *name, *blurb;
    int model;
    float accel, top, grip, driftGrip, steer;  // grip: sideways grip; driftGrip: lower slides longer
    float brake, mass, nitroPow;              // mass in tonnes, nitroPow scales the boost
    int drive, engine;
    const char *family;                       // STREET, JDM, EURO, HYPER
    int voice = -1;                           // plugin cars: the built-in car whose engine voice they borrow
};

// Cars you can drive. The first five keep their old numbers so saved settings stay valid.
// Plugins (plugins.cpp) add their cars after these.
constexpr int BUILTIN_CARS = 15;
extern std::vector<CarSpec> CARS;
inline int numCars() { return (int)CARS.size(); }
extern const CarSpec COP_SPEC, TRAFFIC_SPEC;

int perfIndex(const CarSpec &s);        // one number for the whole car, about 100 to 999
const char *perfClass(int pi);          // D C B A S X
Color classColor(int pi);
const char *driveName(int drive);

enum Role { R_PLAYER, R_RIVAL, R_COP, R_TRAFFIC };

struct Car {
    // identity
    int id = 0, role = R_RIVAL;
    CarSpec spec{};
    Color tint = WHITE;    // multiplies everything (Kenney models, cop tint)
    Color paint = WHITE;   // body colour of the built models
    std::string name;

    // physics
    Vector2 p{0, 0}, v{0, 0};
    float yaw = 0, yawRate = 0;
    float slip = 0;        // angle between heading and travel, radians
    bool drifting = false;
    bool nitroOn = false;
    float nitro = 0.35f;   // 0..1
    float topMul = 1, gripMul = 1, accelMul = 1;
    float surface = 1;     // the track's grip
    float impact = 0;      // strongest wall/car hit this frame (normal speed)
    float wallT = 0;       // time since the last wall hit was < this, for effects
    float scrape = 0;      // sliding along a barrier, for the scrape sound
    float boostT = 0;      // drafting boost
    // gearbox (automatic): the gear sets the pull, and each upshift cuts the power for a moment
    int gear = 1;
    float rpm = 0.15f;     // 0 idle .. 1 limiter, in the current gear
    float shiftT = 0;      // power cut left from the last upshift
    bool shiftedUp = false;  // an upshift happened this frame (for the sound)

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
    float aiLane = 0;      // personal offset from the racing line on straights
    float aiSkill = 1;     // 0..1: corner speed, line, braking, racecraft
    float aiOff = 0;       // current offset from the racing line (smoothed)
    float stuckT = 0, reverseT = 0;
    float mistakeT = 0, mistakeOff = 0, mistakeLate = 0, nextMistake = 0;
    float defendT = 0, overtakeT = 0, catchup = 1;
    bool patrol = false;   // cops: cruising, lights off; traffic always
    float cruise = 12;     // speed while patrolling
    int dir = 1;           // traffic: +1 with the race, -1 oncoming
    float hornT = 9;       // traffic: time since it last sounded its horn
    bool wantHorn = false; // traffic: something is in its way
    float yieldPlayer = 0; // traffic: 0..1, pulls over and slows when the player closes in (easy difficulty)
    bool brakeLight = false;
    bool aiDrifter = false;  // throws the car into tight bends with the handbrake
    bool autoDrift = false;  // player: holding a really hard turn at speed throws the car into a drift
    float hardT = 0;         // how long the steering has been near full lock at speed
    bool isRacer() const { return role == R_PLAYER || role == R_RIVAL; }

    float speed() const { return len(v); }
    float fwdSpeed() const { return dot(v, fwdOf(yaw)); }
    float trackSpeed(const Track &tr) const;  // speed along the direction of the race
    float raceDist(float lapLen) const { return lap * lapLen + s; }
    void place3(Vector2 pos, float yawRad, const Track &tr);
    void physics(float dt, const CarInput &in, const Track &tr);
    // returns true when a lap was completed this frame
    bool updateLaps(const Track &tr);
    float radius() const;  // collision circle radius (two circles per car)
    float mass() const { return spec.mass; }
};

// Digital steering (keys, touch buttons, d-pad) eases in so the car doesn't twitch; letting go centres quickly.
inline float keySteer(float target, float &state, float dt) {
    float rate = target == 0 ? 14.f : (signf(target) != signf(state) ? 16.f : 10.f);
    state = approach(state, target, rate, dt);
    return state;
}

// Gearbox and torque curve, shared by the physics and the engine sound.
int engineGears(int engine);
float gearTop(int gear, int gears);   // gear's top speed as a fraction of the car's top speed
float torqueCurve(int engine, float rpm);  // 0..1 pull at this rpm (0 idle .. 1 limiter)
float shiftCut(int engine);           // seconds of no power on an upshift

// The most sideways acceleration the tyres give before the car slides.
float gripLimit(const CarSpec &s, float surface);
// The fastest a car can take a bend of curvature k (1/radius), from its grip and its steering.
float cornerSpeed(const CarSpec &s, float k, float surface);

// Rivals and the test bot: race along the racing line, overtake, defend, dodge traffic.
// chase: a car to hunt down (cops), or null.
CarInput aiDrive(Car &c, const Track &tr, const std::vector<Car> &cars, const Car *chase, float dt, int lapsTotal = 3);
// Civilian traffic: keep to its lane at cruising speed, brake for what is ahead.
CarInput trafficDrive(Car &c, const Track &tr, const std::vector<Car> &cars, float dt);
