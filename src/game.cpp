#include "game.hpp"

#include "meshgen.hpp"

std::mt19937 rng(1234);

const char *ordinal(int p) {
    static const char *o[] = {"-", "1st", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th"};
    return o[std::max(0, std::min(8, p))];
}

const char *aiLabel(int ai) {
    static const char *l[] = {"ROOKIE", "ROOKIE", "STREET", "STREET", "PRO", "PRO", "EXPERT", "EXPERT", "LEGEND", "LEGEND"};
    return l[std::max(1, std::min(10, ai)) - 1];
}

std::vector<DiffInfo> DIFFS = {
    {"SUNDAY DRIVE", "Light traffic that pulls over for you, calmer rivals, slow and forgiving cops.", {120, 220, 120, 255},
     -0.25f, -2, 1.0f, 0.6f, 30.f, 4.5f, 3.0f, true},
    {"STREET LEGAL", "The intended race. Traffic minds its own business.", {90, 200, 255, 255},
     0.f, 0, 0.f, 1.0f, 24.f, 3.0f, 4.5f, true},
    {"RUSH HOUR", "More traffic, sharper rivals, quicker cops.", {250, 210, 60, 255},
     0.12f, 2, 0.f, 1.25f, 22.f, 2.5f, 5.0f, true},
    {"REDLINE", "Heavy traffic, rivals flat out, cops that bust you fast.", {255, 140, 40, 255},
     0.25f, 4, 0.f, 1.5f, 20.f, 2.0f, 5.5f, true},
    {"NO MERCY", "REDLINE, and the leaders never wait for you. Cops pounce in a blink.", {255, 70, 140, 255},
     0.32f, 5, 0.f, 1.8f, 18.f, 1.4f, 6.5f, false},
};

std::vector<std::string> RIVAL_NAMES = {"VIPER", "NOX", "BLITZ", "RAZOR", "KAI", "JINX"};
static const Color RIVAL_PAINTS[] = {{230, 40, 60, 255},  {40, 120, 240, 255}, {250, 200, 40, 255}, {40, 200, 120, 255},
                                     {250, 120, 30, 255}, {170, 70, 230, 255}, {240, 240, 240, 255}, {40, 44, 54, 255},
                                     {255, 90, 170, 255}, {60, 220, 230, 255}};
static const Color CIVIL_PAINTS[] = {{214, 214, 220, 255}, {150, 156, 166, 255}, {70, 90, 140, 255}, {160, 40, 44, 255},
                                     {60, 110, 80, 255},   {226, 214, 180, 255}, {40, 42, 50, 255},  {120, 170, 210, 255},
                                     {236, 236, 232, 255}, {110, 70, 50, 255}};
static const int CIVIL_MODELS[] = {M_SEDAN, M_SEDAN, M_SEDAN, M_VAN, M_TAXI, M_PICKUP, M_MOCHI, M_HACHI};

void Game::init(int trackId) {
    tr.buildDef(trackId);
    set.track = tr.id;
}

int Game::racerCount() const {
    int n = 0;
    for (auto &c : cars) n += c.isRacer();
    return n;
}

void Game::popup(const std::string &s, Color c, float size, float life) {
    for (auto &p : popups)
        if (p.text == s) { p.t = p.max = life; return; }  // already showing: refresh, don't stack
    if (popups.size() > 5) popups.erase(popups.begin());
    popups.push_back({s, c, life, life, size});
}

Car Game::makeCar(int role, const CarSpec &spec, Color paint, const std::string &name) {
    Car c;
    c.id = (int)cars.size();
    c.role = role;
    c.spec = spec;
    c.paint = paint;
    c.name = name;
    c.surface = tr.grip;
    return c;
}

// Rivals drive cars close to the player's performance; harder settings bring faster cars, and at the
// top settings one of them turns up in something a class above (now and then a hypercar).
std::vector<int> Game::pickRivals(int n) {
    int ppi = perfIndex(CARS[set.car]);
    float target = ppi + (set.ai - 5) * 12.f + D().skillAdd * 60.f;
    std::vector<int> pool;
    for (int i = 0; i < numCars(); i++)
        if (i != set.car && CARS[i].model != M_BIKE) pool.push_back(i);
    std::vector<int> out;
    if (set.ai >= 8 && n > 0) {
        std::vector<int> up;
        for (int i : pool)
            if (perfIndex(CARS[i]) > ppi + 30 && perfIndex(CARS[i]) < ppi + 260) up.push_back(i);
        if (!up.empty()) out.push_back(up[irand(0, (int)up.size() - 1)]);
    }
    while ((int)out.size() < n) {
        float total = 0;
        std::vector<float> w(pool.size());
        for (size_t k = 0; k < pool.size(); k++) {
            float d = (perfIndex(CARS[pool[k]]) - target) / 85.f;
            w[k] = expf(-d * d);
            for (int o : out) if (o == pool[k]) w[k] *= 0.08f;  // avoid repeats while there is choice
            total += w[k];
        }
        float roll = frand(0, total);
        size_t pick = 0;
        for (; pick + 1 < pool.size(); pick++) {
            roll -= w[pick];
            if (roll <= 0) break;
        }
        out.push_back(pool[pick]);
    }
    std::shuffle(out.begin(), out.end(), rng);
    return out;
}

void Game::newRace() {
    if (tr.pts.empty() || tr.id != set.track) init(set.track);
    cars.clear(); parts.clear(); skids.clear(); popups.clear();
    cars.reserve(48);  // spawning a cop must never move the player's Car
    phase = P_COUNTDOWN; countdown = 3.99f; raceT = 0; phaseT = 0; finishedCount = 0;
    pursuit = false; heat = 0; bust = 0; evade = 0; pursuitT = 0; spawnT = 0; maxHeat = 0; escapes = 0;
    score = driftTotal = bestDrift = nearPts = escapePts = placePts = 0;
    driftPts = 0; driftT = 0; driftGap = 0; driftMult = 1; nearMisses = 0; oncomingMisses = 0; drafting = false; shake = 0;
    crashes = 0;
    playerNitroWas = false;

    // grid: two by two behind the line, the player starts at the back
    int nr = 1 + std::max(0, std::min(5, set.rivals));
    std::vector<int> rivals = pickRivals(nr - 1);
    float sk = skill();
    for (int i = 0; i < nr; i++) {
        int slot = nr - 1 - i;  // player (i = 0) takes the last slot
        float s = -7.f - (slot / 2) * 8.5f;
        float lat = (slot % 2 == 0) ? -2.6f : 2.6f;
        Car c;
        if (i == 0) {
            const CarSpec &sp = CARS[set.car];
            c = makeCar(R_PLAYER, sp, defaultPaint(sp.model), "YOU");
            c.autoDrift = true;
        } else {
            const CarSpec &sp = CARS[rivals[i - 1]];
            Color paint = chance(0.5f) ? defaultPaint(sp.model) : RIVAL_PAINTS[irand(0, 9)];
            c = makeCar(R_RIVAL, sp, paint, RIVAL_NAMES[(i - 1) % RIVAL_NAMES.size()].c_str());
            c.aiSkill = clampf(sk + frand(-0.07f, 0.07f), 0, 1);
            c.topMul = 0.92f + 0.10f * sk;
            c.aiLane = frand(-2.5f, 2.5f);
            c.aiDrifter = i % 2 == 1;
            c.nitro = 0.5f;
            c.nextMistake = frand(3, 10);
        }
        if (menuDemo && i == 0) { c.role = R_RIVAL; c.aiSkill = 0.8f; c.name = "ACE"; }
        Vector2 t = tr.tangentAt(s);
        c.place3(tr.pointAt(s) + rightOfDir(t) * lat, yawOf(t), tr);
        c.lap = -1; c.halfway = true;
        cars.push_back(c);
    }
    if (set.cops) {  // two patrol cars cruising the circuit
        spawnCop(tr.length * 0.32f, 3.f * trafficSide(), true, 10);
        spawnCop(tr.length * 0.71f, 3.f * trafficSide(), true, 10);
    }
    if (set.traffic != TR_OFF) {
        static const int base[3] = {3, 6, 10}, trackAdj[3] = {-1, 0, 3};
        int n = std::max(2, base[std::max(0, std::min(2, set.density))] + trackAdj[std::max(0, std::min(2, TRACKS[tr.id].traffic))] + D().trafficAdd);
        for (int i = 0; i < n; i++) {
            float s = tr.length * (0.10f + 0.80f * (i + 0.5f) / n);
            bool oncoming = set.traffic == TR_TWOWAY && i % 2 == 1;
            spawnTraffic(s, oncoming);
        }
    }
    size_t cap = 64;
    contactT.assign(cap, 99.f);
    nearCand.assign(cap, 0);
    lastWheel.assign(cap, {V(0, 0), V(0, 0)});
    skidOn.assign(cap, 0);
    rankRacers();
}

void Game::spawnCop(float s, float lat, bool patrol, float speed) {
    if (cars.size() >= 40) return;
    CarSpec sp = COP_SPEC;
    const CarSpec &pl = CARS[set.car];
    sp.top = std::max(29.f, pl.top * 0.96f) + set.ai * 0.12f + heat * 0.5f;
    sp.accel = std::max(17.f, pl.accel * 0.95f);
    Car c = makeCar(R_COP, sp, defaultPaint(M_POLICE), "COP");
    c.aiSkill = 0.55f + 0.04f * set.ai;
    c.patrol = patrol;
    c.aiLane = lat;
    c.nitro = 1;
    Vector2 t = tr.tangentAt(s);
    c.place3(tr.pointAt(s) + rightOfDir(t) * lat, yawOf(t), tr);
    c.v = t * speed;
    c.lap = 0;
    cars.push_back(c);
}

void Game::placeTraffic(Car &c, float s, bool oncoming) {
    int side = trafficSide();
    int lane;
    if (set.traffic == TR_ONEWAY) {  // every lane runs with the race
        lane = irand(0, 1);
        c.aiLane = laneLat(chance(0.5f) ? 1 : -1, false, lane);
        c.dir = 1;
    } else {
        lane = irand(0, 1);
        c.aiLane = laneLat(side, oncoming, lane);
        c.dir = oncoming ? -1 : 1;
    }
    c.cruise = frand(8.f, 12.5f) + (TRACKS[tr.id].traffic == 2 ? 0.8f : 0.f);
    Vector2 t = tr.tangentAt(s);
    c.p = tr.pointAt(s) + rightOfDir(t) * c.aiLane;
    c.yaw = yawOf(t * (float)c.dir);
    c.v = t * (c.cruise * c.dir);
    c.yawRate = 0; c.drifting = false; c.stuckT = 0; c.reverseT = 0;
    TrackPos tp = tr.project(c.p, -1);
    c.hint = tp.i; c.s = c.prevS = tp.s; c.lat = tp.lat;
}

void Game::spawnTraffic(float s, bool oncoming) {
    CarSpec sp = TRAFFIC_SPEC;
    Color paint = CIVIL_PAINTS[irand(0, 9)];
    if (chance(0.06f)) {  // now and then something special is out for a cruise
        sp.model = CARS[irand(5, BUILTIN_CARS - 1)].model;
        paint = defaultPaint(sp.model);
    } else {
        sp.model = CIVIL_MODELS[irand(0, 7)];
        if (sp.model == M_TAXI) paint = defaultPaint(M_TAXI);
    }
    Car c = makeCar(R_TRAFFIC, sp, paint, "TRAFFIC");
    c.patrol = true;
    c.yieldPlayer = D().yield;
    c.aiSkill = 0.5f;
    c.lap = 0;
    placeTraffic(c, s, oncoming);
    cars.push_back(c);
}

// keep the traffic around the player: cars left far behind reappear well ahead, out of view
void Game::traffic(float dt) {
    const Car &pl = cars[std::max(0, std::min((int)cars.size() - 1, focus))];
    for (auto &c : cars) {
        if (c.role != R_TRAFFIC) continue;
        c.hornT += dt;
        if (c.wantHorn && c.hornT > 2.5f && dist(c.p, pl.p) < 45) { ev.horns.push_back(c.p); c.hornT = 0; }
        float ds = tr.deltaS(pl.s, c.s);
        bool behind = c.dir > 0 ? ds < -70 : ds < -45;
        if (behind && dist(c.p, pl.p) > 45) {
            for (int tries = 0; tries < 5; tries++) {
                float s = pl.s + (c.dir > 0 ? frand(115, 200) : frand(150, 235));
                bool clear = true;
                for (auto &o : cars)
                    if (&o != &c && fabsf(tr.deltaS(o.s, s)) < 14) { clear = false; break; }
                if (!clear && tries < 4) continue;
                placeTraffic(c, s, c.dir < 0);
                break;
            }
        }
    }
}

void Game::resetCar(Car &c) {
    float s = c.s;
    Vector2 t = tr.tangentAt(s);
    c.p = tr.pointAt(s) + rightOfDir(t) * clampf(c.lat, -3.f, 3.f);
    c.yaw = yawOf(t * (float)(c.role == R_TRAFFIC ? c.dir : 1));
    c.v = V(0, 0); c.yawRate = 0; c.drifting = false; c.stuckT = 0; c.reverseT = 0;
    TrackPos tp = tr.project(c.p, -1);
    c.hint = tp.i;
}

// ------------------------------------------------------------------ update
void Game::update(float dt, CarInput playerIn, bool botPlayer) {
    ev = Events();
    t += dt; phaseT += dt;
    shake = std::max(0.f, shake - dt * 3);

    if (phase == P_COUNTDOWN) {
        int before = (int)ceilf(countdown);
        countdown -= dt;
        int after = (int)ceilf(countdown);
        if (after != before && after >= 1 && after <= 3) ev.beep = 1;
        if (countdown <= 0) { phase = P_RACE; phaseT = 0; ev.beep = 2; popup("GO!", C_GREEN, 110, 1.0f); }
    } else if (phase != P_RESULTS) {
        raceT += dt;
    }
    const bool frozen = phase == P_COUNTDOWN;
    if (!frozen) racecraft(dt);

    for (size_t i = 0; i < cars.size(); i++) {
        Car &c = cars[i];
        CarInput in;
        bool racing = phase == P_RACE || phase == P_FINISHED;
        if (frozen) {
            in.handbrake = true;
            if (i == 0) in.throttle = playerIn.throttle;  // rev on the line
        } else if (c.role == R_TRAFFIC) {
            in = trafficDrive(c, tr, cars, dt);
        } else if (i == 0 && !botPlayer && !menuDemo && phase == P_RACE && !c.finished) {
            in = playerIn;
        } else if (racing || phase == P_BUSTED || phase == P_RESULTS) {
            const Car *chase = (c.role == R_COP && pursuit && !c.patrol) ? &cars[0] : nullptr;
            if (c.finished || (i == 0 && phase != P_RACE)) { c.patrol = true; c.cruise = 14; }  // cruise after the flag
            in = aiDrive(c, tr, cars, chase, dt, set.laps);
            if (phase == P_BUSTED && i == 0) in = CarInput{0, 1, 0, false, false};
        }
        if (frozen && c.role != R_TRAFFIC) {
            c.v = V(0, 0);
            c.yawRate = 0;
        } else if (!frozen) {
            c.physics(dt, in, tr);
        }
        if (i == 0) lastPlayerIn = in;
        c.brakeLight = in.brake > 0.1f && c.fwdSpeed() > 1;
        if (c.role == R_RIVAL) c.nitro = std::min(1.f, c.nitro + dt * 0.025f);
        if (c.role == R_COP) c.nitro = std::min(1.f, c.nitro + dt * 0.05f);
        if (c.role == R_TRAFFIC) c.nitro = 0;
        if (c.stuckT > 6.f) { resetCar(c); }

        if (c.isRacer() && !frozen && c.updateLaps(tr)) {
            float lt = raceT - c.lapStart;
            if (c.lap >= 1) {
                c.lastLap = lt;
                if (c.bestLap == 0 || lt < c.bestLap) c.bestLap = lt;
            }
            c.lapStart = raceT;
            if (c.lap >= set.laps && !c.finished) {
                c.finished = true;
                c.finishTime = raceT;
                finishedCount++;
                if (i == 0 && !menuDemo) {
                    rankRacers();
                    phase = P_FINISHED; phaseT = 0;
                    static const int bonus[] = {0, 10000, 6000, 3000, 1000, 500, 250};
                    placePts = bonus[std::min(6, c.place)];
                    score += placePts;
                    popup(std::string("FINISHED ") + ordinal(c.place), C_YELLOW, 84, 3.0f);
                    ev.finishE = true;
                    ev.win = c.place == 1;
                    pursuit = false;
                    for (auto &o : cars) if (o.role == R_COP) o.patrol = true;
                }
            } else if (i == 0 && c.lap >= 1 && !menuDemo) {
                ev.lap = true;
                if (c.lap == set.laps - 1) popup("FINAL LAP", C_PINK, 64, 1.8f);
                else popup("LAP " + std::to_string(c.lap + 1), C_CYAN, 64, 1.5f);
            }
        }
    }

    for (auto &c : contactT) c += dt;
    if (!frozen) {
        collideCars();
        if (set.cops && phase == P_RACE && !menuDemo) police(dt);
        if (set.traffic != TR_OFF) traffic(dt);
        if (phase == P_RACE && !menuDemo) playerScoring(dt);
    }
    rankRacers();

    // the player's own wall hits
    Car &pl = cars[0];
    if (pl.impact > 3) {
        ev.impact = std::max(ev.impact, pl.impact);
        shake = std::max(shake, std::min(1.f, pl.impact / 14));
    }

    if (menuDemo) {
        if (finishedCount >= racerCount() || raceT > 200) phase = P_RESULTS;
    } else {
        if (phase == P_FINISHED && (phaseT > 6 || finishedCount >= racerCount())) { phase = P_RESULTS; phaseT = 0; }
        if (phase == P_BUSTED && phaseT > 3.5f) { phase = P_RESULTS; phaseT = 0; }
    }

    effects(dt);
}

// Drafting for everyone, and the gentle catch-up that the skill setting tunes: on easy settings
// leaders ease off; on hard ones the pack keeps pushing when it falls behind.
void Game::racecraft(float dt) {
    const float L = tr.length, sk = skill();
    const Car &pl = cars[0];
    for (auto &c : cars) {
        if (!c.isRacer()) continue;
        if (c.speed() > 18)
            for (auto &o : cars) {
                if (&o == &c || o.role == R_TRAFFIC) continue;
                float ds = tr.deltaS(c.s, o.s);
                if (ds > 2.5f && ds < 16 && fabsf(o.lat - c.lat) < 1.6f) { c.boostT = 0.3f; break; }
            }
        if (c.role != R_RIVAL || menuDemo) continue;
        float gap = c.raceDist(L) - pl.raceDist(L);  // + the rival is ahead
        float want = 1;
        if (gap > 25 && D().leadersWait) want = 1 - std::min(0.12f, (gap - 25) / 400.f) * (1.1f - sk);  // leaders wait for you
        else if (gap < -60) want = 1 + std::min(0.04f, (-gap - 60) / 800.f) * (0.2f + sk);
        if (pl.finished || c.finished) want = 1;
        c.catchup = approach(c.catchup, want, 0.5f, dt);
        c.topMul = (0.92f + 0.10f * sk) * c.catchup;
        c.accelMul = c.catchup;
    }
}

void Game::rankRacers() {
    std::vector<Car *> r;
    for (auto &c : cars) if (c.isRacer()) r.push_back(&c);
    float L = tr.length;
    std::stable_sort(r.begin(), r.end(), [L](Car *a, Car *b) {
        if (a->finished != b->finished) return a->finished;
        if (a->finished) return a->finishTime < b->finishTime;
        return a->raceDist(L) > b->raceDist(L);
    });
    for (size_t i = 0; i < r.size(); i++) r[i]->place = (int)i + 1;
}

// ------------------------------------------------------------------ collisions
void Game::collideCars() {
    for (size_t i = 0; i < cars.size(); i++)
        for (size_t j = i + 1; j < cars.size(); j++) {
            Car &a = cars[i], &b = cars[j];
            if (dist(a.p, b.p) > 6) continue;
            float ra = a.radius(), rb = b.radius();
            float oa = clampf(modelGeom(a.spec.model).halfLen - ra, 0.45f, 0.9f), ob = clampf(modelGeom(b.spec.model).halfLen - rb, 0.45f, 0.9f);
            float ima = 1 / a.mass(), imb = 1 / b.mass(), isum = ima + imb;
            for (int ka = -1; ka <= 1; ka += 2)
                for (int kb = -1; kb <= 1; kb += 2) {
                    Vector2 ca = a.p + fwdOf(a.yaw) * (oa * ka), cb = b.p + fwdOf(b.yaw) * (ob * kb);
                    Vector2 d = cb - ca;
                    float l = len(d);
                    if (l >= ra + rb || l < 1e-4f) continue;
                    Vector2 n = d / l;
                    float over = ra + rb - l;
                    a.p -= n * (over * ima / isum); b.p += n * (over * imb / isum);
                    float rel = dot(b.v - a.v, n);
                    if (rel < 0) {
                        float jimp = -(1 + 0.25f) * rel / isum;
                        a.v -= n * (jimp * ima); b.v += n * (jimp * imb);
                        float hit = -rel;
                        a.yawRate += cross(fwdOf(a.yaw), n) * hit * 0.05f * ima * 1.5f;
                        b.yawRate -= cross(fwdOf(b.yaw), n) * hit * 0.05f * imb * 1.5f;
                        if (i == 0 || j == 0) {
                            Car &o = i == 0 ? b : a;
                            if (o.id < (int)contactT.size()) { contactT[o.id] = 0; nearCand[o.id] = 0; }
                            ev.impact = std::max(ev.impact, hit);
                            if (hit > 9 && phase == P_RACE && !menuDemo) { ev.crash = true; crashes++; }
                            if (hit > 3) shake = std::max(shake, std::min(1.f, hit / 12));
                            if (driftPts > 0 && hit > 3) { popup("DRIFT LOST", C_RED, 40, 1.2f); driftPts = 0; driftT = 0; driftMult = 1; }
                            if (set.cops && phase == P_RACE && !menuDemo && o.role == R_COP && hit > 2) {
                                if (!pursuit) { pursuit = true; ev.pursuitE = true; popup("PURSUIT!", C_RED, 70, 1.8f); }
                                heat = std::min(5.f, std::max(heat, 1.f) + 0.25f);
                                for (auto &c : cars) if (c.role == R_COP) c.patrol = false;
                            }
                        }
                    }
                }
        }
}

// ------------------------------------------------------------------ police
void Game::police(float dt) {
    Car &pl = cars[0];
    float spd = pl.speed();
    // a patrol car sees the player speed past
    if (!pursuit) {
        for (auto &c : cars) {
            if (c.role != R_COP) continue;
            if (dist(c.p, pl.p) < 20 && fabsf(tr.deltaS(c.s, pl.s)) < 28 && spd > D().spotSpeed) {
                pursuit = true; ev.pursuitE = true;
                heat = std::max(heat, 1.f);
                popup("PURSUIT!", C_RED, 70, 1.8f);
                break;
            }
        }
        if (!pursuit) return;
        for (auto &c : cars) if (c.role == R_COP) c.patrol = false;
    }

    pursuitT += dt;
    heat = std::min(5.f, heat + dt * D().heatMul / 25.f);
    maxHeat = std::max(maxHeat, heat);

    // reinforcements arrive from behind
    int cops = 0;
    for (auto &c : cars) cops += c.role == R_COP;
    int want = std::min(3, 1 + (int)(heat * 0.7f));
    spawnT -= dt;
    if (cops < want && spawnT <= 0) {
        spawnCop(pl.s - 55, frand(-3, 3), false, std::max(18.f, spd));
        spawnT = 10.f;
    }

    // busted: boxed in and stopped
    float nearest = 1e9f;
    bool seen = false;
    for (auto &c : cars) {
        if (c.role != R_COP) continue;
        float d = dist(c.p, pl.p);
        nearest = std::min(nearest, d);
        if (d < 45 && fabsf(tr.deltaS(c.s, pl.s)) < 50) seen = true;
    }
    if (nearest < 5.f && spd < 5.f) bust = std::min(1.f, bust + dt / D().bustTime);
    else bust = std::max(0.f, bust - dt / 1.2f);
    if (bust >= 1.f) {
        phase = P_BUSTED; phaseT = 0; ev.bustedE = true;
        popup("BUSTED", C_RED, 110, 3.5f);
        return;
    }

    // evade: out of sight long enough
    if (!seen) evade = std::min(1.f, evade + dt / D().evadeTime);
    else evade = std::max(0.f, evade - dt * 0.8f);
    if (evade >= 1.f) {
        long long bonus = 2000LL * (long long)ceilf(heat);
        escapePts += bonus; score += bonus; escapes++;
        pl.nitro = std::min(1.f, pl.nitro + 0.4f);
        popup("ESCAPED! +" + std::to_string(bonus), C_CYAN, 64, 2.2f);
        ev.escapedE = true;
        pursuit = false; heat = 0; evade = 0; bust = 0; pursuitT = 0;
        // back to two patrol cars
        int kept = 0;
        for (size_t i = cars.size(); i-- > 0;) {
            if (cars[i].role != R_COP) continue;
            if (kept < 2) { cars[i].patrol = true; kept++; }
            else cars.erase(cars.begin() + i);
        }
        for (size_t i = 0; i < cars.size(); i++) cars[i].id = (int)i;
    }
}

// ------------------------------------------------------------------ scoring
void Game::playerScoring(float dt) {
    Car &pl = cars[0];
    float spd = pl.speed();

    // drift: points grow with angle and speed; the multiplier with how long you hold it
    if (pl.drifting && spd > 8) {
        driftT += dt; driftGap = 0;
        driftMult = 1 + std::min(4, (int)(driftT / 1.5f));
        driftPts += fabsf(pl.slip) * RAD2DEG * spd * dt * 0.5f * driftMult;
        pl.nitro = std::min(1.f, pl.nitro + dt * 0.11f * clampf(fabsf(pl.slip) / 0.5f, 0.3f, 1.f));
    } else if (driftPts > 0) {
        driftGap += dt;
        if (driftGap > 0.5f) {
            long long p = (long long)driftPts;
            driftTotal += p; score += p;
            bestDrift = std::max(bestDrift, p);
            if (p >= 50) popup("DRIFT +" + std::to_string(p) + (driftMult > 1 ? "  x" + std::to_string(driftMult) : ""), C_PINK, 44, 1.4f);
            driftPts = 0; driftT = 0; driftMult = 1;
        }
    }
    if (pl.impact > 2.5f && driftPts > 0) {  // the hit itself, not the timer after it
        popup("DRIFT LOST", C_RED, 40, 1.2f); driftPts = 0; driftT = 0; driftMult = 1;
    }

    // near misses: pass close at speed without touching; oncoming traffic pays double
    for (size_t j = 1; j < cars.size() && j < contactT.size(); j++) {
        Car &o = cars[j];
        float d = dist(pl.p, o.p), rel = len(pl.v - o.v);
        if (d < 3.4f && rel > 9 && contactT[o.id] > 0.6f) nearCand[o.id] = 1;
        if (nearCand[o.id] && contactT[o.id] < 0.1f) nearCand[o.id] = 0;
        if (nearCand[o.id] && d > 5.f) {
            nearCand[o.id] = 0;
            bool oncoming = o.role == R_TRAFFIC && o.dir < 0;
            int pts = o.role == R_COP || oncoming ? 600 : 300;
            nearMisses++; nearPts += pts; score += pts;
            if (oncoming) oncomingMisses++;
            pl.nitro = std::min(1.f, pl.nitro + (oncoming ? 0.18f : 0.12f));
            popup(std::string(o.role == R_COP ? "COP " : oncoming ? "ONCOMING " : "") + "NEAR MISS +" + std::to_string(pts), oncoming ? C_ORANGE : C_YELLOW, 38, 1.2f);
            ev.nearMiss = true;
            ev.nearPos = o.p;
            ev.nearOncoming = oncoming;
        }
    }

    // drafting: tuck in behind a rival
    drafting = pl.boostT > 0 && spd > 18;
    if (drafting) pl.nitro = std::min(1.f, pl.nitro + dt * 0.06f);

    if (pl.nitroOn && !playerNitroWas) ev.nitroStart = true;
    playerNitroWas = pl.nitroOn;
}

// ------------------------------------------------------------------ effects
void Game::effects(float dt) {
    for (auto &p : popups) p.t -= dt;
    popups.erase(std::remove_if(popups.begin(), popups.end(), [](const Popup &p) { return p.t <= 0; }), popups.end());

    for (auto &p : parts) {
        p.life -= dt;
        p.p = Vector3Add(p.p, Vector3Scale(p.v, dt));
        if (p.kind == 0) { p.size += dt * 0.9f; p.v = Vector3Scale(p.v, expf(-2 * dt)); }
        else p.v.y -= 9.8f * dt;
    }
    parts.erase(std::remove_if(parts.begin(), parts.end(), [](const Particle &p) { return p.life <= 0; }), parts.end());
    for (auto &s : skids) s.t -= dt;
    while (!skids.empty() && skids.front().t <= 0) skids.erase(skids.begin());

    Vector2 cam = cars[0].p;
    Color smokeCol = tr.theme == TH_SNOW ? Color{255, 255, 255, 150} : tr.theme == TH_DESERT ? Color{240, 210, 160, 130} : Color{255, 255, 255, 120};
    for (size_t i = 0; i < cars.size() && i < lastWheel.size(); i++) {
        Car &c = cars[i];
        const ModelGeom &g = modelGeom(c.spec.model);
        Vector2 f = fwdOf(c.yaw), r = rightOf(c.yaw);
        float back = g.wheelZr;
        float half = c.spec.model == M_BIKE ? 0.f : g.wheelX;
        std::array<Vector2, 2> w = {c.p + f * back - r * half, c.p + f * back + r * half};
        bool marking = (c.drifting && c.speed() > 6) || (lastPlayerIn.brake > 0.5f && i == 0 && c.fwdSpeed() > 12);
        bool nearCam = dist(c.p, cam) < 90;
        if (marking && nearCam) {
            if (skidOn[i]) {
                for (int k = 0; k < (half > 0 ? 2 : 1); k++) {
                    Vector2 a = lastWheel[i][k], b = w[k];
                    if (dist(a, b) < 0.05f || dist(a, b) > 3) continue;
                    Vector2 side = rightOfDir(norm(b - a)) * 0.13f;
                    skids.push_back({a - side, a + side, b - side, b + side, 12.f});
                }
            }
            if (c.drifting && chance(std::min(1.f, dt * 22))) {
                Vector2 wp = w[irand(0, 1)];
                parts.push_back({V3(wp, 0.25f), {frand(-0.8f, 0.8f), frand(0.4f, 1.0f), frand(-0.8f, 0.8f)}, 0.9f, 0.9f, 0.35f, smokeCol, 0});
            }
        }
        skidOn[i] = marking;
        lastWheel[i] = w;
        if (c.impact > 4 && nearCam) {
            int n = std::min(18, (int)c.impact * 2);
            for (int k = 0; k < n; k++)
                parts.push_back({V3(c.p, 0.5f), {frand(-4, 4), frand(2, 6), frand(-4, 4)}, 0.5f, 0.5f, 0.08f, {255, 200, 80, 255}, 1});
        }
    }
    if (skids.size() > 1500) skids.erase(skids.begin(), skids.begin() + (skids.size() - 1500));
    if (parts.size() > 600) parts.erase(parts.begin(), parts.begin() + (parts.size() - 600));
}
