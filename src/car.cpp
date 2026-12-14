#include "car.hpp"

// name, blurb, model, accel, top speed, grip, drift grip, steering
const CarSpec SPECS[M_COUNT] = {
    {"RAT ROD", "All-rounder. Easy to drift.", M_RED, 15.f, 30.f, 9.f, 2.3f, 2.35f},
    {"BANDIT", "Quick off the line, lower top speed.", M_GREEN, 18.f, 28.5f, 9.f, 2.4f, 2.4f},
    {"HORNET", "Highest top speed. Loose rear end.", M_YELLOW, 14.f, 32.f, 8.f, 1.9f, 2.25f},
    {"PHANTOM", "Grips like glue. Hard to slide.", M_PURPLE, 15.f, 30.f, 11.f, 3.0f, 2.45f},
    {"ALLEY CAT", "Motorbike. Explosive, twitchy.", M_BIKE, 19.f, 31.f, 8.5f, 2.0f, 2.6f},
};

static constexpr float BRAKE = 32.f, REVERSE_TOP = 9.f;
static constexpr float HALF_W = 0.8f;

void Car::place3(Vector2 pos, float yawRad, const Track &tr) {
    p = pos; v = V(0, 0); yaw = yawRad; yawRate = 0; slip = 0; drifting = false; nitroOn = false;
    TrackPos tp = tr.project(p, -1);
    hint = tp.i; s = prevS = tp.s; lat = tp.lat;
}

