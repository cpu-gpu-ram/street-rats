// Street Rats: shared helpers.
#pragma once
#include "raylib.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

// World units: one track tile is TILE x TILE. The Kenney tiles are 10 units, drawn 2.1x across (a wide road)
// and 1.5x tall (barriers keep their height).
constexpr float TILE = 21.f;
constexpr float TILE_SCALE = TILE / 10.f;
constexpr float TILE_HEIGHT = 1.5f;
constexpr float WALL = 4.5f * TILE_SCALE;  // barrier face, measured from the road centre
constexpr float ROAD_K = WALL / 6.75f;     // road width compared with the original 1.5x tiles
constexpr float KMH = 5.8f;                // world units per second -> km/h shown on the HUD

extern std::mt19937 rng;
inline float frand(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }
inline int irand(int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); }
inline bool chance(float p) { return frand(0, 1) < p; }

inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float approach(float v, float target, float rate, float dt) { return lerpf(v, target, 1 - expf(-rate * dt)); }
inline float wrapAngle(float a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}
inline float signf(float v) { return v < 0 ? -1.f : 1.f; }

inline Vector2 V(float x, float y) { return {x, y}; }
inline float dot(Vector2 a, Vector2 b) { return a.x * b.x + a.y * b.y; }
inline float cross(Vector2 a, Vector2 b) { return a.x * b.y - a.y * b.x; }
inline float len(Vector2 a) { return sqrtf(a.x * a.x + a.y * a.y); }
inline float dist(Vector2 a, Vector2 b) { return len(a - b); }
inline Vector2 norm(Vector2 a) { float l = len(a); return l > 1e-6f ? a / l : V(0, 0); }
// The ground plane is x/z. A car's yaw turns +Z (the model's nose) toward +X.
inline Vector2 fwdOf(float yaw) { return {sinf(yaw), cosf(yaw)}; }
inline Vector2 rightOf(float yaw) { return {-cosf(yaw), sinf(yaw)}; }
inline Vector2 rightOfDir(Vector2 t) { return {-t.y, t.x}; }  // right-hand side of a travel direction
inline float yawOf(Vector2 d) { return atan2f(d.x, d.y); }
inline Vector3 V3(Vector2 p, float y) { return {p.x, y, p.y}; }
inline bool finite2(Vector2 p) { return std::isfinite(p.x) && std::isfinite(p.y); }

inline Color fadeC(Color c, float a) { c.a = (unsigned char)clampf(c.a * a, 0, 255); return c; }
inline Color mixC(Color a, Color b, float t) {
    return {(unsigned char)lerpf(a.r, b.r, t), (unsigned char)lerpf(a.g, b.g, t), (unsigned char)lerpf(a.b, b.b, t),
            (unsigned char)lerpf(a.a, b.a, t)};
}

// palette
static const Color C_INK = {14, 12, 28, 255};
static const Color C_WHITE = {245, 245, 250, 255};
static const Color C_PINK = {255, 60, 160, 255};
static const Color C_CYAN = {40, 230, 255, 255};
static const Color C_YELLOW = {255, 214, 60, 255};
static const Color C_ORANGE = {255, 130, 40, 255};
static const Color C_RED = {255, 50, 60, 255};
static const Color C_BLUE = {60, 110, 255, 255};
static const Color C_GREEN = {90, 240, 120, 255};

std::string assetPath(const std::string &rel);
