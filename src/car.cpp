#include "car.hpp"

#include "meshgen.hpp"

// name, blurb, model, accel, top speed, grip, drift grip, steering, brakes, mass (t), nitro, drive, engine, family
const CarSpec CARS[NUM_CARS] = {
    {"RAT ROD", "All-rounder. Easy to drift.", M_RED, 15.f, 30.f, 9.f, 2.3f, 2.35f, 32.f, 1.6f, 1.0f, RWD, E_V8, "STREET"},
    {"BANDIT", "Quick off the line, lower top speed.", M_GREEN, 18.f, 28.5f, 9.f, 2.4f, 2.4f, 32.f, 1.5f, 1.0f, RWD, E_V8, "STREET"},
    {"HORNET", "Highest top speed of the trucks. Loose rear end.", M_YELLOW, 14.f, 32.f, 8.f, 1.9f, 2.25f, 31.f, 1.6f, 1.0f, RWD, E_V8, "STREET"},
    {"PHANTOM", "Grips like glue. Hard to slide.", M_PURPLE, 15.f, 30.f, 11.f, 3.0f, 2.45f, 33.f, 1.7f, 1.0f, AWD, E_V8, "STREET"},
    {"ALLEY CAT", "Motorbike. Explosive, twitchy, light.", M_BIKE, 19.f, 31.f, 8.5f, 2.0f, 2.6f, 34.f, 0.5f, 1.0f, RWD, E_BIKE, "STREET"},
    {"MOCHI", "Kei box car. Slow, nimble, shameless.", M_MOCHI, 12.5f, 25.5f, 9.5f, 2.6f, 2.75f, 33.f, 0.75f, 1.2f, FWD, E_I4, "JDM"},
    {"HACHI", "Featherweight 80s coupe. No power, all slide.", M_HACHI, 14.5f, 29.f, 9.f, 1.7f, 2.6f, 31.f, 0.95f, 1.0f, RWD, E_I4, "JDM"},
    {"TAIYO", "Turbo straight-six. Monster top end.", M_TAIYO, 16.f, 33.5f, 9.5f, 2.1f, 2.35f, 32.f, 1.5f, 1.15f, RWD, E_I6T, "JDM"},
    {"KITSUNE", "Rotary screamer. Light, sharp, loves a slide.", M_KITSUNE, 16.5f, 31.5f, 10.f, 2.0f, 2.65f, 33.f, 1.25f, 1.0f, RWD, E_ROTARY, "JDM"},
    {"KAZE R", "Twin-turbo four-wheel drive. Grips and forgives.", M_KAZE, 17.5f, 32.5f, 11.f, 2.6f, 2.45f, 34.f, 1.55f, 1.0f, AWD, E_I6T, "JDM"},
    {"RONIN", "Rally sedan. Best launch, king of snow.", M_RONIN, 18.5f, 31.f, 11.5f, 2.5f, 2.55f, 35.f, 1.35f, 1.0f, AWD, E_I4T, "JDM"},
    {"STURM 9", "Rear-engined icon. Brakes late, bites back.", M_STURM, 18.f, 33.5f, 10.5f, 2.3f, 2.5f, 37.f, 1.45f, 1.0f, RWD, E_FLAT6, "EURO"},
    {"STURM RS", "Track weapon. Huge wing, huge grip.", M_STURM_RS, 18.5f, 34.5f, 12.5f, 2.8f, 2.6f, 38.f, 1.4f, 1.0f, RWD, E_FLAT6, "EURO"},
    {"OBSIDIAN", "V12 wedge. The highest top speed in the game.", M_OBSIDIAN, 20.f, 37.5f, 12.2f, 2.4f, 2.45f, 37.5f, 1.6f, 1.1f, AWD, E_V12, "HYPER"},
    {"HALO X", "Electric hypercar. Brutal launch, silent.", M_HALO, 23.f, 35.5f, 13.f, 3.0f, 2.6f, 37.f, 1.7f, 1.2f, AWD, E_EV, "HYPER"},
};
const CarSpec COP_SPEC = {"INTERCEPTOR", "", M_POLICE, 17.f, 29.f, 10.5f, 2.6f, 2.45f, 35.f, 1.8f, 1.0f, AWD, E_V8, "POLICE"};
const CarSpec TRAFFIC_SPEC = {"CIVILIAN", "", M_SEDAN, 10.f, 20.f, 9.f, 3.0f, 2.2f, 30.f, 1.3f, 1.0f, FWD, E_I4, "CIVIL"};

