#include "meshgen.hpp"

#include "car.hpp"

#include <array>

// ------------------------------------------------------------------ primitives
void MeshBuf::tri(Vector3 a, Vector3 b, Vector3 d, Color col, Vector3 want) {
    Vector3 nn = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(d, a));
    float l = Vector3Length(nn);
    if (l < 1e-9f) return;  // degenerate
    nn = Vector3Scale(nn, 1 / l);
    if (Vector3DotProduct(nn, want) < 0) { std::swap(b, d); nn = Vector3Negate(nn); }
    p.push_back(a); p.push_back(b); p.push_back(d);
    for (int i = 0; i < 3; i++) { n.push_back(nn); c.push_back(col); }
}

void MeshBuf::quad(Vector3 a, Vector3 b, Vector3 d, Vector3 e, Color col, Vector3 want) {
    tri(a, b, d, col, want);
    tri(a, d, e, col, want);
}

static Matrix rotOf(float yaw, float pitch, float roll) {
    return MatrixMultiply(MatrixMultiply(MatrixRotateZ(roll), MatrixRotateX(pitch)), MatrixRotateY(yaw));
}

void MeshBuf::box(Vector3 ctr, Vector3 h, Color col, float yaw, float pitch, float roll) {
    Matrix R = rotOf(yaw, pitch, roll);
    auto P = [&](float x, float y, float z) { return Vector3Add(ctr, Vector3Transform({x, y, z}, R)); };
    auto N = [&](float x, float y, float z) { return Vector3Transform({x, y, z}, R); };
    // +x, -x
    for (int s = -1; s <= 1; s += 2) {
        float x = s * h.x;
        quad(P(x, -h.y, -h.z), P(x, h.y, -h.z), P(x, h.y, h.z), P(x, -h.y, h.z), col, N((float)s, 0, 0));
        float y = s * h.y;
        quad(P(-h.x, y, -h.z), P(h.x, y, -h.z), P(h.x, y, h.z), P(-h.x, y, h.z), col, N(0, (float)s, 0));
        float z = s * h.z;
        quad(P(-h.x, -h.y, z), P(h.x, -h.y, z), P(h.x, h.y, z), P(-h.x, h.y, z), col, N(0, 0, (float)s));
    }
}

void MeshBuf::cylinder(Vector3 ctr, Vector3 axis, float r, float halfLen, int segs, Color side, Color cap, float r2, bool caps) {
    if (r2 < 0) r2 = r;
    axis = Vector3Normalize(axis);
    Vector3 ref = fabsf(axis.y) < 0.9f ? Vector3{0, 1, 0} : Vector3{1, 0, 0};
    Vector3 u = Vector3Normalize(Vector3CrossProduct(axis, ref));
    Vector3 v = Vector3CrossProduct(axis, u);
    Vector3 c0 = Vector3Subtract(ctr, Vector3Scale(axis, halfLen)), c1 = Vector3Add(ctr, Vector3Scale(axis, halfLen));
    auto ring = [&](Vector3 c, float rr, float a) {
        return Vector3Add(c, Vector3Add(Vector3Scale(u, cosf(a) * rr), Vector3Scale(v, sinf(a) * rr)));
    };
    for (int i = 0; i < segs; i++) {
        float a0 = 2 * PI * i / segs, a1 = 2 * PI * (i + 1) / segs, am = (a0 + a1) / 2;
        Vector3 radial = Vector3Add(Vector3Scale(u, cosf(am)), Vector3Scale(v, sinf(am)));
        Vector3 want = Vector3Add(radial, Vector3Scale(axis, (r - r2) / std::max(0.01f, 2 * halfLen)));
        if (r2 > 0.0005f)
            quad(ring(c0, r, a0), ring(c0, r, a1), ring(c1, r2, a1), ring(c1, r2, a0), side, want);
        else
            tri(ring(c0, r, a0), ring(c0, r, a1), c1, side, want);
        if (caps) {
            tri(c0, ring(c0, r, a0), ring(c0, r, a1), cap, Vector3Negate(axis));
            if (r2 > 0.0005f) tri(c1, ring(c1, r2, a0), ring(c1, r2, a1), cap, axis);
        }
    }
}

void MeshBuf::append(const MeshBuf &o, Matrix m, Color tint) {
    Vector3 o0 = Vector3Transform({0, 0, 0}, m);
    for (size_t i = 0; i < o.p.size(); i++) {
        p.push_back(Vector3Transform(o.p[i], m));
        n.push_back(Vector3Normalize(Vector3Subtract(Vector3Transform(o.n[i], m), o0)));
        Color k = o.c[i];
        c.push_back({(unsigned char)(k.r * tint.r / 255), (unsigned char)(k.g * tint.g / 255), (unsigned char)(k.b * tint.b / 255), k.a});
    }
}

Mesh MeshBuf::upload() const {
    Mesh m{};
    int vc = (int)p.size();
    if (vc == 0) return m;
    m.vertexCount = vc;
    m.triangleCount = vc / 3;
    m.vertices = (float *)RL_MALLOC(sizeof(float) * 3 * vc);
    m.normals = (float *)RL_MALLOC(sizeof(float) * 3 * vc);
    m.texcoords = (float *)RL_CALLOC(2 * vc, sizeof(float));  // all at the white texel of the default texture
    m.colors = (unsigned char *)RL_MALLOC(4 * vc);
    for (int i = 0; i < vc; i++) {
        m.vertices[i * 3] = p[i].x; m.vertices[i * 3 + 1] = p[i].y; m.vertices[i * 3 + 2] = p[i].z;
        m.normals[i * 3] = n[i].x; m.normals[i * 3 + 1] = n[i].y; m.normals[i * 3 + 2] = n[i].z;
        m.colors[i * 4] = c[i].r; m.colors[i * 4 + 1] = c[i].g; m.colors[i * 4 + 2] = c[i].b; m.colors[i * 4 + 3] = c[i].a;
    }
    UploadMesh(&m, false);
    return m;
}

