#include "track.hpp"

// Starts on the finish straight heading north. A U-turn complex, a long back straight, then a
// tight S-bend before the run back to the line.
const char *TRACK_MOVES = "NNEESSEENNEEESSSSSSWWWNWWSWWNNNN";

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

bool Track::build(const std::string &moves, int sx, int sz, unsigned decoSeed) {
    tiles.clear(); decos.clear(); pts.clear();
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
    for (int i = 0; i < n; i++) {
        Vector2 in = dirOf(moves[(i + n - 1) % n]), out = dirOf(moves[i]);
        Vector2 c = V(cells[i].first * TILE, cells[i].second * TILE);
        Tile t{cells[i].first, cells[i].second, T_STRAIGHT, 0};
        if (same(in, out)) {
            t.type = i == 0 ? T_FINISH : T_STRAIGHT;
            t.rot = fabsf(in.x) > 0.5f ? 90.f : 0.f;  // the model runs along Z
            Vector2 a = c - in * (TILE / 2), b = c + out * (TILE / 2);
            for (int k = 0; k < PER; k++) pts.push_back(a + (b - a) * (k / (float)PER));
        } else {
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
            int roll = (int)(r() % 100);
            int kind = roll < 62 ? D_FOREST : roll < 78 ? D_TENTS : D_EMPTY;
            decos.push_back({x, z, kind, (float)(r() % 4) * 90.f});
        }
    return true;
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

float Track::deltaS(float a, float b) const {
    float d = fmodf(b - a, length);
    if (d > length / 2) d -= length;
    if (d < -length / 2) d += length;
    return d;
}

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