void Car::physics(float dt, const CarInput &in, const Track &tr) {
    Vector2 f = fwdOf(yaw), r = rightOf(yaw);
    float vf = dot(v, f), vr = dot(v, r);
    float spd = len(v);
    impact = 0;
    wallT = std::max(0.f, wallT - dt);
    boostT = std::max(0.f, boostT - dt);

    // ---- nitro
    nitroOn = in.nitro && nitro > 0.005f && vf > 3;
    if (nitroOn) nitro = std::max(0.f, nitro - dt * 0.26f);
    float top = spec.top * topMul * (nitroOn ? 1.27f : 1.f) * (boostT > 0 ? 1.05f : 1.f);
    float acc = spec.accel * accelMul + (nitroOn ? 11.f : 0.f);

    // ---- engine and brakes (along the heading)
    if (in.throttle > 0.01f) {
        if (vf < -0.5f) vf += BRAKE * in.throttle * dt;
        else if (vf < top) vf = std::min(top, vf + acc * in.throttle * clampf((top - vf) / (top * 0.35f), 0.f, 1.f) * dt);
    }
    if (in.brake > 0.01f) {
        if (vf > 0.5f) vf = std::max(0.f, vf - BRAKE * in.brake * dt);
        else vf = std::max(-REVERSE_TOP, vf - 10.f * in.brake * dt);
    }
    if (in.throttle <= 0.01f && in.brake <= 0.01f) vf -= signf(vf) * std::min(fabsf(vf), 3.5f * dt);  // engine braking
    if (vf > top) vf = std::max(top, vf - 5.f * dt);  // nitro wearing off
    if (in.handbrake) vf -= signf(vf) * std::min(fabsf(vf), 5.f * dt);

    // ---- grip and drifting (sideways)
    slip = atan2f(vr, std::max(fabsf(vf), 1.f));
    if (in.handbrake && spd > 8) drifting = true;
    if (!drifting && fabsf(slip) > 0.3f && spd > 12) drifting = true;  // power oversteer
    float g = spec.grip * gripMul;
    if (drifting) {
        g = in.handbrake ? 0.9f : spec.driftGrip;
        if ((fabsf(slip) < 0.08f && !in.handbrake) || spd < 5.5f) drifting = false;
        vf -= fabsf(vr) * 0.15f * dt;  // a slide scrubs a little speed
    }
    vr *= expf(-g * dt);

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
    float lim = WALL - HALF_W;
    if (fabsf(lat) > lim) {
        Vector2 n = rightOfDir(tp.t) * signf(lat);  // points into the wall
        p -= n * (fabsf(lat) - lim);
        lat = signf(lat) * lim;
        float vn = dot(v, n);
        if (vn > 0) {
            v -= n * (vn * 1.3f);
            v = v * (1 - clampf(vn * 0.025f, 0.f, 0.35f));
            yawRate *= 0.6f;
            impact = std::max(impact, vn);
            if (vn > 2.5f) wallT = 0.35f;
        }
    }

    // ---- visuals
    steerVis = approach(steerVis, in.steer, 12.f, dt);
    wheelSpin += vf * dt / 0.3f;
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
CarInput aiDrive(Car &c, const Track &tr, const std::vector<Car> &cars, const Car *chase, float dt) {
    CarInput in;
    float vf = c.fwdSpeed();
    float look = 5 + fabsf(vf) * 0.45f;
    float sl = c.s + look;

    // lane: own preference on straights, cut to the inside of corners
    float kAhead = 0;
    for (float d = 4; d <= 24; d += 4) kAhead = std::max(kAhead, tr.curvatureAt(c.s + d));
    Vector2 t0 = tr.tangentAt(c.s + 4), t1 = tr.tangentAt(c.s + 22);
    float inside = cross(t0, t1) > 0 ? 1.f : -1.f;  // + turning right, whose inside is +lat
    float k = clampf(kAhead / 0.12f, 0, 1);
    float lane = c.aiLane * (1 - k) + inside * 3.6f * k;

    // go around a slower car in front
    for (auto &o : cars) {
        if (&o == &c) continue;
        float ds = tr.deltaS(c.s, o.s);
        if (ds > 0 && ds < 11 && fabsf(o.lat - lane) < 2.3f && o.fwdSpeed() < vf + 2)
            lane = clampf(o.lat + (lane >= o.lat ? 2.6f : -2.6f), -5.f, 5.f);
    }

    Vector2 target = tr.pointAt(sl) + rightOfDir(tr.tangentAt(sl)) * lane;

    // corner speed: the fastest speed from which every bend in braking range can still be made
    float aLat = 26.f * c.aiSkill;
    float vT = 1e9f;
    for (float d = 2; d <= 60; d += 3) {
        float kk = tr.curvatureAt(c.s + d);
        if (kk < 0.01f) continue;
        float vk = sqrtf(aLat / kk);
        vT = std::min(vT, sqrtf(vk * vk + 2 * BRAKE * 0.75f * std::max(0.f, d - 3)));
    }

    if (chase) {
        float ds = tr.deltaS(c.s, chase->s);
        if (fabsf(ds) < 40 && dist(c.p, chase->p) < 30) target = chase->p + chase->v * 0.35f;  // ram it
        if (ds > 15) vT = std::min(vT * 1.1f, 1e9f);  // still chasing: push the corners a little
    }
    if (c.patrol) vT = std::min(vT, c.cruise);

    float err = wrapAngle(yawOf(target - c.p) - c.yaw);
    in.steer = clampf(-err * 2.4f + c.yawRate * 0.2f, -1, 1);

    if (vf > vT + 0.5f) in.brake = clampf((vf - vT) / 4.f, 0.3f, 1.f);
    else in.throttle = 1;

    // drifters flick the handbrake on the way into hairpins
    float kNear = std::max(tr.curvatureAt(c.s + 6), tr.curvatureAt(c.s + 10));
    if (c.aiDrifter && kNear > 0.1f && vf > 15 && fabsf(err) > 0.12f) in.handbrake = true;

    bool straight = vT > c.spec.top * 1.15f;
    in.nitro = straight && c.nitro > 0.2f && vf > 14 && fabsf(err) < 0.15f && !c.patrol;

    // unstick: back out of a wall
    if (fabsf(vf) < 1.5f) c.stuckT += dt;
    else c.stuckT = std::max(0.f, c.stuckT - dt * 2);
    if (c.stuckT > 1.4f && c.reverseT <= 0) c.reverseT = 1.1f;
    if (c.reverseT > 0) {
        c.reverseT -= dt;
        in.throttle = 0; in.brake = 1; in.nitro = false;
        in.steer = err > 0 ? 1.f : -1.f;  // reversing: steer the other way
        if (c.reverseT <= 0) c.stuckT = 0;
    }
    return in;
}