// ------------------------------------------------------------------ gearbox
// per engine (E_V8 .. E_BIKE): gears, revs of peak torque, how much torque falls away from the peak, turbo lag, shift cut
struct GearboxChar { int gears; float peak, fall, lag, cut; };
static const GearboxChar GEARBOX[] = {
    {5, 0.45f, 0.35f, 0.00f, 0.13f},  // E_V8: big low-down shove, slow manual shifts
    {5, 0.72f, 0.45f, 0.00f, 0.12f},  // E_I4: needs revs
    {6, 0.62f, 0.40f, 0.22f, 0.11f},  // E_I4T: turbo lag, then a kick
    {6, 0.60f, 0.40f, 0.25f, 0.11f},  // E_I6T: big turbo, lag low down
    {5, 0.80f, 0.50f, 0.00f, 0.11f},  // E_ROTARY: all at the top
    {6, 0.68f, 0.40f, 0.00f, 0.08f},  // E_FLAT6: paddle shifts
    {7, 0.62f, 0.35f, 0.00f, 0.07f},  // E_V12: flat and quick
    {1, 0.00f, 0.35f, 0.00f, 0.00f},  // E_EV: one gear, full torque from zero, fades at speed
    {6, 0.75f, 0.45f, 0.00f, 0.06f},  // E_BIKE: quickshifter
};
static const GearboxChar &gbox(int e) { return GEARBOX[std::max(0, std::min(8, e))]; }
int engineGears(int engine) { return gbox(engine).gears; }
// closer ratios up high, like a real gearbox
float gearTop(int gear, int gears) { return 1.04f * powf((float)gear / gears, 0.75f); }
float torqueCurve(int engine, float r) {
    const GearboxChar &G = gbox(engine);
    r = clampf(r, 0.f, 1.f);
    float d = r - G.peak;
    float t = 1.f - G.fall * d * d / (d < 0 ? std::max(G.peak * G.peak, 0.01f) : std::max((1 - G.peak) * (1 - G.peak), 0.01f));
    if (G.lag > 0) t *= 1.f - G.lag * clampf(1 - r / 0.45f, 0.f, 1.f);  // boost builds with revs
    return clampf(t, 0.3f, 1.f);
}
float shiftCut(int engine) { return gbox(engine).cut; }

int perfIndex(const CarSpec &s) {
    // weights fitted to bot lap times on all five tracks (./street_rats --bench): grip matters most
    float pi = 208 + (s.top - 24) * 17 + (s.accel - 12) * 12.4f + (s.grip - 8) * 40 + (s.steer - 2.2f) * 6 + (s.brake - 30) * 7;
    return std::max(100, std::min(999, (int)lroundf(pi)));
}

const char *perfClass(int pi) {
    return pi < 350 ? "D" : pi < 450 ? "C" : pi < 540 ? "B" : pi < 650 ? "A" : pi < 720 ? "S" : "X";
}

Color classColor(int pi) {
    return pi < 350 ? Color{150, 200, 255, 255} : pi < 450 ? Color{90, 240, 120, 255} : pi < 540 ? Color{255, 214, 60, 255}
         : pi < 650 ? Color{255, 130, 40, 255}   : pi < 720 ? Color{255, 50, 60, 255}   : Color{200, 90, 255, 255};
}

const char *driveName(int drive) { return drive == AWD ? "AWD" : drive == FWD ? "FWD" : "RWD"; }

static constexpr float REVERSE_TOP = 9.f;

float gripLimit(const CarSpec &s, float surface) { return s.grip * 3.5f * surface; }

float cornerSpeed(const CarSpec &s, float k, float surface) {
    if (k < 1e-4f) return 1e9f;
    float vg = sqrtf(gripLimit(s, surface) / k);
    // steering: the yaw rate, steer * (1 - 0.4 v / top), has to reach v * k
    float S = s.steer;
    float vs = (S / k) / (1 + 0.4f * S / (k * s.top));
    return std::min(vg, vs);
}

float Car::radius() const {
    if (spec.model == M_BIKE) return 0.55f;
    return clampf(modelGeom(spec.model).halfWid + 0.02f, 0.62f, 0.84f);
}

