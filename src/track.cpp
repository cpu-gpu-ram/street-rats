#include "track.hpp"

// sky top, sky low, fog, ground; sun direction, sun colour, ambient; fog range; night
const Theme THEMES[TH_COUNT] = {
    // dusk: the original look
    {{34, 22, 66, 255}, {226, 122, 108, 255}, {226, 122, 108, 255}, {104, 180, 96, 255},
     {0.55f, -0.42f, 0.72f}, {1.05f, 0.80f, 0.58f}, {0.44f, 0.41f, 0.60f}, 70, 270, false},
    // city at night: purple haze from the street lights
    {{8, 8, 26, 255}, {58, 30, 84, 255}, {42, 26, 66, 255}, {62, 62, 72, 255},
     {0.30f, -0.80f, 0.40f}, {0.26f, 0.28f, 0.46f}, {0.25f, 0.24f, 0.40f}, 45, 230, true},
    // mountain pass at night: moonlight
    {{6, 10, 28, 255}, {30, 44, 82, 255}, {26, 36, 64, 255}, {46, 78, 56, 255},
     {-0.35f, -0.75f, 0.45f}, {0.34f, 0.38f, 0.58f}, {0.24f, 0.28f, 0.42f}, 40, 210, true},
    // desert at sunset
    {{60, 92, 172, 255}, {250, 172, 112, 255}, {242, 178, 124, 255}, {224, 180, 120, 255},
     {-0.60f, -0.38f, 0.50f}, {1.15f, 0.88f, 0.62f}, {0.52f, 0.46f, 0.50f}, 90, 330, false},
    // snow under a white sky
    {{124, 144, 176, 255}, {222, 230, 240, 255}, {216, 224, 236, 255}, {234, 240, 248, 255},
     {0.30f, -0.60f, 0.60f}, {0.82f, 0.86f, 0.95f}, {0.64f, 0.68f, 0.78f}, 40, 200, false},
};

// name, blurb, conditions, moves, start cell, scenery seed, theme, grip, traffic
const TrackDef TRACKS[NUM_TRACKS] = {
    {"DUSK CIRCUIT", "Forest loop at sundown. A bit of everything.", "DUSK  -  DRY",
     "NNEESSEENNEEESSSSSSWWWNWWSWWNNNN", 0, 2, 7, TH_DUSK, 1.00f, 1},
    {"HARBOUR LIGHTS", "Neon city at night. Long boulevards, busy two-way streets.", "NIGHT  -  DAMP",
     "NNNNEEESEEENEEEESSSSSSSSWWWNWWWSWWWWNNNN", 0, 0, 21, TH_CITY, 0.93f, 2},
    {"MIDNIGHT PASS", "Mountain touge. Hairpins, esses and no room for error.", "NIGHT  -  DRY",
     "NNENENENNNESESESSSSSSSWNWSSWWWWNNN", 0, 0, 33, TH_TOUGE, 1.00f, 0},
    {"SUNSET MESA", "Desert highway. Flat out on the longest straights.", "SUNSET  -  DUSTY",
     "NNNNNENENEEEEEESSSWSWSWSSSSSSWWWWWNNNN", 0, 0, 45, TH_DESERT, 0.91f, 1},
    {"WHITEOUT", "Packed snow. Low grip: four-wheel drive rules.", "DAY  -  SNOW",
     "EEEENNWNNEEESSSESSSWNWSSWWWWWWWWWNNNEEEE", 0, 0, 57, TH_SNOW, 0.72f, 0},
};

static Vector2 dirOf(char m) {
    switch (m) {
        case 'N': return {0, -1};
        case 'S': return {0, 1};
        case 'E': return {1, 0};
        default: return {-1, 0};
    }
}

// Same rotation the renderer applies (raymath MatrixRotateY).
static Vector2 rotY(Vector2 v, float deg) {
    float a = deg * DEG2RAD, c = cosf(a), s = sinf(a);
    return {c * v.x + s * v.y, -s * v.x + c * v.y};
}

static bool same(Vector2 a, Vector2 b) { return fabsf(a.x - b.x) < 0.01f && fabsf(a.y - b.y) < 0.01f; }

bool Track::buildDef(int trackId) {
    trackId = std::max(0, std::min(NUM_TRACKS - 1, trackId));
    const TrackDef &d = TRACKS[trackId];
    id = trackId;
    theme = d.theme;
    grip = d.grip;
    return build(d.moves, d.sx, d.sz, d.seed);
}

