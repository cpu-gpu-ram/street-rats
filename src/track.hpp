// The circuit: a loop of Kenney track tiles on a grid, plus a sampled centre line that physics,
// AI, lap counting and the minimap all use.
#pragma once
#include "common.hpp"

enum TileType { T_STRAIGHT, T_CORNER, T_FINISH };
enum DecoKind { D_FOREST, D_TENTS, D_EMPTY };

struct Tile { int cx, cz, type; float rot; };  // rot in degrees about +Y
struct Deco { int cx, cz, kind; float rot; };

struct TrackPos {
    int i = 0;        // centre-line segment index
    float s = 0;      // distance along the lap
    float lat = 0;    // signed offset from the centre line, + is the right-hand side
    Vector2 c{0, 0};  // closest centre-line point
    Vector2 t{0, 1};  // direction of travel there
};

struct Track {
    std::vector<Tile> tiles;
    std::vector<Deco> decos;
    std::vector<Vector2> pts, tan;
    std::vector<float> sAt, curv;  // distance along the lap, curvature (1/radius)
    float length = 0;
    float minX = 0, maxX = 0, minZ = 0, maxZ = 0;  // world bounds of the road tiles

    // moves: one letter per tile (N E S W), starting from cell (sx, sz); must return to the start
    bool build(const std::string &moves, int sx, int sz, unsigned decoSeed);
    TrackPos project(Vector2 p, int hint) const;  // hint < 0 searches the whole loop
    Vector2 pointAt(float s) const;
    Vector2 tangentAt(float s) const;
    float curvatureAt(float s) const;
    float wrapS(float s) const { s = fmodf(s, length); return s < 0 ? s + length : s; }
    float deltaS(float a, float b) const;  // shortest signed lap distance from a to b
    int indexAt(float s) const;
};

// The circuit used by the demo.
extern const char *TRACK_MOVES;
constexpr int TRACK_SX = 0, TRACK_SZ = 2;