float Car::trackSpeed(const Track &tr) const {
    int i = hint >= 0 && hint < (int)tr.tan.size() ? hint : 0;
    return dot(v, tr.tan[i]);
}

void Car::place3(Vector2 pos, float yawRad, const Track &tr) {
    p = pos; v = V(0, 0); yaw = yawRad; yawRate = 0; slip = 0; drifting = false; nitroOn = false;
    TrackPos tp = tr.project(p, -1);
    hint = tp.i; s = prevS = tp.s; lat = tp.lat;
    surface = tr.grip;
}

void Car::physics(float dt, const CarInput &in, const Track &tr) {
    Vector2 f = fwdOf(yaw), r = rightOf(yaw);
    float vf = dot(v, f), vr = dot(v, r);
    float spd = len(v);
    impact = 0;
    wallT = std::max(0.f, wallT - dt);
    boostT = std::max(0.f, boostT - dt);
    scrape = std::max(0.f, scrape - dt * 4);

    // ---- nitro
    nitroOn = in.nitro && nitro > 0.005f && vf > 3;
    if (nitroOn) nitro = std::max(0.f, nitro - dt * 0.26f);
    float top = spec.top * topMul * (nitroOn ? 1 + 0.27f * spec.nitroPow : 1.f) * (boostT > 0 ? 1.05f : 1.f);
    // traction: four-wheel drive puts its power down on any surface
    float traction = spec.drive == AWD ? 1.f : lerpf(1.f, surface, 0.6f);
    float brakeDecel = spec.brake * (0.75f + 0.25f * surface);

    // ---- gearbox: shift on the revs of the car's own top speed (not the nitro-boosted one)
    int gears = engineGears(spec.engine);
    float gtop = std::max(5.f, spec.top * topMul);
    shiftedUp = false;
    shiftT = std::max(0.f, shiftT - dt);
    if (gear > gears) gear = gears;
    if (gear < gears && vf > gearTop(gear, gears) * gtop * 0.97f && shiftT <= 0) {
        gear++;
        shiftedUp = true;
        if (in.throttle > 0.3f) shiftT = shiftCut(spec.engine);  // lifting off already: no cut to feel
    }
    while (gear > 1 && vf < gearTop(gear - 1, gears) * gtop * 0.80f) gear--;
    float revs = clampf(fabsf(vf) / (gearTop(gear, gears) * gtop), 0.f, 1.f);
    if (gear == 1) revs = std::max(revs, 0.12f + 0.3f * in.throttle * clampf(1 - fabsf(vf) / (gearTop(1, gears) * gtop), 0.f, 1.f));  // clutch slip
    rpm = revs;
    // pull: the torque curve at these revs, more in low gears (shorter ratios), nothing while a shift is in progress.
    // Scaled so a full run through the gears gives about the same time to top speed as the old flat pull.
    float gearMul = gears > 1 ? lerpf(1.10f, 1.05f, (gear - 1) / (float)(gears - 1)) : 1.f;
    float pull = torqueCurve(spec.engine, revs) * gearMul * 1.25f * (shiftT > 0 ? 0.08f : 1.f);
    if (nitroOn) pull = std::max(pull, 0.6f);  // nitro carries through a shift
    float engAcc = spec.accel * accelMul * traction * pull + (nitroOn ? 11.f * spec.nitroPow : 0.f);

    // ---- engine and brakes (along the heading)
    if (in.throttle > 0.01f) {
        if (vf < -0.5f) vf += brakeDecel * in.throttle * dt;
        else if (vf < top) vf = std::min(top, vf + engAcc * in.throttle * clampf((top - vf) / (top * 0.35f), 0.f, 1.f) * dt);
    }
    if (in.brake > 0.01f) {
        if (vf > 0.5f) vf = std::max(0.f, vf - brakeDecel * in.brake * dt);
        else vf = std::max(-REVERSE_TOP, vf - 10.f * in.brake * dt);
    }
    if (in.throttle <= 0.01f && in.brake <= 0.01f) vf -= signf(vf) * std::min(fabsf(vf), 3.5f * dt);  // engine braking
    if (vf > top) vf = std::max(top, vf - 5.f * dt);  // nitro wearing off
    if (in.handbrake) vf -= signf(vf) * std::min(fabsf(vf), 5.f * dt);

    // ---- grip and drifting (sideways)
    slip = atan2f(vr, std::max(fabsf(vf), 1.f));
    float kick = spec.drive == AWD ? 0.36f : spec.drive == FWD ? 0.42f : 0.30f;  // power oversteer
    if (in.handbrake && spd > 8) drifting = true;
    if (!drifting && fabsf(slip) > kick && spd > 12) drifting = true;
    // no drift button: a really hard turn at speed (near full lock for a moment) breaks the rear loose
    bool hardTurn = autoDrift && fabsf(in.steer) > 0.9f && vf > 14.f;
    hardT = hardTurn ? hardT + dt : 0.f;
    if (hardTurn && hardT > 0.25f && !drifting) {
        drifting = true;
        yawRate += -signf(in.steer) * 0.6f;  // a little flick so the slide starts cleanly
    }
    float g = spec.grip * gripMul;
    if (drifting) {
        g = in.handbrake ? 0.9f : spec.driftGrip * (0.7f + 0.3f * surface) * (hardTurn ? 0.85f : 1.f);
        if ((fabsf(slip) < 0.08f && !in.handbrake) || spd < 5.5f) drifting = false;
        vf -= fabsf(vr) * 0.15f * dt;  // a slide scrubs a little speed
    }
    float take = vr * (1 - expf(-g * dt));
    if (!drifting) {  // the tyres can only push so hard: overcook a bend and the car slides
        float cap = gripLimit(spec, surface) * gripMul * dt;
        if (fabsf(take) > cap) take = signf(take) * cap;
    }
    vr -= take;

    // ---- steering: yaw rate falls off with speed; drifts rotate further
    float sp = clampf(fabsf(vf) / 5.f, 0, 1) * signf(vf);
    float steerRate = spec.steer * (1 - 0.4f * clampf(fabsf(vf) / spec.top, 0, 1));
    float target = -in.steer * steerRate * sp;
    if (drifting) target *= 1.45f;
    if (in.handbrake) target *= 1.2f;
    yawRate = approach(yawRate, target, 10.f, dt);
    yaw = wrapAngle(yaw + yawRate * dt);

    v = f * vf + r * vr;  // velocity stays in the world frame; the new heading creates slip next frame
    p += v * dt;

    // ---- barriers
    TrackPos tp = tr.project(p, hint);
    if (fabsf(tp.lat) > WALL + 4.f) tp = tr.project(p, -1);  // lost the hint (teleport, reset)
    hint = tp.i; s = tp.s; lat = tp.lat;
    float lim = WALL - radius();
    if (fabsf(lat) > lim) {
        Vector2 n = rightOfDir(tp.t) * signf(lat);  // points into the wall
        p -= n * (fabsf(lat) - lim);
        lat = signf(lat) * lim;
        float vn = dot(v, n);
        if (vn > 0) {
            v -= n * (vn * (role == R_PLAYER ? 1.1f : 1.3f));  // the player glances off instead of bouncing back
            v = v * (1 - clampf(vn * (role == R_PLAYER ? 0.016f : 0.025f), 0.f, role == R_PLAYER ? 0.22f : 0.35f));
            yawRate *= 0.5f;
            if (role == R_PLAYER) yaw = wrapAngle(yaw + wrapAngle(yawOf(tp.t * signf(dot(v, tp.t) + 0.01f)) - yaw) * 0.25f);  // nudge it back along the road
            impact = std::max(impact, vn);
            if (vn > 2.5f) wallT = 0.35f;
        }
        float along = fabsf(dot(v, tp.t));
        if (along > 4) scrape = std::max(scrape, clampf(along / 24.f, 0.2f, 1.f));
    }

    // ---- visuals
    steerVis = approach(steerVis, in.steer, 12.f, dt);
    wheelSpin += vf * dt / std::max(0.2f, modelGeom(spec.model).wheelR);
    roll = approach(roll, clampf(-yawRate * fabsf(vf) * 0.006f, -0.12f, 0.12f), 8.f, dt);
    pitch = approach(pitch, in.brake > 0 && vf > 2 ? 0.05f : (in.throttle > 0 && vf < top * 0.5f ? -0.035f : 0.f), 6.f, dt);
}

