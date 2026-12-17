// Race rules: grid, countdown, laps and positions, police heat and pursuits, nitro, drift scoring,
// near misses, drafting, traffic, plus the effects those produce.
#pragma once
#include "car.hpp"

#include <array>

enum Phase { P_COUNTDOWN, P_RACE, P_FINISHED, P_BUSTED, P_RESULTS };
enum TrafficMode { TR_OFF, TR_ONEWAY, TR_TWOWAY };

struct RaceSettings {
    int laps = 3, rivals = 3, car = 0, track = 0;
    int ai = 5;          // rival skill 1..10
    bool cops = true;
    int traffic = TR_TWOWAY, density = 1;  // density 0 light, 1 normal, 2 heavy
    bool driveLeft = true;                  // traffic keeps left (Jamaica, Japan, UK) or right
    int diff = 1;        // difficulty level 0..4, see DIFFS
};

// Difficulty levels, laid out like Neon Rift's five: the bottom one is a calm drive, the top one is no
// mercy. Each level bends rival skill, traffic and the police on top of the race setup.
struct DiffInfo {
    const char *name, *desc;
    Color col;
    float skillAdd;    // added to the rival skill curve (0..1 before clamping)
    int trafficAdd;    // extra (or fewer) civilian cars
    float yield;       // 0..1: how hard traffic gets out of the player's way
    float heatMul;     // how fast police heat builds
    float spotSpeed;   // a patrol car starts a chase above this speed
    float bustTime;    // seconds boxed in and stopped before a bust
    float evadeTime;   // seconds out of sight before an escape
    bool leadersWait;  // rivals out in front ease off for you
};
// Plugins (plugins.cpp) add their levels after these five.
constexpr int BUILTIN_DIFFS = 5, DIFF_DEFAULT = 1;
extern std::vector<DiffInfo> DIFFS;
inline int numDiffs() { return (int)DIFFS.size(); }
extern std::vector<std::string> RIVAL_NAMES;  // at least 5; a plugin can replace them

const char *aiLabel(int ai);  // 1 -> "ROOKIE" .. 10 -> "LEGEND"

struct Particle { Vector3 p, v; float life, max, size; Color c; int kind; };  // kind 0 smoke, 1 spark, 2 snow
struct Skid { Vector2 a0, a1, b0, b1; float t; };  // quad: a0-a1 old edge, b0-b1 new edge
struct Popup { std::string text; Color c; float t, max, size; };

struct Events {
    float impact = 0;  // strongest hit near the player this frame
    bool nearMiss = false, nitroStart = false, lap = false, bustedE = false, escapedE = false, pursuitE = false;
    bool crash = false, finishE = false, win = false, nearOncoming = false;
    Vector2 nearPos{0, 0};
    std::vector<Vector2> horns;  // traffic sounding their horns near the player
    int beep = 0;      // 1 countdown tick, 2 GO
};

struct Game {
    RaceSettings set;
    Track tr;
    std::vector<Car> cars;  // [0] is the player, then rivals, then cops and traffic
    Phase phase = P_COUNTDOWN;
    float countdown = 0, raceT = 0, phaseT = 0, t = 0;
    int finishedCount = 0;
    bool menuDemo = false;  // the race behind the menu: every racer is AI
    int focus = 0;          // the car the camera follows (traffic stays around it)

    // police
    bool pursuit = false;
    float heat = 0, bust = 0, evade = 0, pursuitT = 0, spawnT = 0, maxHeat = 0;
    int escapes = 0;

    // scoring
    long long score = 0, driftTotal = 0, bestDrift = 0, nearPts = 0, escapePts = 0, placePts = 0;
    float driftPts = 0, driftT = 0, driftGap = 0;
    int driftMult = 1, nearMisses = 0, oncomingMisses = 0;
    bool drafting = false;
    std::vector<float> contactT;   // per car: time since it touched the player
    std::vector<char> nearCand;    // per car: currently inside the near-miss band
    int crashes = 0;               // the player's hard hits on other cars

    // effects
    std::vector<Particle> parts;
    std::vector<Skid> skids;
    std::vector<std::array<Vector2, 2>> lastWheel;
    std::vector<char> skidOn;
    std::vector<Popup> popups;
    float shake = 0;
    Events ev;
    CarInput lastPlayerIn;
    bool playerNitroWas = false;

    void init(int trackId);                            // builds the track
    void newRace();
    void update(float dt, CarInput playerIn, bool botPlayer);
    void resetCar(Car &c);                             // back onto the road, facing the right way
    Car &player() { return cars[0]; }
    int racerCount() const;
    int playerPlace() const { return cars[0].place; }
    void popup(const std::string &s, Color c, float size = 46, float life = 1.6f);
    // rival skill: an easier curve at the low and middle settings; 10 is still flat out
    const DiffInfo &D() const { return DIFFS[std::max(0, std::min(numDiffs() - 1, set.diff))]; }
    float skill() const { return clampf(powf(clampf((set.ai - 1) / 9.f, 0, 1), 1.35f) + D().skillAdd, 0, 1); }
    int trafficSide() const { return set.driveLeft ? -1 : 1; }

  private:
    Car makeCar(int role, const CarSpec &spec, Color paint, const std::string &name);
    void spawnCop(float s, float lat, bool patrol, float speed);
    void placeTraffic(Car &c, float s, bool oncoming);
    void spawnTraffic(float s, bool oncoming);
    void traffic(float dt);
    void collideCars();
    void police(float dt);
    void playerScoring(float dt);
    void racecraft(float dt);
    void rankRacers();
    void effects(float dt);
    std::vector<int> pickRivals(int n);
};

const char *ordinal(int place);  // 1 -> "1st"
