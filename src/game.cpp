#include "game.hpp"

std::mt19937 rng(1234);

const char *ordinal(int p) {
    static const char *o[] = {"-", "1st", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th"};
    return o[std::max(0, std::min(8, p))];
}

static const char *RIVAL_NAMES[] = {"VIPER", "NOX", "BLITZ", "RAZOR"};
static const Color COP_TINT = {120, 150, 255, 255};

void Game::init() {
    tr.build(TRACK_MOVES, TRACK_SX, TRACK_SZ, 7);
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

Car Game::makeCar(int role, int model, Color tint, const std::string &name) {
    Car c;
    c.id = (int)cars.size();
    c.role = role;
    c.spec = SPECS[model];
    c.tint = tint;
    c.name = name;
    return c;
}

void Game::newRace() {
    cars.clear(); parts.clear(); skids.clear(); popups.clear();
    cars.reserve(16);  // spawning a cop must never move the player's Car
    phase = P_COUNTDOWN; countdown = 3.99f; raceT = 0; phaseT = 0; finishedCount = 0;
    pursuit = false; heat = 0; bust = 0; evade = 0; pursuitT = 0; spawnT = 0; maxHeat = 0; escapes = 0;
    score = driftTotal = bestDrift = nearPts = escapePts = placePts = 0;
    driftPts = 0; driftT = 0; driftGap = 0; driftMult = 1; nearMisses = 0; drafting = false; shake = 0;
    playerNitroWas = false;

    // grid: two by two behind the line, the player starts at the back
    int nr = 1 + std::max(0, std::min(3, set.rivals));
    std::vector<int> models;
    for (int m = M_RED; m <= M_PURPLE; m++) if (m != set.car) models.push_back(m);
    static const float skill[3] = {0.86f, 0.96f, 1.04f}, topm[3] = {0.94f, 1.0f, 1.03f};
    for (int i = 0; i < nr; i++) {
        int slot = nr - 1 - i;  // player (i = 0) takes the last slot
        float s = -7.f - (slot / 2) * 8.5f;
        float lat = (slot % 2 == 0) ? -2.6f : 2.6f;
        Car c = i == 0 ? makeCar(R_PLAYER, set.car, WHITE, "YOU")
                       : makeCar(R_RIVAL, models[(i - 1) % models.size()], WHITE, RIVAL_NAMES[i - 1]);
        if (i > 0) {
            c.aiSkill = skill[set.difficulty] + frand(-0.03f, 0.03f);
            c.topMul = topm[set.difficulty];
            c.aiLane = frand(-2.5f, 2.5f);
            c.aiDrifter = i % 2 == 1;
            c.nitro = 0.5f;
        }
        Vector2 t = tr.tangentAt(s);
        c.place3(tr.pointAt(s) + rightOfDir(t) * lat, yawOf(t), tr);
        c.lap = -1; c.halfway = true;
        cars.push_back(c);
    }
    if (set.cops) {  // two patrol cars cruising the circuit
        spawnCop(tr.length * 0.32f, 3.f, true, 10);
        spawnCop(tr.length * 0.71f, 3.f, true, 10);
    }
    if (set.traffic)
        for (int i = 0; i < 5; i++) spawnTraffic(tr.length * (0.12f + i * 0.17f));
    contactT.assign(16, 99.f);
    nearCand.assign(16, 0);
    lastWheel.assign(16, {V(0, 0), V(0, 0)});
    skidOn.assign(16, 0);
    rankRacers();
}

void Game::spawnCop(float s, float lat, bool patrol, float speed) {
    if (cars.size() >= 15) return;
    Car c = makeCar(R_COP, M_PURPLE, COP_TINT, "COP");
    c.spec.top = 29.f + set.difficulty * 0.5f + heat * 0.5f;
    c.spec.accel = 17.f;
    c.aiSkill = 0.9f;
    c.patrol = patrol;
    c.aiLane = lat;
    c.nitro = 1;
    Vector2 t = tr.tangentAt(s);
    c.place3(tr.pointAt(s) + rightOfDir(t) * lat, yawOf(t), tr);
    c.v = t * speed;
    c.lap = 0;
    cars.push_back(c);
}

void Game::spawnTraffic(float s) {
    static const Color tints[] = {{210, 210, 220, 255}, {170, 200, 255, 255}, {255, 225, 180, 255}, {190, 255, 210, 255}, {230, 190, 230, 255}};
    Car c = makeCar(R_TRAFFIC, irand(M_RED, M_PURPLE), tints[irand(0, 4)], "TRAFFIC");
    c.patrol = true;
    c.cruise = frand(8.f, 12.f);
    c.aiLane = frand(-4.f, 4.f);
    c.aiSkill = 0.8f;
    Vector2 t = tr.tangentAt(s);
    c.place3(tr.pointAt(s) + rightOfDir(t) * c.aiLane, yawOf(t), tr);
    c.v = t * c.cruise;
    c.lap = 0;
    cars.push_back(c);
}

// keep the traffic around the player: cars left far behind reappear well ahead, out of view
void Game::traffic(float dt) {
    (void)dt;
    const Car &pl = cars[0];
    for (auto &c : cars) {
        if (c.role != R_TRAFFIC) continue;
        float ds = tr.deltaS(pl.s, c.s);
        if (ds < -70 && dist(c.p, pl.p) > 60) {
            float s = pl.s + frand(110, 190);
            Vector2 t = tr.tangentAt(s);
            c.aiLane = frand(-4.f, 4.f);
            c.p = tr.pointAt(s) + rightOfDir(t) * c.aiLane;
            c.yaw = yawOf(t);
            c.v = t * c.cruise;
            c.hint = -1;
            TrackPos tp = tr.project(c.p, -1);
            c.hint = tp.i; c.s = c.prevS = tp.s; c.lat = tp.lat;
        }
    }
}

void Game::resetCar(Car &c) {
    float s = c.s;
    Vector2 t = tr.tangentAt(s);
    c.p = tr.pointAt(s) + rightOfDir(t) * clampf(c.lat, -3.f, 3.f);
    c.yaw = yawOf(t);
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

    for (size_t i = 0; i < cars.size(); i++) {
        Car &c = cars[i];
        CarInput in;
        bool racing = phase == P_RACE || phase == P_FINISHED;
        if (frozen) {
            in.handbrake = true;
            if (i == 0) in.throttle = playerIn.throttle;  // rev on the line
        } else if (i == 0 && !botPlayer && phase == P_RACE && !c.finished) {
            in = playerIn;
        } else if (racing || phase == P_BUSTED || phase == P_RESULTS) {
            const Car *chase = (c.role == R_COP && pursuit && !c.patrol) ? &cars[0] : nullptr;
            if (c.finished || (i == 0 && phase != P_RACE)) { c.patrol = true; c.cruise = 14; }  // cruise after the flag
            in = aiDrive(c, tr, cars, chase, dt);
            if (phase == P_BUSTED && i == 0) in = CarInput{0, 1, 0, false, false};
        }
        if (frozen) {
            c.v = V(0, 0);
            c.yawRate = 0;
        } else {
            c.physics(dt, in, tr);
        }
        if (i == 0) lastPlayerIn = in;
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
                if (i == 0) {
                    rankRacers();
                    phase = P_FINISHED; phaseT = 0;
                    static const int bonus[] = {0, 10000, 6000, 3000, 1000};
                    placePts = bonus[std::min(4, c.place)];
                    score += placePts;
                    popup(std::string("FINISHED ") + ordinal(c.place), C_YELLOW, 84, 3.0f);
                    pursuit = false;
                    for (auto &o : cars) if (o.role == R_COP) o.patrol = true;
                }
            } else if (i == 0 && c.lap >= 1) {
                ev.lap = true;
                if (c.lap == set.laps - 1) popup("FINAL LAP", C_PINK, 64, 1.8f);
                else popup("LAP " + std::to_string(c.lap + 1), C_CYAN, 64, 1.5f);
            }
        }
    }

    for (auto &c : contactT) c += dt;
    if (!frozen) {
        collideCars();
        if (set.cops && phase == P_RACE) police(dt);
        if (set.traffic) traffic(dt);
        if (phase == P_RACE) playerScoring(dt);
    }
    rankRacers();

    // the player's own wall hits
    Car &pl = cars[0];
    if (pl.impact > 3) {
        ev.impact = std::max(ev.impact, pl.impact);
        shake = std::max(shake, std::min(1.f, pl.impact / 14));
    }

    if (phase == P_FINISHED && (phaseT > 6 || finishedCount >= racerCount())) { phase = P_RESULTS; phaseT = 0; }
    if (phase == P_BUSTED && phaseT > 3.5f) { phase = P_RESULTS; phaseT = 0; }

    effects(dt);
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
            if (dist(a.p, b.p) > 5) continue;
            float ra = a.spec.model == M_BIKE ? 0.55f : 0.8f, rb = b.spec.model == M_BIKE ? 0.55f : 0.8f;
            for (int ka = -1; ka <= 1; ka += 2)
                for (int kb = -1; kb <= 1; kb += 2) {
                    Vector2 ca = a.p + fwdOf(a.yaw) * (0.65f * ka), cb = b.p + fwdOf(b.yaw) * (0.65f * kb);
                    Vector2 d = cb - ca;
                    float l = len(d);
                    if (l >= ra + rb || l < 1e-4f) continue;
                    Vector2 n = d / l;
                    float over = ra + rb - l;
                    a.p -= n * (over / 2); b.p += n * (over / 2);
                    float rel = dot(b.v - a.v, n);
                    if (rel < 0) {
                        float jimp = -(1 + 0.25f) * rel / 2;
                        a.v -= n * jimp; b.v += n * jimp;
                        float hit = -rel;
                        a.yawRate += cross(fwdOf(a.yaw), n) * hit * 0.05f;
                        b.yawRate -= cross(fwdOf(b.yaw), n) * hit * 0.05f;
                        if (i == 0 || j == 0) {
                            Car &o = i == 0 ? b : a;
                            contactT[o.id] = 0;
                            nearCand[o.id] = 0;
                            ev.impact = std::max(ev.impact, hit);
                            if (hit > 3) shake = std::max(shake, std::min(1.f, hit / 12));
                            if (driftPts > 0 && hit > 3) { popup("DRIFT LOST", C_RED, 40, 1.2f); driftPts = 0; driftT = 0; driftMult = 1; }
                            if (set.cops && phase == P_RACE && o.role == R_COP && hit > 2) {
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
            if (dist(c.p, pl.p) < 22 && fabsf(tr.deltaS(c.s, pl.s)) < 30 && spd > 21) {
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
    heat = std::min(5.f, heat + dt / 25.f);
    maxHeat = std::max(maxHeat, heat);

    // reinforcements arrive from behind
    int cops = 0;
    for (auto &c : cars) cops += c.role == R_COP;
    int want = std::min(4, 1 + (int)heat);
    spawnT -= dt;
    if (cops < want && spawnT <= 0) {
        spawnCop(pl.s - 55, frand(-3, 3), false, std::max(18.f, spd));
        spawnT = 7.f;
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
    if (nearest < 5.f && spd < 6.f) bust = std::min(1.f, bust + dt / 2.2f);
    else bust = std::max(0.f, bust - dt / 1.2f);
    if (bust >= 1.f) {
        phase = P_BUSTED; phaseT = 0; ev.bustedE = true;
        popup("BUSTED", C_RED, 110, 3.5f);
        return;
    }

    // evade: out of sight long enough
    if (!seen) evade = std::min(1.f, evade + dt / 6.f);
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

    // near misses: pass close at speed without touching
    for (size_t j = 1; j < cars.size(); j++) {
        Car &o = cars[j];
        float d = dist(pl.p, o.p), rel = len(pl.v - o.v);
        if (d < 3.3f && rel > 9 && contactT[o.id] > 0.6f) nearCand[o.id] = 1;
        if (nearCand[o.id] && contactT[o.id] < 0.1f) nearCand[o.id] = 0;
        if (nearCand[o.id] && d > 5.f) {
            nearCand[o.id] = 0;
            int pts = o.role == R_COP ? 600 : 300;
            nearMisses++; nearPts += pts; score += pts;
            pl.nitro = std::min(1.f, pl.nitro + 0.12f);
            popup(std::string(o.role == R_COP ? "COP " : "") + "NEAR MISS +" + std::to_string(pts), C_YELLOW, 38, 1.2f);
            ev.nearMiss = true;
        }
    }

    // drafting: tuck in behind a rival
    drafting = false;
    if (spd > 18)
        for (size_t j = 1; j < cars.size(); j++) {
            float ds = tr.deltaS(pl.s, cars[j].s);
            if (ds > 2.5f && ds < 16 && fabsf(cars[j].lat - pl.lat) < 1.6f) { drafting = true; break; }
        }
    if (drafting) { pl.boostT = 0.3f; pl.nitro = std::min(1.f, pl.nitro + dt * 0.06f); }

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
    for (size_t i = 0; i < cars.size() && i < lastWheel.size(); i++) {
        Car &c = cars[i];
        Vector2 f = fwdOf(c.yaw), r = rightOf(c.yaw);
        float back = c.spec.model == M_BIKE ? -0.66f : -0.66f;
        float half = c.spec.model == M_BIKE ? 0.f : 0.55f;
        std::array<Vector2, 2> w = {c.p + f * back - r * half, c.p + f * back + r * half};
        bool marking = (c.drifting && c.speed() > 6) || (lastPlayerIn.brake > 0.5f && i == 0 && c.fwdSpeed() > 12);
        bool nearCam = dist(c.p, cam) < 90;
        if (marking && nearCam) {
            if (skidOn[i]) {
                for (int k = 0; k < (half > 0 ? 2 : 1); k++) {
                    Vector2 a = lastWheel[i][k], b = w[k];
                    if (dist(a, b) < 0.05f) continue;
                    Vector2 side = rightOfDir(norm(b - a)) * 0.13f;
                    skids.push_back({a - side, a + side, b - side, b + side, 12.f});
                }
            }
            if (c.drifting && chance(std::min(1.f, dt * 22))) {
                Vector2 wp = w[irand(0, 1)];
                parts.push_back({V3(wp, 0.25f), {frand(-0.8f, 0.8f), frand(0.4f, 1.0f), frand(-0.8f, 0.8f)}, 0.9f, 0.9f, 0.35f, {255, 255, 255, 120}, 0});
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