bool Car::updateLaps(const Track &tr) {
    bool done = false;
    float L = tr.length;
    if (s > L * 0.45f && s < L * 0.55f) halfway = true;
    if (prevS > L - 40 && s < 40) {  // crossed the line forwards
        if (halfway) { lap++; halfway = false; done = true; }
    } else if (prevS < 40 && s > L - 40) {  // backwards over the line
        lap--; halfway = true;
    }
    prevS = s;
    return done;
}

// ------------------------------------------------------------------ AI
// Steer toward a point, clamp to -1..1. The yaw-rate term damps the swing.
static float steerTo(const Car &c, Vector2 target, float gain = 2.4f) {
    float err = wrapAngle(yawOf(target - c.p) - c.yaw);
    return clampf(-err * gain + c.yawRate * 0.2f, -1, 1);
}

// Back out of a wall after being stuck for a while. Returns true while reversing.
static bool unstick(Car &c, CarInput &in, float vf, float err, float dt) {
    if (fabsf(vf) < 1.5f) c.stuckT += dt;
    else c.stuckT = std::max(0.f, c.stuckT - dt * 2);
    if (c.stuckT > 1.4f && c.reverseT <= 0) c.reverseT = 1.1f;
    if (c.reverseT > 0) {
        c.reverseT -= dt;
        in.throttle = 0; in.brake = 1; in.nitro = false; in.handbrake = false;
        in.steer = err > 0 ? 1.f : -1.f;  // reversing: steer the other way
        if (c.reverseT <= 0) c.stuckT = 0;
        return true;
    }
    return false;
}

