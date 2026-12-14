// Race rules: grid, countdown, laps and positions, police heat and pursuits, nitro, drift scoring,
// near misses, drafting, plus the effects those produce.
#pragma once
#include "car.hpp"

#include <array>

enum Phase { P_COUNTDOWN, P_RACE, P_FINISHED, P_BUSTED, P_RESULTS };

struct RaceSettings {
    int laps = 3, rivals = 3, car = M_RED, difficulty = 1;  // difficulty 0 easy, 1 normal, 2 hard
    bool cops = true, traffic = true;
};

struct Particle { Vector3 p, v; float life, max, size; Color c; int kind; };  // kind 0 smoke, 1 spark
struct Skid { Vector2 a0, a1, b0, b1; float t; };  // quad: a0-a1 old edge, b0-b1 new edge
struct Popup { std::string text; Color c; float t, max, size; };

struct Events {
    float impact = 0;  // strongest hit near the player this frame
    bool nearMiss = false, nitroStart = false, lap = false, bustedE = false, escapedE = false, pursuitE = false;
    int beep = 0;      // 1 countdown tick, 2 GO
};

struct Game {
    RaceSettings set;
    Track tr;
    std::vector<Car> cars;  // [0] is the player, then rivals, then cops
    Phase phase = P_COUNTDOWN;
    float countdown = 0, raceT = 0, phaseT = 0, t = 0;
    int finishedCount = 0;

    // police
    bool pursuit = false;
    float heat = 0, bust = 0, evade = 0, pursuitT = 0, spawnT = 0, maxHeat = 0;
    int escapes = 0;

    // scoring
    long long score = 0, driftTotal = 0, bestDrift = 0, nearPts = 0, escapePts = 0, placePts = 0;
    float driftPts = 0, driftT = 0, driftGap = 0;
    int driftMult = 1, nearMisses = 0;
    bool drafting = false;
    std::vector<float> contactT;   // per car: time since it touched the player
    std::vector<char> nearCand;    // per car: currently inside the near-miss band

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

    void init();                                       // builds the track once
    void newRace();
    void update(float dt, CarInput playerIn, bool botPlayer);
    void resetCar(Car &c);                             // back onto the road, facing the right way
    Car &player() { return cars[0]; }
    int racerCount() const;
    int playerPlace() const { return cars[0].place; }
    void popup(const std::string &s, Color c, float size = 46, float life = 1.6f);

  private:
    Car makeCar(int role, int model, Color tint, const std::string &name);
    void spawnCop(float s, float lat, bool patrol, float speed);
    void spawnTraffic(float s);
    void traffic(float dt);
    void collideCars();
    void police(float dt);
    void playerScoring(float dt);
    void rankRacers();
    void effects(float dt);
};

const char *ordinal(int place);  // 1 -> "1st"