bool Track::build(const std::string &moves, int sx, int sz, unsigned decoSeed) {
    tiles.clear(); decos.clear(); pts.clear(); freeCells.clear(); lamps.clear();
    const int n = (int)moves.size();
    std::vector<std::pair<int, int>> cells;
    int cx = sx, cz = sz;
    for (int i = 0; i < n; i++) {
        cells.push_back({cx, cz});
        Vector2 d = dirOf(moves[i]);
        cx += (int)d.x; cz += (int)d.y;
    }
    if (cx != sx || cz != sz) return false;  // not a closed loop

    const int PER = 12;  // centre-line samples per tile
    corners = hairpins = longestStraight = 0;
    int run = 0;
    for (int i = 0; i < n; i++) {
        Vector2 in = dirOf(moves[(i + n - 1) % n]), out = dirOf(moves[i]);
        Vector2 c = V(cells[i].first * TILE, cells[i].second * TILE);
        Tile t{cells[i].first, cells[i].second, T_STRAIGHT, 0};
        if (same(in, out)) {
            t.type = i == 0 ? T_FINISH : T_STRAIGHT;
            t.rot = fabsf(in.x) > 0.5f ? 90.f : 0.f;  // the model runs along Z
            Vector2 a = c - in * (TILE / 2), b = c + out * (TILE / 2);
            for (int k = 0; k < PER; k++) pts.push_back(a + (b - a) * (k / (float)PER));
            longestStraight = std::max(longestStraight, ++run);
        } else {
            run = 0;
            corners++;
            // two corners in a row turning the same way make a hairpin
            Vector2 in2 = dirOf(moves[(i + n - 2) % n]);
            if (!same(in2, in) && cross(in2, in) * cross(in, out) > 0) hairpins++;
            // the corner model opens to +Z and -X; find the rotation that opens it to (back, out)
            t.type = T_CORNER;
            Vector2 back = in * -1.f;
            for (int k = 0; k < 4; k++) {
                Vector2 o1 = rotY(V(0, 1), k * 90.f), o2 = rotY(V(-1, 0), k * 90.f);
                if ((same(o1, back) && same(o2, out)) || (same(o1, out) && same(o2, back))) { t.rot = k * 90.f; break; }
            }
            Vector2 pivot = c - in * (TILE / 2) + out * (TILE / 2);
            Vector2 a = c - in * (TILE / 2), b = c + out * (TILE / 2);
            float a0 = atan2f(a.y - pivot.y, a.x - pivot.x), a1 = atan2f(b.y - pivot.y, b.x - pivot.x);
            float da = wrapAngle(a1 - a0);
            for (int k = 0; k < PER; k++) {
                float ang = a0 + da * (k / (float)PER);
                pts.push_back(pivot + V(cosf(ang), sinf(ang)) * (TILE / 2));
            }
        }
        tiles.push_back(t);
    }
    // put s = 0 under the finish arch (the middle of tile 0)
    std::rotate(pts.begin(), pts.begin() + PER / 2, pts.end());

    const int m = (int)pts.size();
    sAt.assign(m, 0); tan.assign(m, V(0, 1)); curv.assign(m, 0);
    for (int i = 1; i < m; i++) sAt[i] = sAt[i - 1] + dist(pts[i - 1], pts[i]);
    length = sAt[m - 1] + dist(pts[m - 1], pts[0]);
    for (int i = 0; i < m; i++) tan[i] = norm(pts[(i + 1) % m] - pts[(i + m - 1) % m]);
    for (int i = 0; i < m; i++) {
        Vector2 a = tan[(i + m - 1) % m], b = tan[(i + 1) % m];
        float ds = dist(pts[(i + m - 1) % m], pts[(i + 1) % m]);
        curv[i] = fabsf(wrapAngle(yawOf(b) - yawOf(a))) / std::max(ds, 0.01f);
    }

    minX = minZ = 1e9f; maxX = maxZ = -1e9f;
    for (auto &t : tiles) {
        minX = std::min(minX, t.cx * TILE - TILE / 2); maxX = std::max(maxX, t.cx * TILE + TILE / 2);
        minZ = std::min(minZ, t.cz * TILE - TILE / 2); maxZ = std::max(maxZ, t.cz * TILE + TILE / 2);
    }

    // scenery on every free cell around the circuit
    std::mt19937 r(decoSeed);
    int x0 = (int)floorf(minX / TILE + 0.5f) - 2, x1 = (int)floorf(maxX / TILE + 0.5f) + 2;
    int z0 = (int)floorf(minZ / TILE + 0.5f) - 2, z1 = (int)floorf(maxZ / TILE + 0.5f) + 2;
    for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++) {
            bool used = false;
            for (auto &c : cells) used |= c.first == x && c.second == z;
            if (used) continue;
            freeCells.push_back({x, z});
            int roll = (int)(r() % 100);
            int kind = roll < 62 ? D_FOREST : roll < 78 ? D_TENTS : D_EMPTY;
            decos.push_back({x, z, kind, (float)(r() % 4) * 90.f});
        }

    racingLine();

    // street lamps every couple of tiles, alternating sides, never on another stretch of road
    float step = TILE * 1.6f;
    int side = 1;
    for (float s = 6; s < length - 6; s += step, side = -side) {
        Vector2 c = pointAt(s), t = tangentAt(s), rr = rightOfDir(t);
        for (int tries = 0; tries < 2; tries++, side = -side) {
            Vector2 p = c + rr * (side * (WALL + 1.7f));
            TrackPos tp = project(p, -1);
            if (fabsf(tp.lat) < WALL + 1.2f) continue;
            lamps.push_back({p, rr * (float)-side});
            break;
        }
    }
    return true;
}