CarInput aiDrive(Car &c, const Track &tr, const std::vector<Car> &cars, const Car *chase, float dt, int lapsTotal) {
    CarInput in;
    const float sk = clampf(c.aiSkill, 0, 1);
    const float vf = c.fwdSpeed();
    const float lim = WALL - 1.15f;
    const float look = 5 + fabsf(vf) * 0.45f;
    const float sl = c.s + look;

    // ---- the line: the racing line, blended with a personal lane by less skilled drivers
    float lineW = 0.45f + 0.55f * sk;
    float pref = tr.lineAt(sl) * lineW + c.aiLane * (1 - lineW);

    // the next real bend and which side its inside is
    float bendD = 1e9f;
    for (float d = 8; d <= 70; d += 4) {
        float k = tr.lineCurvAt(c.s + d);
        if (k > 0.045f) { bendD = d; break; }
    }
    float inside = 0;
    if (bendD < 1e8f) {
        Vector2 t0 = tr.tangentAt(c.s + bendD - 4), t1 = tr.tangentAt(c.s + bendD + 12);
        inside = cross(t0, t1) > 0 ? 1.f : -1.f;  // + turning right, whose inside is +lat
    }

    // ---- racecraft: defend the inside when someone is right behind (skilled drivers only)
    c.defendT = std::max(0.f, c.defendT - dt);
    c.overtakeT = std::max(0.f, c.overtakeT - dt);
    if (c.isRacer() && sk > 0.5f && c.defendT <= 0 && bendD < 55 && bendD > 18) {
        for (auto &o : cars) {
            if (&o == &c || !o.isRacer()) continue;
            float ds = tr.deltaS(c.s, o.s);
            if (ds < -1.5f && ds > -11 && o.fwdSpeed() > vf - 1) { c.defendT = 1.6f + sk; break; }
        }
    }
    if (c.defendT > 0 && inside != 0) pref = lerpf(pref, inside * 2.6f, 0.75f);

    // ---- mistakes (less skilled drivers): brake late, run wide, lift
    c.mistakeT = std::max(0.f, c.mistakeT - dt);
    c.nextMistake -= dt;
    if (c.nextMistake <= 0 && c.role == R_RIVAL) {
        c.nextMistake = frand(5.f, 12.f);
        if (bendD < 50 && chance(powf(1 - sk, 1.5f) * 0.65f)) {
            c.mistakeT = frand(1.0f, 1.8f);
            int kind = irand(0, 2);
            c.mistakeLate = kind == 0 ? 1.f : 0.f;
            c.mistakeOff = kind == 1 ? -inside * 2.8f : 0.f;
            if (kind == 2) c.mistakeLate = -1;  // a lift
        }
    }
    if (c.mistakeT > 0 && c.mistakeOff != 0) pref = clampf(pref + c.mistakeOff, -lim, lim);

    // ---- traffic, rivals and oncoming cars: score every lane position and take the cheapest
    const float vm = c.trackSpeed(tr);
    float bestX = pref, bestCost = 1e18f, blockSpeed = 1e9f;
    const float horizon = 1.3f + 1.0f * sk;
    float hazard[25] = {};
    float blockAt[25];
    for (float &b : blockAt) b = 1e9f;
    const int NC = 25;
    auto xOf = [&](int k) { return -lim + 2 * lim * k / (NC - 1); };
    for (auto &o : cars) {
        if (&o == &c || (chase && &o == chase)) continue;
        float ds = tr.deltaS(c.s, o.s);
        if (ds < -3.5f || ds > 75) continue;
        float vo = o.trackSpeed(tr);
        float closing = vm - vo;
        float t;
        if (ds < 3.2f) t = 0;  // alongside
        else if (closing > 0.3f) t = (ds - 3.2f) / closing;
        else continue;  // pulling away from us
        if (t > horizon) continue;
        bool oncoming = vo < -2;
        float w = (o.role == R_TRAFFIC ? 2.5f : 2.3f) + (oncoming ? 0.6f : 0.f);
        float urgency = (oncoming ? 3.f : 1.f) / (0.25f + t);
        for (int k = 0; k < NC; k++) {
            float gap = fabsf(xOf(k) - o.lat);
            if (gap < w) {
                hazard[k] += urgency * (1.2f - gap / w);
                blockAt[k] = std::min(blockAt[k], oncoming ? 0.f : std::max(0.f, vo));
            }
        }
    }
    int bestK = 0;
    for (int k = 0; k < NC; k++) {
        float x = xOf(k);
        float cost = hazard[k] * 6 + fabsf(x - pref) * 0.35f + fabsf(x - c.aiOff) * 0.12f;
        if (cost < bestCost) { bestCost = cost; bestX = x; bestK = k; }
    }
    if (hazard[bestK] > 0.8f) blockSpeed = blockAt[bestK];  // boxed in: follow whoever is there
    if (fabsf(bestX - pref) > 0.6f) c.overtakeT = 0.5f;
    float laneRate = 2.2f + 2.0f * sk;
    c.aiOff = approach(c.aiOff, bestX, laneRate, dt);

    Vector2 target = tr.pointAt(sl) + rightOfDir(tr.tangentAt(sl)) * c.aiOff;

    // ---- speed: the fastest speed from which every bend in braking range can still be made
    float margin = 0.84f + 0.16f * sk;
    float planBrake = c.spec.brake * (0.75f + 0.25f * c.surface) * (0.58f + 0.2f * sk);
    if (c.mistakeT > 0 && c.mistakeLate > 0) planBrake *= 1.7f;  // brakes too late
    float dev = fabsf(c.aiOff - tr.lineAt(sl));
    float vT = 1e9f;
    for (float d = 2; d <= 72; d += 2.5f) {
        float kk = std::max(tr.lineCurvAt(c.s + d), tr.curvatureAt(c.s + d) * clampf(dev / 6.f, 0.f, 0.8f));
        if (kk < 0.004f) continue;
        kk *= 1 + 0.08f * dev;
        float vk = cornerSpeed(c.spec, kk, c.surface) * margin;
        vT = std::min(vT, sqrtf(vk * vk + 2 * planBrake * std::max(0.f, d - 3)));
    }
    vT = std::min(vT, blockSpeed + 1.0f);

    if (chase) {
        float ds = tr.deltaS(c.s, chase->s);
        if (fabsf(ds) < 40 && dist(c.p, chase->p) < 30) target = chase->p + chase->v * 0.35f;  // ram it
        if (ds > 15) vT = vT * 1.1f;  // still chasing: push the corners a little
    }
    if (c.patrol) vT = std::min(vT, c.cruise);

    float err = wrapAngle(yawOf(target - c.p) - c.yaw);
    in.steer = steerTo(c, target);

    if (vf > vT + 0.5f) in.brake = clampf((vf - vT) / 4.f, 0.3f, 1.f);
    else in.throttle = c.mistakeT > 0 && c.mistakeLate < 0 ? 0.55f : 1.f;

    // drifters flick the handbrake on the way into hairpins
    float kNear = std::max(tr.curvatureAt(c.s + 6), tr.curvatureAt(c.s + 10));
    if (c.aiDrifter && kNear > 0.1f && vf > 15 && fabsf(err) > 0.12f) in.handbrake = true;

    // ---- nitro: on straights; the skilled save some for the last lap and for fights
    bool straight = vT > c.spec.top * 1.15f;
    bool exitBoost = vf < c.spec.top * 0.9f;
    bool lastLap = c.isRacer() && c.lap >= lapsTotal - 1;
    bool fight = false;
    for (auto &o : cars) {
        if (&o == &c || !o.isRacer()) continue;
        float ds = tr.deltaS(c.s, o.s);
        if (fabsf(ds) < 14) { fight = true; break; }
    }
    float reserve = lastLap || fight ? 0.f : 0.25f * sk;
    bool want = straight && fabsf(err) < 0.15f && vf > 12 && c.nitro > reserve + 0.03f && !c.patrol;
    if (sk > 0.4f) want = want && (exitBoost || fight || lastLap);
    else want = want && c.nitro > 0.3f;
    in.nitro = want;

    unstick(c, in, vf, err, dt);
    return in;
}