// ------------------------------------------------------------------ polygon helpers (2D: x = z, y = y)
static float area2(Vector2 a, Vector2 b, Vector2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

static float signedArea(const std::vector<Vector2> &P) {
    float s = 0;
    for (size_t i = 0; i < P.size(); i++) s += cross(P[i], P[(i + 1) % P.size()]);
    return s / 2;
}

// ear clipping for a simple counter-clockwise polygon
static std::vector<int> triangulate(const std::vector<Vector2> &P) {
    std::vector<int> idx(P.size()), out;
    for (size_t i = 0; i < P.size(); i++) idx[i] = (int)i;
    auto strictlyInside = [](Vector2 q, Vector2 a, Vector2 b, Vector2 c) {
        return area2(a, b, q) > 1e-7f && area2(b, c, q) > 1e-7f && area2(c, a, q) > 1e-7f;
    };
    int guard = 0;
    while (idx.size() > 3 && guard++ < 20000) {
        bool clipped = false;
        int m = (int)idx.size();
        for (int i = 0; i < m && !clipped; i++) {
            int ia = idx[(i + m - 1) % m], ib = idx[i], ic = idx[(i + 1) % m];
            Vector2 a = P[ia], b = P[ib], c = P[ic];
            if (area2(a, b, c) <= 1e-7f) continue;  // reflex or flat
            bool ear = true;
            for (int j : idx) {
                if (j == ia || j == ib || j == ic) continue;
                if (strictlyInside(P[j], a, b, c)) { ear = false; break; }
            }
            if (!ear) continue;
            out.push_back(ia); out.push_back(ib); out.push_back(ic);
            idx.erase(idx.begin() + i);
            clipped = true;
        }
        if (!clipped) {  // only flat vertices left to remove: drop one, it adds no area
            bool dropped = false;
            for (int i = 0; i < m && !dropped; i++) {
                Vector2 a = P[idx[(i + m - 1) % m]], b = P[idx[i]], c = P[idx[(i + 1) % m]];
                if (fabsf(area2(a, b, c)) <= 1e-6f) { idx.erase(idx.begin() + i); dropped = true; }
            }
            if (!dropped) break;
        }
    }
    if (idx.size() == 3) { out.push_back(idx[0]); out.push_back(idx[1]); out.push_back(idx[2]); }
    return out;
}

// move every vertex of a counter-clockwise polygon inward by d (mitred)
static std::vector<Vector2> inset(const std::vector<Vector2> &P, float d) {
    size_t n = P.size();
    std::vector<Vector2> out(n);
    for (size_t i = 0; i < n; i++) {
        Vector2 a = P[(i + n - 1) % n], b = P[i], c = P[(i + 1) % n];
        Vector2 e1 = norm(b - a), e2 = norm(c - b);
        Vector2 n1 = {-e1.y, e1.x}, n2 = {-e2.y, e2.x};  // left = inside for a CCW polygon
        float k = 1 + dot(n1, n2);
        Vector2 off = k > 0.05f ? (n1 + n2) / k : n1;
        if (len(off) > 2.5f) off = norm(off) * 2.5f;
        out[i] = b + off * d;
    }
    return out;
}

// ------------------------------------------------------------------ car parts
enum EdgeKind { EK_BODY, EK_ARCH, EK_UNDER };
static const Color BODY_WHITE = {255, 255, 255, 255};
static const Color ARCH_DARK = {38, 38, 42, 255};
static const Color UNDER_DARK = {58, 58, 64, 255};

struct Cab { float z, w, wt, y0, y1; bool topGlass, sideGlass; };

struct Build {
    ProcCar pc;
    MeshBuf &P = pc.paint;
    MeshBuf &D = pc.detail;
    std::vector<std::pair<float, float>> arches;  // (z centre, radius)

    void sym(const std::function<void(float)> &f) { f(1); f(-1); }

    void wheels(float R, float W, float x, float zf, float zr, Color rim) {
        ModelGeom &g = pc.g;
        g.wheelR = R; g.wheelX = x; g.wheelZf = zf; g.wheelZr = zr;
        MeshBuf &m = pc.wheel;
        m.cylinder({0, 0, 0}, {1, 0, 0}, R, W / 2, 12, MG_TYRE, MG_TYRE);
        Color rimDark = mixC(rim, BLACK, 0.45f);
        m.cylinder({0, 0, 0}, {1, 0, 0}, R * 0.66f, W / 2 + 0.006f, 12, rimDark, rimDark);
        m.cylinder({0, 0, 0}, {1, 0, 0}, R * 0.17f, W / 2 + 0.02f, 8, rim, rim);
        for (int k = 0; k < 5; k++) {
            float a = k * 2 * PI / 5;
            for (int s = -1; s <= 1; s += 2)
                m.box({s * (W / 2 + 0.01f), sinf(a) * R * 0.38f, cosf(a) * R * 0.38f}, {0.008f, 0.032f, R * 0.25f}, rim, 0, -a);
        }
        arches = {{zr, R + 0.05f}, {zf, R + 0.05f}};
    }

    // Side profile extruded across the car with bevelled edges. top runs front to rear.
    void body(float zRear, float zFront, float yRearBot, float yFrontBot, float y0, const std::vector<Vector2> &top, float w,
              float cx = 0, bool cutArches = true, float bev = 0.06f, float archY = -1) {
        float yc = archY >= 0 ? archY : pc.g.wheelR;
        std::vector<Vector2> pts;
        std::vector<char> kind;
        auto add = [&](float z, float y, char k) {
            if (!pts.empty() && dist(pts.back(), V(z, y)) < 1e-4f) { kind.back() = k; return; }
            pts.push_back(V(z, y)); kind.push_back(k);
        };
        add(zRear, yRearBot, EK_BODY);
        add(zRear + 0.07f, y0, EK_UNDER);
        if (cutArches) {
            auto ar = arches;
            std::sort(ar.begin(), ar.end());
            for (auto &a : ar) {
                float zc = a.first, ra = a.second;
                add(zc - ra, y0, EK_ARCH);
                add(zc - ra, yc, EK_ARCH);
                for (int k = 1; k < 8; k++) {
                    float t = PI - PI * k / 8;
                    add(zc + ra * cosf(t), yc + ra * sinf(t), EK_ARCH);
                }
                add(zc + ra, yc, EK_ARCH);
                add(zc + ra, y0, EK_UNDER);
            }
        }
        add(zFront - 0.07f, y0, EK_BODY);
        add(zFront, yFrontBot, EK_BODY);
        for (auto &q : top) add(q.x, q.y, EK_BODY);
        if (signedArea(pts) < 0) printf("meshgen: profile is clockwise\n");

        std::vector<Vector2> in = inset(pts, bev);
        std::vector<int> tris = triangulate(in);
        auto V3z = [](Vector2 q, float x) { return Vector3{x, q.y, q.x}; };
        float xo = w, xi = w - bev;
        for (int s = -1; s <= 1; s += 2) {  // flat sides
            for (size_t t = 0; t + 2 < tris.size(); t += 3)
                P.tri(V3z(in[tris[t]], cx + s * xo), V3z(in[tris[t + 1]], cx + s * xo), V3z(in[tris[t + 2]], cx + s * xo), BODY_WHITE,
                      {(float)s, 0, 0});
        }
        size_t n = pts.size();
        for (size_t i = 0; i < n; i++) {
            size_t j = (i + 1) % n;
            Vector2 e = pts[j] - pts[i];
            Vector2 o = norm(V(e.y, -e.x));  // outward for a CCW polygon
            Color col = kind[i] == EK_ARCH ? ARCH_DARK : kind[i] == EK_UNDER ? UNDER_DARK : BODY_WHITE;
            Vector3 out = {0, o.y, o.x};
            P.quad(V3z(pts[i], cx - xi), V3z(pts[j], cx - xi), V3z(pts[j], cx + xi), V3z(pts[i], cx + xi), col, out);
            for (int s = -1; s <= 1; s += 2)  // bevel strips
                P.quad(V3z(pts[i], cx + s * xi), V3z(pts[j], cx + s * xi), V3z(in[j], cx + s * xo), V3z(in[i], cx + s * xo), col,
                       {(float)s, o.y, o.x});
        }
        pc.g.halfLen = std::max(pc.g.halfLen, std::max(fabsf(zRear), fabsf(zFront)));
        pc.g.halfWid = std::max(pc.g.halfWid, fabsf(cx) + w);
        for (auto &q : top) pc.g.height = std::max(pc.g.height, q.y);
    }

    // The greenhouse: a loft through stations (front to rear) with tumblehome. Sides and top of
    // each segment are glass or paint; the corner chamfers are always paint (the pillars).
    void cab(const std::vector<Cab> &st, Color glass = MG_GLASS) {
        auto ring = [](const Cab &s) {
            float ct = std::min(0.06f, (s.y1 - s.y0) * 0.35f);
            return std::array<Vector3, 6>{Vector3{s.w, s.y0, s.z},          Vector3{s.wt, s.y1 - ct, s.z},
                                          Vector3{s.wt - ct, s.y1, s.z},    Vector3{-(s.wt - ct), s.y1, s.z},
                                          Vector3{-s.wt, s.y1 - ct, s.z}, Vector3{-s.w, s.y0, s.z}};
        };
        for (size_t i = 0; i + 1 < st.size(); i++) {
            auto a = ring(st[i]), b = ring(st[i + 1]);
            Vector3 axis = {0, (st[i].y0 + st[i].y1 + st[i + 1].y0 + st[i + 1].y1) / 4, (st[i].z + st[i + 1].z) / 2};
            for (int e = 0; e < 5; e++) {
                Vector3 q0 = a[e], q1 = a[e + 1], q2 = b[e + 1], q3 = b[e];
                Vector3 mid = Vector3Scale(Vector3Add(Vector3Add(q0, q1), Vector3Add(q2, q3)), 0.25f);
                Vector3 want = Vector3Subtract(mid, axis);
                want.z *= 0.2f;  // the side and top faces point mostly sideways or up
                bool glassFace = (e == 0 || e == 4) ? st[i].sideGlass : (e == 2 ? st[i].topGlass : false);
                if (glassFace) D.quad(q0, q1, q2, q3, glass, want);
                else P.quad(q0, q1, q2, q3, BODY_WHITE, want);
            }
            pc.g.height = std::max(pc.g.height, std::max(st[i].y1, st[i + 1].y1));
        }
        for (int end = 0; end < 2; end++) {  // small end caps, hidden in the body mostly
            const Cab &s = end == 0 ? st.front() : st.back();
            auto r = ring(s);
            Vector3 ctr = {0, (s.y0 + s.y1) / 2, s.z};
            float dir = (end == 0) == (st.front().z > st.back().z) ? 1.f : -1.f;
            for (int e = 0; e < 6; e++) D.tri(ctr, r[e], r[(e + 1) % 6], glass, {0, 0, dir});
        }
    }

    void lightsAt(float headZ, float headX, float headY, float tailZ, float tailX, float tailY) {
        ModelGeom &g = pc.g;
        g.headZ = headZ; g.headX = headX; g.headY = headY;
        g.tailZ = tailZ; g.tailX = tailX; g.tailY = tailY;
    }
    void mirrors(float z, float x, float y) {
        sym([&](float s) {
            P.box({s * x, y, z}, {0.07f, 0.04f, 0.045f}, BODY_WHITE);
            D.box({s * (x - 0.07f), y - 0.02f, z + 0.03f}, {0.03f, 0.015f, 0.02f}, MG_TRIM);
        });
    }
    void plate(float z, float y) { D.box({0, y, z}, {0.16f, 0.05f, 0.01f}, MG_PLATE); }
    void exhaust(float x, float y, float z, float r = 0.055f) { D.cylinder({x, y, z}, {0, 0, 1}, r, 0.05f, 8, MG_CHROME, MG_TRIM); }
    void wing(float z, float y, float halfW, float depth, float standX, float standH, bool paintWing, bool endplates) {
        MeshBuf &W = paintWing ? P : D;
        Color c = paintWing ? BODY_WHITE : MG_TRIM;
        W.box({0, y, z}, {halfW, 0.022f, depth}, c, 0, -0.08f);
        sym([&](float s) {
            D.box({s * standX, y - standH / 2, z + 0.02f}, {0.025f, standH / 2, 0.045f}, MG_TRIM);
            if (endplates) W.box({s * halfW, y - 0.03f, z}, {0.012f, 0.07f, depth + 0.02f}, c);
        });
    }
};

// ------------------------------------------------------------------ the designs
static ProcCar design(int model) {
    Build b;
    b.pc.g = ModelGeom();
    b.pc.g.halfLen = 0; b.pc.g.halfWid = 0; b.pc.g.height = 0;
    auto &P = b.P;
    auto &D = b.D;
    const Color HEAD = MG_HEAD, TAIL = MG_TAIL, TRIM = MG_TRIM;

    auto sedan = [&](bool police) {  // the civilian four-door, also the base of the taxi and the cop car
        b.wheels(0.30f, 0.24f, 0.64f, 0.95f, -0.95f, police ? Color{40, 40, 44, 255} : Color{176, 178, 184, 255});
        b.body(-1.50f, 1.50f, 0.36f, 0.34f, 0.26f, {{1.50f, 0.56f}, {1.44f, 0.64f}, {0.62f, 0.75f}, {-0.86f, 0.80f}, {-1.42f, 0.80f}, {-1.50f, 0.72f}}, 0.76f);
        b.cab({{0.62f, 0.66f, 0.60f, 0.70f, 0.78f, true, true},
               {0.22f, 0.65f, 0.55f, 0.70f, 1.17f, false, true},
               {-0.46f, 0.65f, 0.55f, 0.72f, 1.16f, true, true},
               {-0.88f, 0.66f, 0.60f, 0.76f, 0.84f, false, false}});
        b.sym([&](float s) {
            P.box({s * 0.605f, 0.95f, -0.12f}, {0.03f, 0.21f, 0.045f}, BODY_WHITE, 0, 0, -s * 0.12f);  // B pillar
            D.box({s * 0.54f, 0.60f, 1.49f}, {0.16f, 0.045f, 0.03f}, HEAD);
            D.box({s * 0.54f, 0.68f, -1.505f}, {0.15f, 0.05f, 0.012f}, TAIL);
        });
        D.box({0, 0.46f, 1.505f}, {0.34f, 0.06f, 0.012f}, TRIM);  // grille
        D.box({0, 0.38f, -1.505f}, {0.74f, 0.05f, 0.015f}, TRIM);
        b.mirrors(0.44f, 0.72f, 0.82f);
        b.plate(-1.515f, 0.50f);
        b.exhaust(0.45f, 0.30f, -1.50f, 0.045f);
        b.lightsAt(1.50f, 0.54f, 0.60f, -1.52f, 0.54f, 0.68f);
        if (police) {
            b.sym([&](float s) {
                D.box({s * 0.765f, 0.52f, -0.02f}, {0.012f, 0.18f, 0.50f}, {236, 238, 242, 255});  // white doors
            });
            D.box({0, 0.40f, 1.56f}, {0.42f, 0.09f, 0.035f}, TRIM);  // push bar
            D.box({0, 1.20f, -0.10f}, {0.40f, 0.035f, 0.09f}, TRIM);  // light bar base (lamps drawn live)
        }
    };

    switch (model) {
        case M_KAZE: {  // 90s twin-turbo four-wheel-drive coupe: boxy, long bonnet, big flat wing, quad round tails
            b.wheels(0.31f, 0.26f, 0.66f, 0.96f, -0.96f, {92, 94, 106, 255});
            b.body(-1.50f, 1.52f, 0.34f, 0.32f, 0.25f, {{1.52f, 0.56f}, {1.46f, 0.64f}, {1.20f, 0.72f}, {0.60f, 0.77f}, {-0.80f, 0.80f}, {-1.40f, 0.80f}, {-1.50f, 0.72f}}, 0.78f);
            b.cab({{0.62f, 0.68f, 0.64f, 0.70f, 0.78f, true, true},
                   {0.12f, 0.66f, 0.56f, 0.70f, 1.14f, false, true},
                   {-0.48f, 0.66f, 0.56f, 0.72f, 1.14f, true, true},
                   {-0.84f, 0.68f, 0.62f, 0.76f, 0.84f, false, false}});
            b.sym([&](float s) {
                D.box({s * 0.56f, 0.59f, 1.49f}, {0.17f, 0.04f, 0.035f}, HEAD, s * 0.1f);
                D.cylinder({s * 0.30f, 0.66f, -1.505f}, {0, 0, 1}, 0.075f, 0.012f, 10, TAIL, TAIL);
                D.cylinder({s * 0.56f, 0.66f, -1.505f}, {0, 0, 1}, 0.075f, 0.012f, 10, TAIL, TAIL);
                D.box({s * 0.785f, 0.30f, 0}, {0.02f, 0.04f, 0.56f}, TRIM);  // side skirts
            });
            D.box({0, 0.47f, 1.525f}, {0.40f, 0.07f, 0.012f}, TRIM);
            D.box({0, 0.29f, 1.50f}, {0.70f, 0.025f, 0.06f}, TRIM);  // lip
            D.box({0, 0.38f, -1.51f}, {0.72f, 0.05f, 0.015f}, TRIM);
            b.wing(-1.32f, 1.02f, 0.72f, 0.14f, 0.50f, 0.22f, true, true);
            b.mirrors(0.42f, 0.74f, 0.84f);
            b.plate(-1.52f, 0.50f);
            b.exhaust(0.46f, 0.30f, -1.51f, 0.065f);
            b.lightsAt(1.52f, 0.56f, 0.59f, -1.52f, 0.43f, 0.66f);
            b.pc.paintCol = {40, 92, 210, 255};
            break;
        }
        case M_TAIYO: {  // long-nose turbo grand tourer with a hoop wing
            b.wheels(0.31f, 0.26f, 0.66f, 0.98f, -0.94f, {205, 206, 214, 255});
            b.body(-1.50f, 1.55f, 0.36f, 0.34f, 0.26f, {{1.55f, 0.50f}, {1.48f, 0.60f}, {1.25f, 0.68f}, {0.98f, 0.76f}, {0.62f, 0.74f}, {-0.85f, 0.80f}, {-1.38f, 0.82f}, {-1.50f, 0.74f}}, 0.78f);
            b.cab({{0.58f, 0.66f, 0.60f, 0.70f, 0.76f, true, true},
                   {0.05f, 0.64f, 0.50f, 0.70f, 1.11f, false, true},
                   {-0.42f, 0.64f, 0.50f, 0.72f, 1.09f, true, true},
                   {-0.88f, 0.68f, 0.60f, 0.76f, 0.84f, false, false}});
            b.sym([&](float s) {
                D.box({s * 0.52f, 0.61f, 1.47f}, {0.21f, 0.035f, 0.06f}, HEAD, s * 0.28f);
                D.cylinder({s * 0.32f, 0.70f, -1.505f}, {0, 0, 1}, 0.08f, 0.012f, 10, TAIL, TAIL);
                D.cylinder({s * 0.56f, 0.70f, -1.505f}, {0, 0, 1}, 0.08f, 0.012f, 10, TAIL, TAIL);
                P.box({s * 0.66f, 0.95f, -1.28f}, {0.035f, 0.13f, 0.05f}, BODY_WHITE);  // hoop wing posts
            });
            P.box({0, 1.08f, -1.28f}, {0.70f, 0.025f, 0.11f}, BODY_WHITE, 0, -0.06f);
            D.box({0, 0.42f, 1.555f}, {0.40f, 0.07f, 0.012f}, TRIM);
            D.box({0, 0.39f, -1.51f}, {0.70f, 0.05f, 0.015f}, TRIM);
            b.mirrors(0.40f, 0.73f, 0.82f);
            b.plate(-1.52f, 0.52f);
            b.exhaust(-0.46f, 0.30f, -1.51f, 0.06f);
            b.lightsAt(1.55f, 0.52f, 0.61f, -1.52f, 0.44f, 0.70f);
            b.pc.paintCol = {245, 128, 30, 255};
            break;
        }
        case M_KITSUNE: {  // low rotary sports car with pop-up lights (up) and round tails
            b.wheels(0.30f, 0.26f, 0.65f, 0.92f, -0.92f, {214, 214, 220, 255});
            b.body(-1.44f, 1.48f, 0.34f, 0.33f, 0.25f, {{1.48f, 0.46f}, {1.40f, 0.56f}, {1.15f, 0.66f}, {0.92f, 0.73f}, {0.60f, 0.70f}, {-0.80f, 0.74f}, {-1.20f, 0.76f}, {-1.36f, 0.74f}, {-1.44f, 0.66f}}, 0.77f);
            b.cab({{0.56f, 0.64f, 0.58f, 0.66f, 0.72f, true, true},
                   {0.02f, 0.62f, 0.48f, 0.66f, 1.04f, false, true},
                   {-0.40f, 0.62f, 0.48f, 0.68f, 1.02f, true, true},
                   {-0.86f, 0.66f, 0.58f, 0.72f, 0.78f, false, false}});
            b.sym([&](float s) {
                P.box({s * 0.50f, 0.80f, 1.12f}, {0.14f, 0.07f, 0.07f}, BODY_WHITE);   // pop-ups, raised
                D.box({s * 0.50f, 0.80f, 1.195f}, {0.12f, 0.05f, 0.01f}, HEAD);
                D.cylinder({s * 0.50f, 0.62f, -1.445f}, {0, 0, 1}, 0.09f, 0.012f, 10, TAIL, TAIL);
                D.cylinder({s * 0.28f, 0.62f, -1.445f}, {0, 0, 1}, 0.07f, 0.012f, 10, TAIL, TAIL);
                P.box({s * 0.60f, 0.83f, -1.30f}, {0.03f, 0.06f, 0.04f}, BODY_WHITE);
            });
            P.box({0, 0.90f, -1.30f}, {0.64f, 0.02f, 0.08f}, BODY_WHITE, 0, -0.1f);
            D.box({0, 0.38f, 1.485f}, {0.42f, 0.06f, 0.012f}, TRIM);
            D.box({0, 0.38f, -1.45f}, {0.70f, 0.05f, 0.015f}, TRIM);
            b.mirrors(0.38f, 0.72f, 0.78f);
            b.plate(-1.455f, 0.46f);
            b.exhaust(0.40f, 0.30f, -1.45f, 0.05f);
            b.exhaust(0.52f, 0.30f, -1.45f, 0.05f);
            b.lightsAt(1.20f, 0.50f, 0.80f, -1.46f, 0.40f, 0.62f);
            b.pc.paintCol = {222, 36, 44, 255};
            break;
        }
        case M_HACHI: {  // boxy 80s three-door with pop-ups and a two-tone (black lower) body
            b.wheels(0.29f, 0.24f, 0.62f, 0.90f, -0.90f, {205, 205, 210, 255});
            b.body(-1.40f, 1.40f, 0.34f, 0.34f, 0.25f, {{1.40f, 0.62f}, {1.32f, 0.70f}, {0.55f, 0.76f}, {-1.10f, 0.80f}, {-1.30f, 0.80f}, {-1.40f, 0.74f}}, 0.74f);
            b.cab({{0.55f, 0.66f, 0.60f, 0.72f, 0.80f, true, true},
                   {0.18f, 0.66f, 0.58f, 0.72f, 1.17f, false, true},
                   {-0.52f, 0.66f, 0.58f, 0.74f, 1.17f, true, true},
                   {-1.16f, 0.68f, 0.62f, 0.76f, 0.86f, false, false}});
            b.sym([&](float s) {
                P.box({s * 0.48f, 0.85f, 1.08f}, {0.15f, 0.08f, 0.08f}, BODY_WHITE);
                D.box({s * 0.48f, 0.85f, 1.165f}, {0.13f, 0.06f, 0.01f}, HEAD);
                D.box({s * 0.43f, 0.66f, -1.405f}, {0.25f, 0.06f, 0.012f}, TAIL);
                D.box({s * 0.75f, 0.37f, 0}, {0.012f, 0.11f, 0.53f}, TRIM);  // black lower half
                D.box({s * 0.75f, 0.37f, 1.31f}, {0.012f, 0.11f, 0.06f}, TRIM);
                D.box({s * 0.75f, 0.37f, -1.31f}, {0.012f, 0.11f, 0.06f}, TRIM);
            });
            D.box({0, 0.66f, -1.405f}, {0.17f, 0.06f, 0.012f}, TRIM);
            D.box({0, 0.40f, 1.40f}, {0.75f, 0.11f, 0.03f}, TRIM);
            D.box({0, 0.40f, -1.40f}, {0.75f, 0.11f, 0.03f}, TRIM);
            P.box({0, 0.90f, -1.10f}, {0.60f, 0.02f, 0.07f}, BODY_WHITE, 0, -0.15f);  // small hatch lip
            b.mirrors(0.40f, 0.72f, 0.84f);
            b.plate(-1.43f, 0.42f);
            b.exhaust(0.42f, 0.28f, -1.42f, 0.05f);
            b.lightsAt(1.18f, 0.48f, 0.85f, -1.42f, 0.43f, 0.66f);
            b.pc.paintCol = {242, 242, 238, 255};
            break;
        }
        case M_RONIN: {  // turbo rally sedan: bonnet scoop, tall wing, mud flaps, spot lamps
            b.wheels(0.31f, 0.26f, 0.66f, 0.95f, -0.95f, {228, 178, 52, 255});
            b.body(-1.50f, 1.52f, 0.36f, 0.36f, 0.27f, {{1.52f, 0.58f}, {1.45f, 0.66f}, {0.62f, 0.77f}, {-0.86f, 0.82f}, {-1.42f, 0.82f}, {-1.50f, 0.74f}}, 0.78f);
            b.cab({{0.62f, 0.68f, 0.62f, 0.72f, 0.80f, true, true},
                   {0.20f, 0.67f, 0.56f, 0.72f, 1.18f, false, true},
                   {-0.46f, 0.67f, 0.56f, 0.74f, 1.17f, true, true},
                   {-0.88f, 0.68f, 0.62f, 0.78f, 0.86f, false, false}});
            b.sym([&](float s) {
                P.box({s * 0.615f, 0.96f, -0.12f}, {0.03f, 0.21f, 0.045f}, BODY_WHITE, 0, 0, -s * 0.12f);
                D.box({s * 0.55f, 0.62f, 1.50f}, {0.17f, 0.05f, 0.035f}, HEAD);
                D.box({s * 0.55f, 0.70f, -1.505f}, {0.16f, 0.05f, 0.012f}, TAIL);
                D.cylinder({s * 0.30f, 0.43f, 1.545f}, {0, 0, 1}, 0.075f, 0.03f, 10, {255, 236, 160, 0}, TRIM);  // spot lamps
                D.box({s * 0.66f, 0.17f, 0.56f}, {0.12f, 0.10f, 0.008f}, {214, 40, 46, 255});  // mud flaps
                D.box({s * 0.66f, 0.17f, -1.34f}, {0.12f, 0.10f, 0.008f}, {214, 40, 46, 255});
            });
            P.box({0, 0.81f, 0.95f}, {0.22f, 0.045f, 0.17f}, BODY_WHITE);  // scoop
            D.box({0, 0.81f, 1.125f}, {0.18f, 0.03f, 0.01f}, TRIM);
            D.box({0, 0.48f, 1.525f}, {0.30f, 0.07f, 0.012f}, TRIM);
            D.box({0, 0.40f, -1.51f}, {0.72f, 0.05f, 0.015f}, TRIM);
            b.wing(-1.30f, 1.12f, 0.70f, 0.15f, 0.52f, 0.28f, true, true);
            b.mirrors(0.44f, 0.74f, 0.86f);
            b.plate(-1.52f, 0.52f);
            b.exhaust(-0.44f, 0.30f, -1.52f, 0.07f);
            b.lightsAt(1.52f, 0.55f, 0.62f, -1.52f, 0.55f, 0.70f);
            b.pc.paintCol = {32, 72, 180, 255};
            break;
        }
        case M_MOCHI: {  // kei box car: tiny wheels, tall cabin, round eyes
            b.wheels(0.26f, 0.22f, 0.56f, 0.78f, -0.78f, {236, 236, 236, 255});
            b.body(-1.20f, 1.20f, 0.32f, 0.32f, 0.24f, {{1.20f, 0.66f}, {1.12f, 0.74f}, {0.80f, 0.80f}, {-1.12f, 0.86f}, {-1.20f, 0.80f}}, 0.68f);
            b.cab({{0.80f, 0.62f, 0.58f, 0.76f, 0.84f, true, true},
                   {0.50f, 0.62f, 0.58f, 0.76f, 1.40f, false, true},
                   {-1.08f, 0.62f, 0.58f, 0.80f, 1.40f, true, true},
                   {-1.16f, 0.62f, 0.58f, 0.82f, 1.30f, false, false}});
            b.sym([&](float s) {
                P.box({s * 0.588f, 1.08f, 0.02f}, {0.02f, 0.30f, 0.045f}, BODY_WHITE, 0, 0, -s * 0.06f);
                P.box({s * 0.588f, 1.08f, -0.62f}, {0.02f, 0.30f, 0.045f}, BODY_WHITE, 0, 0, -s * 0.06f);
                D.cylinder({s * 0.44f, 0.62f, 1.205f}, {0, 0, 1}, 0.10f, 0.015f, 12, HEAD, HEAD);
                D.box({s * 0.58f, 0.72f, -1.205f}, {0.05f, 0.12f, 0.01f}, TAIL);
            });
            D.box({0, 0.34f, 1.21f}, {0.68f, 0.07f, 0.04f}, {150, 150, 156, 255});
            D.box({0, 0.34f, -1.21f}, {0.68f, 0.07f, 0.04f}, {150, 150, 156, 255});
            b.mirrors(0.70f, 0.66f, 0.86f);
            b.plate(-1.215f, 0.50f);
            b.lightsAt(1.21f, 0.44f, 0.62f, -1.22f, 0.58f, 0.72f);
            b.pc.paintCol = {150, 226, 196, 255};
            break;
        }
        case M_STURM:
        case M_STURM_RS: {  // rear-engine fastback with round lamps on the wings
            bool rs = model == M_STURM_RS;
            b.wheels(0.31f, 0.27f, 0.67f, 0.96f, -0.92f, rs ? Color{44, 44, 50, 255} : Color{70, 70, 78, 255});
            b.body(-1.46f, 1.46f, 0.36f, 0.34f, rs ? 0.24f : 0.26f,
                   {{1.46f, 0.46f}, {1.40f, 0.54f}, {1.20f, 0.66f}, {0.98f, 0.76f}, {0.74f, 0.73f}, {0.50f, 0.71f}, {-0.70f, 0.76f},
                    {-0.95f, 0.80f}, {-1.20f, 0.76f}, {-1.38f, 0.70f}, {-1.46f, 0.62f}},
                   0.79f);
            b.cab({{0.48f, 0.66f, 0.60f, 0.68f, 0.74f, true, true},
                   {0.05f, 0.64f, 0.52f, 0.68f, 1.09f, false, true},
                   {-0.30f, 0.64f, 0.52f, 0.70f, 1.07f, true, true},
                   {-1.12f, 0.68f, 0.60f, 0.74f, 0.80f, false, false}});
            b.sym([&](float s) {
                D.cylinder({s * 0.57f, 0.73f, 1.13f}, Vector3Normalize({0, 0.45f, 1}), 0.10f, 0.03f, 12, HEAD, HEAD);
                D.box({s * 0.46f, 0.40f, 1.465f}, {0.16f, 0.05f, 0.012f}, TRIM);
            });
            D.box({0, 0.70f, -1.465f}, {0.70f, 0.035f, 0.012f}, TAIL);
            D.box({0, 0.40f, 1.465f}, {0.15f, 0.05f, 0.012f}, TRIM);
            D.box({0, 0.36f, -1.465f}, {0.72f, 0.05f, 0.015f}, TRIM);
            b.mirrors(0.30f, 0.73f, 0.80f);
            b.plate(-1.475f, 0.52f);
            b.exhaust(0.10f, 0.30f, -1.47f, 0.05f);
            b.exhaust(-0.10f, 0.30f, -1.47f, 0.05f);
            if (rs) {  // swan-neck wing, splitter, bonnet vents
                D.box({0, 1.17f, -1.25f}, {0.74f, 0.022f, 0.17f}, TRIM, 0, -0.1f);
                b.sym([&](float s) {
                    D.box({s * 0.40f, 1.02f, -1.20f}, {0.025f, 0.15f, 0.05f}, TRIM, 0, 0.35f);
                    D.box({s * 0.74f, 1.13f, -1.25f}, {0.012f, 0.07f, 0.19f}, TRIM);
                    D.box({s * 0.25f, 0.735f, 0.82f}, {0.10f, 0.012f, 0.08f}, TRIM);
                });
                D.box({0, 0.26f, 1.46f}, {0.76f, 0.02f, 0.09f}, TRIM);
                b.pc.paintCol = {132, 206, 44, 255};
            } else {
                P.box({0, 0.82f, -1.25f}, {0.62f, 0.025f, 0.12f}, BODY_WHITE, 0, -0.25f);  // ducktail
                b.pc.paintCol = {196, 200, 208, 255};
            }
            b.lightsAt(1.20f, 0.57f, 0.73f, -1.48f, 0.50f, 0.70f);
            break;
        }
        case M_OBSIDIAN: {  // V12 wedge hypercar: cab-forward, angular, quad pipes
            b.wheels(0.31f, 0.28f, 0.70f, 1.00f, -1.00f, {255, 140, 32, 255});
            b.body(-1.58f, 1.62f, 0.32f, 0.28f, 0.24f,
                   {{1.62f, 0.36f}, {1.52f, 0.44f}, {1.25f, 0.62f}, {1.00f, 0.74f}, {0.78f, 0.68f}, {0.62f, 0.66f}, {-0.62f, 0.70f},
                    {-1.00f, 0.77f}, {-1.40f, 0.72f}, {-1.58f, 0.62f}},
                   0.82f);
            b.cab({{0.66f, 0.62f, 0.56f, 0.62f, 0.68f, true, true},
                   {0.00f, 0.58f, 0.44f, 0.62f, 0.99f, false, true},
                   {-0.36f, 0.58f, 0.44f, 0.64f, 0.97f, true, true},
                   {-0.72f, 0.62f, 0.54f, 0.66f, 0.74f, false, false}});
            b.sym([&](float s) {
                D.box({s * 0.56f, 0.53f, 1.47f}, {0.20f, 0.018f, 0.07f}, HEAD, s * 0.38f, -0.25f);
                D.box({s * 0.825f, 0.52f, -0.40f}, {0.012f, 0.11f, 0.24f}, TRIM);  // side intakes
                D.box({s * 0.50f, 0.62f, -1.585f}, {0.26f, 0.02f, 0.01f}, TAIL);
                D.box({s * 0.30f, 0.33f, -1.53f}, {0.012f, 0.07f, 0.08f}, TRIM);  // diffuser fins
            });
            for (int k = 0; k < 3; k++) D.box({0, 0.715f + k * 0.01f, -0.84f - k * 0.16f}, {0.40f, 0.012f, 0.035f}, TRIM);
            D.box({0, 0.31f, -1.55f}, {0.62f, 0.06f, 0.05f}, TRIM);
            for (int k = -1; k <= 1; k += 2) {
                b.exhaust(k * 0.06f, 0.42f, -1.59f, 0.035f);
                b.exhaust(k * 0.15f, 0.42f, -1.59f, 0.035f);
            }
            b.wing(-1.40f, 0.92f, 0.76f, 0.12f, 0.45f, 0.16f, false, true);
            b.mirrors(0.46f, 0.72f, 0.74f);
            b.lightsAt(1.50f, 0.56f, 0.53f, -1.60f, 0.50f, 0.62f);
            b.pc.paintCol = {112, 54, 186, 255};
            break;
        }
        case M_HALO: {  // electric aero hypercar: low tub, separate wheel pods, canopy, shark fin
            b.wheels(0.31f, 0.27f, 0.70f, 1.02f, -1.00f, {44, 44, 52, 255});
            b.body(-1.60f, 1.62f, 0.30f, 0.27f, 0.24f, {{1.62f, 0.32f}, {1.30f, 0.44f}, {0.60f, 0.52f}, {-0.70f, 0.60f}, {-1.50f, 0.62f}, {-1.60f, 0.55f}}, 0.55f,
                   0, false);
            for (int s = -1; s <= 1; s += 2)
                b.body(-1.60f, 1.62f, 0.30f, 0.27f, 0.24f,
                       {{1.62f, 0.31f}, {1.45f, 0.44f}, {1.25f, 0.66f}, {1.02f, 0.76f}, {0.70f, 0.62f}, {0.40f, 0.56f}, {-0.40f, 0.58f},
                        {-0.75f, 0.70f}, {-1.00f, 0.77f}, {-1.40f, 0.72f}, {-1.60f, 0.58f}},
                       0.17f, s * 0.66f, true, 0.045f);
            b.cab({{0.72f, 0.44f, 0.36f, 0.48f, 0.54f, true, true},
                   {0.12f, 0.42f, 0.30f, 0.50f, 0.96f, false, true},
                   {-0.36f, 0.42f, 0.30f, 0.52f, 0.92f, true, true},
                   {-0.95f, 0.40f, 0.30f, 0.56f, 0.64f, false, false}},
                  {40, 70, 96, 255});
            P.box({0, 0.84f, -0.98f}, {0.012f, 0.17f, 0.42f}, BODY_WHITE);  // shark fin
            D.box({0, 1.02f, -1.42f}, {0.76f, 0.02f, 0.16f}, TRIM, 0, -0.06f);
            b.sym([&](float s) {
                P.box({s * 0.76f, 0.92f, -1.42f}, {0.012f, 0.13f, 0.19f}, BODY_WHITE);
                D.box({s * 0.66f, 0.47f, 1.50f}, {0.13f, 0.015f, 0.07f}, {70, 232, 255, 0}, 0, -0.45f);
                D.box({s * 0.66f, 0.58f, -1.605f}, {0.15f, 0.02f, 0.01f}, TAIL);
            });
            D.box({0, 0.60f, -1.605f}, {0.40f, 0.012f, 0.01f}, {70, 232, 255, 0});
            D.box({0, 0.30f, -1.57f}, {0.50f, 0.06f, 0.04f}, TRIM);
            b.lightsAt(1.50f, 0.66f, 0.47f, -1.62f, 0.66f, 0.58f);
            b.pc.paintCol = {236, 240, 246, 255};
            break;
        }
        case M_SEDAN: sedan(false); b.pc.paintCol = {120, 160, 210, 255}; break;
        case M_TAXI:
            sedan(false);
            D.box({0, 1.235f, -0.12f}, {0.20f, 0.065f, 0.09f}, {255, 220, 90, 90});
            D.box({0, 1.18f, -0.12f}, {0.24f, 0.012f, 0.12f}, TRIM);
            b.sym([&](float s) { D.box({s * 0.77f, 0.60f, -0.05f}, {0.012f, 0.03f, 0.55f}, {30, 30, 30, 255}); });
            b.pc.paintCol = {246, 202, 40, 255};
            break;
        case M_POLICE: sedan(true); b.pc.paintCol = {26, 28, 38, 255}; break;
        case M_VAN: {
            b.wheels(0.30f, 0.24f, 0.66f, 1.05f, -1.00f, {170, 172, 178, 255});
            b.body(-1.55f, 1.55f, 0.36f, 0.36f, 0.27f, {{1.55f, 0.62f}, {1.48f, 0.72f}, {1.16f, 0.84f}, {-1.48f, 0.88f}, {-1.55f, 0.82f}}, 0.80f);
            b.cab({{1.02f, 0.76f, 0.72f, 0.82f, 0.90f, true, true},
                   {0.66f, 0.76f, 0.70f, 0.82f, 1.56f, false, true},
                   {0.30f, 0.76f, 0.70f, 0.82f, 1.56f, false, false},
                   {-1.50f, 0.76f, 0.70f, 0.84f, 1.56f, false, false},
                   {-1.54f, 0.76f, 0.70f, 0.84f, 1.50f, false, false}});
            b.sym([&](float s) {
                D.box({s * 0.56f, 0.66f, 1.555f}, {0.15f, 0.06f, 0.012f}, HEAD);
                D.box({s * 0.66f, 0.80f, -1.555f}, {0.06f, 0.16f, 0.012f}, TAIL);
            });
            D.box({0, 0.50f, 1.555f}, {0.40f, 0.06f, 0.012f}, TRIM);
            D.box({0, 0.38f, -1.56f}, {0.78f, 0.06f, 0.02f}, TRIM);
            D.box({0, 1.10f, -1.552f}, {0.02f, 0.40f, 0.006f}, TRIM);  // rear door split
            b.mirrors(0.86f, 0.84f, 0.96f);
            b.plate(-1.565f, 0.56f);
            b.lightsAt(1.56f, 0.56f, 0.66f, -1.57f, 0.66f, 0.80f);
            b.pc.paintCol = {236, 236, 230, 255};
            break;
        }
        case M_PICKUP: {
            b.wheels(0.32f, 0.26f, 0.66f, 1.00f, -0.98f, {160, 162, 168, 255});
            b.body(-1.55f, 1.55f, 0.38f, 0.38f, 0.30f, {{1.55f, 0.62f}, {1.48f, 0.72f}, {0.65f, 0.84f}, {-1.55f, 0.84f}}, 0.78f);
            b.cab({{0.66f, 0.70f, 0.64f, 0.78f, 0.86f, true, true},
                   {0.32f, 0.70f, 0.62f, 0.78f, 1.26f, false, true},
                   {-0.30f, 0.70f, 0.62f, 0.80f, 1.26f, true, true},
                   {-0.42f, 0.70f, 0.64f, 0.80f, 0.90f, false, false}});
            b.sym([&](float s) {
                P.box({s * 0.74f, 0.95f, -0.98f}, {0.04f, 0.11f, 0.56f}, BODY_WHITE);  // bed sides
                D.box({s * 0.56f, 0.66f, 1.555f}, {0.15f, 0.06f, 0.012f}, HEAD);
                D.box({s * 0.70f, 0.80f, -1.555f}, {0.05f, 0.12f, 0.012f}, TAIL);
            });
            P.box({0, 0.95f, -1.52f}, {0.78f, 0.11f, 0.035f}, BODY_WHITE);  // tailgate
            D.box({0, 0.87f, -0.98f}, {0.70f, 0.02f, 0.52f}, {60, 50, 44, 255});  // bed floor
            D.box({0, 0.50f, 1.56f}, {0.46f, 0.08f, 0.012f}, TRIM);
            D.box({0, 0.40f, -1.57f}, {0.78f, 0.06f, 0.025f}, MG_CHROME);
            b.mirrors(0.50f, 0.78f, 0.98f);
            b.lightsAt(1.56f, 0.56f, 0.66f, -1.57f, 0.70f, 0.80f);
            b.pc.paintCol = {178, 58, 48, 255};
            break;
        }
        default: break;
    }
    return b.pc;
}

bool isProcModel(int model) { return model >= M_KAZE && model < M_COUNT; }

ProcCar buildCar(int model) { return design(model); }

static Color gPaint[M_COUNT];

const ModelGeom &modelGeom(int model) {
    static ModelGeom table[M_COUNT];
    static bool ready = false;
    if (!ready) {
        for (int m = 0; m < M_COUNT; m++) {
            gPaint[m] = WHITE;
            if (isProcModel(m)) {
                ProcCar pc = design(m);
                table[m] = pc.g;
                gPaint[m] = pc.paintCol;
            } else if (m == M_BIKE) {
                ModelGeom g;
                g.halfLen = 1.25f; g.halfWid = 0.45f; g.height = 1.27f; g.wheelX = 0; g.wheelZf = 0.86f; g.wheelZr = -0.66f;
                g.tailZ = -1.12f; g.tailX = 0; g.tailY = 0.80f; g.headZ = 1.30f; g.headX = 0; g.headY = 0.80f;
                table[m] = g;
            } else {
                table[m] = ModelGeom();  // the Kenney trucks
            }
        }
        ready = true;
    }
    return table[std::max(0, std::min(M_COUNT - 1, model))];
}

Color defaultPaint(int model) {
    modelGeom(0);  // fills the table
    return gPaint[std::max(0, std::min(M_COUNT - 1, model))];
}

// ------------------------------------------------------------------ scenery
void sceneBuilding(MeshBuf &mb, Vector3 base, float w, float d, float h, Color wall, Color window, std::mt19937 &r, bool night) {
    auto rnd = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
    mb.box({base.x, base.y + h / 2, base.z}, {w / 2, h / 2, d / 2}, wall);
    mb.box({base.x, base.y + h + 0.15f, base.z}, {w / 2 + 0.15f, 0.15f, d / 2 + 0.15f}, mixC(wall, BLACK, 0.25f));  // roof rim
    if (rnd(0, 1) < 0.6f) mb.box({base.x + rnd(-w / 4, w / 4), base.y + h + 0.6f, base.z + rnd(-d / 4, d / 4)}, {rnd(0.6f, 1.2f), 0.5f, rnd(0.6f, 1.2f)}, {120, 120, 128, 255});
    // window bands, one per floor per side, cut into a few panes; at night some are lit
    const Color lit[3] = {{255, 214, 150, 0}, {255, 236, 196, 0}, {160, 220, 255, 0}};
    for (float y = 1.4f; y < h - 0.8f; y += 1.7f) {
        for (int side = 0; side < 4; side++) {
            bool alongX = side < 2;
            float span = alongX ? w : d, off = (alongX ? d : w) / 2 + 0.02f, sgn = side % 2 ? -1.f : 1.f;
            int panes = std::max(1, (int)(span / 2.2f));
            float pw = span / panes;
            for (int k = 0; k < panes; k++) {
                float a = -span / 2 + k * pw + 0.25f, b2 = a + pw - 0.5f;
                Color c = window;
                if (night && rnd(0, 1) < 0.45f) c = lit[(int)rnd(0, 2.99f)];
                Vector3 p0, p1, p2, p3, want;
                if (alongX) {
                    p0 = {base.x + a, base.y + y, base.z + sgn * off}; p1 = {base.x + b2, base.y + y, base.z + sgn * off};
                    p2 = {base.x + b2, base.y + y + 0.8f, base.z + sgn * off}; p3 = {base.x + a, base.y + y + 0.8f, base.z + sgn * off};
                    want = {0, 0, sgn};
                } else {
                    p0 = {base.x + sgn * off, base.y + y, base.z + a}; p1 = {base.x + sgn * off, base.y + y, base.z + b2};
                    p2 = {base.x + sgn * off, base.y + y + 0.8f, base.z + b2}; p3 = {base.x + sgn * off, base.y + y + 0.8f, base.z + a};
                    want = {sgn, 0, 0};
                }
                mb.quad(p0, p1, p2, p3, c, want);
            }
        }
    }
}

void sceneCactus(MeshBuf &mb, Vector3 base, float h, std::mt19937 &r) {
    auto rnd = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
    Color g = {82, 158, 84, 255};
    float rr = 0.32f * h / 4;
    mb.cylinder({base.x, base.y + h / 2, base.z}, {0, 1, 0}, rr, h / 2, 7, g, g);
    mb.cylinder({base.x, base.y + h, base.z}, {0, 1, 0}, rr, 0.12f, 7, g, g, rr * 0.5f);
    int arms = (int)rnd(1, 2.99f);
    for (int k = 0; k < arms; k++) {
        float a = rnd(0, 2 * PI), y = base.y + h * rnd(0.35f, 0.6f), l = h * rnd(0.18f, 0.26f), up = h * rnd(0.2f, 0.32f);
        Vector3 dir = {cosf(a), 0, sinf(a)};
        Vector3 mid = Vector3Add(base, Vector3Scale(dir, l / 2 + rr * 0.5f));
        mid.y = y;
        mb.cylinder(mid, dir, rr * 0.7f, l / 2, 6, g, g);
        Vector3 tip = Vector3Add(base, Vector3Scale(dir, l + rr * 0.5f));
        tip.y = y + up / 2;
        mb.cylinder(tip, {0, 1, 0}, rr * 0.7f, up / 2, 6, g, g);
    }
}

void sceneRock(MeshBuf &mb, Vector3 base, float size, Color col, std::mt19937 &r) {
    auto rnd = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
    Matrix m = MatrixMultiply(MatrixRotateY(rnd(0, 2 * PI)), MatrixTranslate(base.x, base.y, base.z));
    MeshBuf one;
    one.cylinder({0, size * 0.35f, 0}, {0, 1, 0}, size, size * 0.35f, 6, col, col, size * 0.7f);
    one.cylinder({0, size * 0.85f, 0}, {0, 1, 0}, size * 0.7f, size * 0.15f, 6, mixC(col, WHITE, 0.08f), col, size * 0.3f);
    mb.append(one, m);
}

void scenePine(MeshBuf &mb, Vector3 base, float h, Color leaves, Color snow, std::mt19937 &r) {
    auto rnd = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
    mb.cylinder({base.x, base.y + h * 0.12f, base.z}, {0, 1, 0}, h * 0.06f, h * 0.12f, 6, {96, 66, 48, 255}, {96, 66, 48, 255});
    float y = base.y + h * 0.2f, rad = h * 0.34f;
    for (int k = 0; k < 3; k++) {
        float th = h * 0.32f;
        bool cap = snow.a > 0 && k == 2;
        mb.cylinder({base.x, y + th / 2, base.z}, {0, 1, 0}, rad, th / 2, 7, cap ? snow : leaves, leaves, rad * 0.25f);
        if (snow.a > 0 && k < 2) mb.cylinder({base.x, y + th * 0.82f, base.z}, {0, 1, 0}, rad * 0.42f, th * 0.1f, 7, snow, snow, rad * 0.28f);
        y += th * 0.62f;
        rad *= rnd(0.66f, 0.74f);
    }
}

void sceneLamp(MeshBuf &mb, Vector3 base, Vector2 toRoad, float h) {
    Color pole = {92, 96, 108, 255};
    mb.cylinder({base.x, base.y + h / 2, base.z}, {0, 1, 0}, 0.09f, h / 2, 6, pole, pole);
    Vector3 dir = {toRoad.x, 0, toRoad.y};
    Vector3 armC = Vector3Add(base, Vector3Scale(dir, 0.9f));
    armC.y = base.y + h;
    mb.box(armC, {0.06f, 0.06f, 0.9f}, pole, yawOf(toRoad));
    Vector3 head = Vector3Add(base, Vector3Scale(dir, 1.75f));
    head.y = base.y + h - 0.08f;
    mb.box(head, {0.22f, 0.08f, 0.34f}, pole, yawOf(toRoad));
    head.y -= 0.09f;
    mb.box(head, {0.18f, 0.015f, 0.28f}, {255, 226, 170, 0}, yawOf(toRoad));
}

void sceneMountain(MeshBuf &mb, Vector3 base, float radius, float h, Color rock, Color cap, std::mt19937 &r) {
    auto rnd = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
    Matrix m = MatrixMultiply(MatrixRotateY(rnd(0, 2 * PI)), MatrixTranslate(base.x, base.y, base.z));
    MeshBuf one;
    one.cylinder({0, h * 0.35f, 0}, {0, 1, 0}, radius, h * 0.35f, 7, rock, rock, radius * 0.45f, false);
    one.cylinder({0, h * 0.85f, 0}, {0, 1, 0}, radius * 0.45f, h * 0.15f, 7, cap, cap, 0.0f, false);
    mb.append(one, m);
}

void sceneNeon(MeshBuf &mb, Vector3 c, Vector3 h, float yaw, Color col) {
    col.a = 0;
    mb.box(c, h, col, yaw);
}

// ---- phase D detail: small props that make the roadside less bare

// A shrub: three or four lumps of leaves, a little lighter on top, some with flowers.
void sceneBush(MeshBuf &mb, Vector3 base, float size, Color leaves, std::mt19937 &r) {
    auto rnd = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
    int n = 3 + (int)rnd(0, 1.99f);
    for (int k = 0; k < n; k++) {
        float s = size * rnd(0.55f, 1.f), a = rnd(0, 2 * PI), d = size * rnd(0.1f, 0.6f);
        Color c = mixC(leaves, k % 2 ? BLACK : WHITE, rnd(0.02f, 0.14f));
        Vector3 p = {base.x + cosf(a) * d, base.y, base.z + sinf(a) * d};
        mb.cylinder({p.x, p.y + s * 0.3f, p.z}, {0, 1, 0}, s * 0.75f, s * 0.3f, 7, mixC(c, BLACK, 0.12f), c, s);
        mb.cylinder({p.x, p.y + s * 0.8f, p.z}, {0, 1, 0}, s, s * 0.2f, 7, c, mixC(c, WHITE, 0.12f), s * 0.45f);
    }
    if (rnd(0, 1) < 0.4f) {
        const Color petals[] = {{250, 226, 90, 255}, {246, 132, 170, 255}, {250, 250, 244, 255}};
        Color pc = petals[(int)rnd(0, 2.99f)];
        for (int k = 0; k < 5; k++) {
            float a = rnd(0, 2 * PI), d = size * rnd(0.2f, 0.8f);
            mb.box({base.x + cosf(a) * d, base.y + size * rnd(0.9f, 1.05f), base.z + sinf(a) * d}, {0.08f, 0.05f, 0.08f}, pc);
        }
    }
}

// Roof clutter for a city block: a wooden water tank on legs, air-conditioning boxes and, on tall blocks, a mast with a
// red warning light (self-lit, vertex alpha 0) so the skyline has points of light at night.
void sceneRoof(MeshBuf &mb, Vector3 top, float w, float d, std::mt19937 &r) {
    auto rnd = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
    for (int k = 0, n = (int)rnd(1, 3.9f); k < n; k++)
        mb.box({top.x + rnd(-w / 3, w / 3), top.y + 0.45f, top.z + rnd(-d / 3, d / 3)}, {0.55f, 0.4f, 0.45f}, {150, 150, 156, 255}, rnd(0, PI));
    if (rnd(0, 1) < 0.5f) {
        Vector3 c = {top.x + rnd(-w / 4, w / 4), top.y, top.z + rnd(-d / 4, d / 4)};
        const Color wood = {120, 84, 60, 255}, legs = {60, 58, 62, 255};
        for (int k = 0; k < 4; k++) {
            float a = PI / 4 + k * PI / 2;
            mb.box({c.x + cosf(a) * 0.8f, c.y + 0.6f, c.z + sinf(a) * 0.8f}, {0.07f, 0.6f, 0.07f}, legs);
        }
        mb.cylinder({c.x, c.y + 2.0f, c.z}, {0, 1, 0}, 1.1f, 0.8f, 10, wood, mixC(wood, BLACK, 0.2f));
        mb.cylinder({c.x, c.y + 3.05f, c.z}, {0, 1, 0}, 1.2f, 0.25f, 10, mixC(wood, BLACK, 0.3f), mixC(wood, BLACK, 0.3f), 0.15f);
    }
    if (top.y > 16 && rnd(0, 1) < 0.7f) {
        float h = rnd(3.f, 6.f);
        Vector3 c = {top.x + rnd(-w / 5, w / 5), top.y, top.z + rnd(-d / 5, d / 5)};
        mb.cylinder({c.x, c.y + h / 2, c.z}, {0, 1, 0}, 0.08f, h / 2, 5, {170, 170, 176, 255}, {170, 170, 176, 255});
        mb.box({c.x, c.y + h + 0.12f, c.z}, {0.16f, 0.16f, 0.16f}, {255, 50, 40, 0});
    }
}

// A fire hydrant or a litter bin on the pavement.
void sceneStreetProp(MeshBuf &mb, Vector3 base, std::mt19937 &r) {
    auto rnd = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
    if (rnd(0, 1) < 0.5f) {
        const Color red = {214, 48, 44, 255};
        mb.cylinder({base.x, base.y + 0.35f, base.z}, {0, 1, 0}, 0.16f, 0.35f, 7, red, red);
        mb.cylinder({base.x, base.y + 0.76f, base.z}, {0, 1, 0}, 0.17f, 0.07f, 7, red, red, 0.06f);
        mb.cylinder({base.x, base.y + 0.45f, base.z}, {1, 0, 0}, 0.06f, 0.25f, 5, {230, 230, 226, 255}, {230, 230, 226, 255});
    } else {
        const Color bin = {58, 88, 70, 255};
        mb.cylinder({base.x, base.y + 0.45f, base.z}, {0, 1, 0}, 0.3f, 0.45f, 8, bin, mixC(bin, BLACK, 0.4f), 0.26f);
    }
}

// A wooden telegraph pole with its cross-arm, for the desert highway.
void scenePole(MeshBuf &mb, Vector3 base, float yaw, float h) {
    const Color wood = {110, 82, 62, 255};
    mb.cylinder({base.x, base.y + h / 2, base.z}, {0, 1, 0}, 0.13f, h / 2, 6, wood, wood, 0.1f);
    mb.box({base.x, base.y + h - 0.5f, base.z}, {1.1f, 0.08f, 0.08f}, mixC(wood, BLACK, 0.15f), yaw);
}