// Minimum-curvature line: smooth the path with a fourth-order filter while the barriers hold it in.
void Track::racingLine() {
    const int m = (int)pts.size();
    rl.assign(m, 0.f);
    rlCurv.assign(m, 0.f);
    const float lim = WALL - 1.55f;
    std::vector<Vector2> P(m), nrm(m);
    for (int i = 0; i < m; i++) nrm[i] = rightOfDir(tan[i]);
    std::vector<float> next(m);
    for (int it = 0; it < 900; it++) {
        for (int i = 0; i < m; i++) P[i] = pts[i] + nrm[i] * rl[i];
        for (int i = 0; i < m; i++) {
            Vector2 a = P[(i + m - 2) % m], b = P[(i + m - 1) % m], c = P[(i + 1) % m], d = P[(i + 2) % m];
            Vector2 q = (b * 4.f + c * 4.f - a - d) / 6.f;
            next[i] = clampf(rl[i] + dot(q - P[i], nrm[i]) * 0.6f, -lim, lim);
        }
        rl.swap(next);
    }
    for (int i = 0; i < m; i++) P[i] = pts[i] + nrm[i] * rl[i];
    for (int i = 0; i < m; i++) {
        Vector2 a = P[(i + m - 1) % m], b = P[i], c = P[(i + 1) % m];
        // curvature through three points: 2 sin(angle) / chord
        float ab = dist(a, b), bc = dist(b, c), ac = dist(a, c);
        float area = fabsf(cross(b - a, c - a));
        rlCurv[i] = (ab > 1e-4f && bc > 1e-4f && ac > 1e-4f) ? 2 * area / (ab * bc * ac) : 0;
    }
    // light smoothing so the speed plan doesn't flicker sample to sample
    std::vector<float> k = rlCurv;
    for (int i = 0; i < m; i++) rlCurv[i] = (k[(i + m - 1) % m] + 2 * k[i] + k[(i + 1) % m]) / 4;
}

int Track::indexAt(float s) const {
    s = wrapS(s);
    int i = (int)(std::upper_bound(sAt.begin(), sAt.end(), s) - sAt.begin()) - 1;
    return std::max(0, i);
}

Vector2 Track::pointAt(float s) const {
    s = wrapS(s);
    int i = indexAt(s), j = (i + 1) % (int)pts.size();
    float segLen = (j == 0 ? length : sAt[j]) - sAt[i];
    float t = segLen > 0 ? (s - sAt[i]) / segLen : 0;
    return pts[i] + (pts[j] - pts[i]) * t;
}

Vector2 Track::tangentAt(float s) const {
    s = wrapS(s);
    int i = indexAt(s), j = (i + 1) % (int)pts.size();
    float segLen = (j == 0 ? length : sAt[j]) - sAt[i];
    float t = segLen > 0 ? (s - sAt[i]) / segLen : 0;
    return norm(tan[i] * (1 - t) + tan[j] * t);
}

float Track::curvatureAt(float s) const { return curv[indexAt(s)]; }

float Track::lineAt(float s) const {
    s = wrapS(s);
    int i = indexAt(s), j = (i + 1) % (int)pts.size();
    float segLen = (j == 0 ? length : sAt[j]) - sAt[i];
    float t = segLen > 0 ? (s - sAt[i]) / segLen : 0;
    return rl[i] * (1 - t) + rl[j] * t;
}

float Track::lineCurvAt(float s) const { return rlCurv[indexAt(s)]; }

float Track::deltaS(float a, float b) const {
    float d = fmodf(b - a, length);
    if (d > length / 2) d -= length;
    if (d < -length / 2) d += length;
    return d;
}

bool Track::onRoad(Vector2 p, float margin) const { return fabsf(project(p, -1).lat) < WALL + margin; }

TrackPos Track::project(Vector2 p, int hint) const {
    const int m = (int)pts.size();
    int lo = 0, hi = m;
    if (hint >= 0) { lo = hint - 24; hi = hint + 24; }
    TrackPos best;
    float bd = 1e18f;
    for (int k = lo; k < hi; k++) {
        int i = ((k % m) + m) % m, j = (i + 1) % m;
        Vector2 a = pts[i], b = pts[j], ab = b - a;
        float l2 = dot(ab, ab);
        float t = l2 > 0 ? clampf(dot(p - a, ab) / l2, 0, 1) : 0;
        Vector2 c = a + ab * t;
        float d = dot(p - c, p - c);
        if (d < bd) {
            bd = d;
            best.i = i;
            best.c = c;
            best.t = norm(ab);
            float segLen = (j == 0 ? length : sAt[j]) - sAt[i];
            best.s = sAt[i] + segLen * t;
        }
    }
    best.lat = cross(best.t, p - best.c);  // + is the right-hand side of travel (see rightOfDir)
    return best;
}