CarInput trafficDrive(Car &c, const Track &tr, const std::vector<Car> &cars, float dt) {
    CarInput in;
    const float vf = c.fwdSpeed();
    const float dir = (float)c.dir;
    float look = 4 + fabsf(vf) * 0.5f;
    float sl = c.s + dir * look;
    float lane = c.aiLane;

    // gentle in the bends
    float vT = c.cruise;
    for (float d = 3; d <= 33; d += 3) {
        float kk = tr.curvatureAt(c.s + dir * d);
        if (kk > 0.01f) vT = std::min(vT, sqrtf(13.f / kk) + d * 0.25f);
    }
    // keep a gap to whatever is ahead in this lane; flinch away from something coming head on
    float hoot = 0;
    for (auto &o : cars) {
        if (&o == &c) continue;
        float ds = tr.deltaS(c.s, o.s) * dir;
        if (ds <= 0 || ds > 30) continue;
        if (fabsf(o.lat - c.lat) > 2.0f) continue;
        float ov = o.trackSpeed(tr) * dir;  // its speed in our direction; negative when coming at us
        float gap = ds - 3.6f;
        vT = std::min(vT, std::max(0.f, std::max(0.f, ov) + gap * 0.7f - 1.5f));
        if (ov < -2.f && gap < 22) {
            hoot = 1;
            lane = c.aiLane + signf(c.aiLane) * 1.1f;
        }
        if (o.role != R_TRAFFIC && gap < 9 && fabsf(o.lat - c.lat) < 1.6f) hoot = 1;
    }
    // easy difficulty: give the player room. Pull towards the kerb and ease off when the player is
    // close behind, and move over early for a player coming the other way.
    if (c.yieldPlayer > 0)
        for (auto &o : cars) {
            if (o.role != R_PLAYER) continue;
            float ds = tr.deltaS(c.s, o.s) * dir;  // + the player is ahead of us
            float side = fabsf(c.aiLane) > 0.3f ? signf(c.aiLane) : 1.f;
            if (ds < 0 && ds > -28 && fabsf(o.lat - c.lat) < 2.6f) {  // closing in from behind
                lane = c.aiLane + side * 1.8f * c.yieldPlayer;
                vT = std::min(vT, c.cruise * (1 - 0.35f * c.yieldPlayer));
                hoot = 0;
            } else if (ds > 0 && ds < 40 && o.trackSpeed(tr) * dir < -2.f && fabsf(o.lat - c.lat) < 3.f) {  // coming at us
                lane = c.aiLane + side * 2.0f * c.yieldPlayer;
            }
        }
    c.wantHorn = hoot > 0;
    lane = clampf(lane, -(WALL - 1.0f), WALL - 1.0f);

    Vector2 target = tr.pointAt(sl) + rightOfDir(tr.tangentAt(sl)) * lane;
    in.steer = steerTo(c, target, 2.2f);
    if (vf > vT + 0.4f) in.brake = clampf((vf - vT) / 3.f, 0.25f, 1.f);
    else if (vf < vT - 0.2f) in.throttle = clampf((vT - vf) / 3.f, 0.3f, 1.f);

    float err = wrapAngle(yawOf(target - c.p) - c.yaw);
    unstick(c, in, vf, err, dt);
    return in;
}
