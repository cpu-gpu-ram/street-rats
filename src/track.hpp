// The circuits: loops of Kenney track tiles on a grid, plus a sampled centre line that physics,
// AI, lap counting and the minimap all use, a racing line for the AI, and each track's look.
#pragma once
#include <vector>
#include "common.hpp"

enum TileType { T_STRAIGHT, T_CORNER, T_FINISH };
enum DecoKind { D_FOREST, D_TENTS, D_EMPTY };

struct Tile { int cx, cz, type; float rot; };  // rot in degrees about +Y
struct Deco { int cx, cz, kind; float rot; };
struct Lamp { Vector2 p, toRoad; };

enum ThemeId { TH_DUSK, TH_CITY, TH_TOUGE, TH_DESERT, TH_SNOW, TH_COUNT };

struct Theme {
    Color skyTop, skyLow, fog, ground;
    Vector3 sunDir;
    float sunCol[3], amb[3];
    float fogNear, fogFar;
    bool night;
};
extern const Theme THEMES[TH_COUNT];

struct TrackDef {
    const char *name, *blurb, *conditions;
    const char *moves;  // one letter per tile (N E S W); must return to the start
    int sx, sz;
    unsigned seed;      // scenery
    int theme;
    float grip;         // 1 = dry tarmac
    int traffic;        // how busy it is: 0 quiet, 1 normal, 2 busy
};
// Plugins (plugins.cpp) add their tracks after these, up to MAX_TRACKS in all.
constexpr int BUILTIN_TRACKS = 5, MAX_TRACKS = 64;
extern std::vector<TrackDef> TRACKS;
inline int numTracks() { return (int)TRACKS.size(); }

struct TrackPos {
    int i = 0;        // centre-line segment index
    float s = 0;      // distance along the lap
    float lat = 0;    // signed offset from the centre line, + is the right-hand side
    Vector2 c{0, 0};  // closest centre-line point
    Vector2 t{0, 1};  // direction of travel there
};

// one world unit is this many metres (the HUD's km/h uses the same scale)
constexpr float METRES = KMH / 3.6f;

struct Track {
    int id = 0, theme = TH_DUSK;
    float grip = 1;
    std::vector<Tile> tiles;
    std::vector<Deco> decos;
    std::vector<std::pair<int, int>> freeCells;  // grid cells around the road with nothing on them
    std::vector<Lamp> lamps;
    std::vector<Vector2> pts, tan;
    std::vector<float> sAt, curv;  // distance along the lap, curvature (1/radius)
    std::vector<float> rl, rlCurv; // racing line: offset from the centre line, and its curvature
    float length = 0;
    float minX = 0, maxX = 0, minZ = 0, maxZ = 0;  // world bounds of the road tiles
    int corners = 0, hairpins = 0, longestStraight = 0;  // in tiles

    // moves: one letter per tile (N E S W), starting from cell (sx, sz); must return to the start
    bool build(const std::string &moves, int sx, int sz, unsigned decoSeed);
    bool buildDef(int trackId);
    TrackPos project(Vector2 p, int hint) const;  // hint < 0 searches the whole loop
    Vector2 pointAt(float s) const;
    Vector2 tangentAt(float s) const;
    float curvatureAt(float s) const;
    float lineAt(float s) const;       // racing-line offset
    float lineCurvAt(float s) const;   // racing-line curvature
    float wrapS(float s) const { s = fmodf(s, length); return s < 0 ? s + length : s; }
    float deltaS(float a, float b) const;  // shortest signed lap distance from a to b
    int indexAt(float s) const;
    bool onRoad(Vector2 p, float margin) const;  // inside the barriers (plus margin)

  private:
    void racingLine();
};

// Traffic lanes: lateral offsets from the centre line. side is +1 when traffic keeps right,
// -1 when it keeps left. Lane 0 is the inner lane, lane 1 the outer.
inline float laneLat(int side, bool oncoming, int lane) {
    float l = (lane == 0 ? 1.75f : 4.85f) * ROAD_K;
    return (oncoming ? -side : side) * l;
}
