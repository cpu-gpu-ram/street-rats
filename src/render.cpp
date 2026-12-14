#include "render.hpp"

#include "rlgl.h"

#if defined(PLATFORM_ANDROID)
#define GLSL_HEAD "#version 100\nprecision mediump float;\n"
#define VS_IN "attribute"
#define VS_OUT "varying"
#define FS_IN "varying"
#define FS_OUT ""
#define FRAG "gl_FragColor"
#define TEX "texture2D"
#else
#define GLSL_HEAD "#version 330\n"
#define VS_IN "in"
#define VS_OUT "out"
#define FS_IN "in"
#define FS_OUT "out vec4 finalColor;\n"
#define FRAG "finalColor"
#define TEX "texture"
#endif

static const char *VS = GLSL_HEAD
    VS_IN " vec3 vertexPosition;\n" VS_IN " vec2 vertexTexCoord;\n" VS_IN " vec3 vertexNormal;\n"
    "uniform mat4 mvp;\nuniform mat4 matModel;\nuniform mat4 matNormal;\n"
    VS_OUT " vec2 fragTexCoord;\n" VS_OUT " vec3 fragNormal;\n" VS_OUT " vec3 fragPos;\n"
    "void main() {\n"
    "  fragTexCoord = vertexTexCoord;\n"
    "  fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));\n"
    "  fragPos = vec3(matModel * vec4(vertexPosition, 1.0));\n"
    "  gl_Position = mvp * vec4(vertexPosition, 1.0);\n"
    "}\n";

static const char *FS = GLSL_HEAD
    FS_IN " vec2 fragTexCoord;\n" FS_IN " vec3 fragNormal;\n" FS_IN " vec3 fragPos;\n"
    "uniform sampler2D texture0;\nuniform vec4 colDiffuse;\n"
    "uniform vec3 sunDir;\nuniform vec3 sunCol;\nuniform vec3 ambCol;\nuniform vec3 fogCol;\nuniform vec3 camPos;\nuniform vec2 fogRange;\n"
    FS_OUT
    "void main() {\n"
    "  vec4 tex = " TEX "(texture0, fragTexCoord) * colDiffuse;\n"
    "  vec3 n = normalize(fragNormal);\n"
    "  float d = max(dot(n, -sunDir), 0.0);\n"
    "  float sky = 0.6 + 0.4 * n.y;\n"
    "  vec3 c = tex.rgb * (ambCol * sky + sunCol * d);\n"
    "  float f = smoothstep(fogRange.x, fogRange.y, distance(camPos, fragPos));\n"
    "  " FRAG " = vec4(mix(c, fogCol, f), tex.a);\n"
    "}\n";

// dusk palette
static const Color SKY_TOP = {34, 22, 66, 255};
static const Color SKY_LOW = {226, 122, 108, 255};
static const float FOG[3] = {226 / 255.f, 122 / 255.f, 108 / 255.f};

static void useShader(Model &m, Shader s) {
    for (int i = 0; i < m.materialCount; i++) m.materials[i].shader = s;
}

// Every Kenney model shares one colour atlas. The .glb files only point at it, and raylib's lookup of
// "./models/Textures/..." fails inside an Android APK, so load it once ourselves and give it to every
// material that came back untextured.
static void useAtlas(Model &m, Texture2D atlas) {
    for (int i = 0; i < m.materialCount; i++) {
        Texture2D &t = m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture;
        if (t.id == 0 || t.id == rlGetTextureIdDefault()) t = atlas;
    }
}
static void dropAtlas(Model &m, Texture2D atlas) {  // so UnloadModel doesn't free the shared texture
    for (int i = 0; i < m.materialCount; i++) {
        Texture2D &t = m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture;
        if (t.id == atlas.id) t = Texture2D{rlGetTextureIdDefault(), 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    }
}

bool Renderer::load() {
    lit = LoadShaderFromMemory(VS, FS);
    if (!IsShaderValid(lit)) return false;
    locSun = GetShaderLocation(lit, "sunDir");
    locSunCol = GetShaderLocation(lit, "sunCol");
    locAmb = GetShaderLocation(lit, "ambCol");
    locFog = GetShaderLocation(lit, "fogCol");
    locCam = GetShaderLocation(lit, "camPos");
    locFogRange = GetShaderLocation(lit, "fogRange");
    Vector3 sun = Vector3Normalize({0.55f, -0.42f, 0.72f});
    float sunCol[3] = {1.05f, 0.80f, 0.58f}, amb[3] = {0.44f, 0.41f, 0.60f}, fr[2] = {70.f, 270.f};
    SetShaderValue(lit, locSun, &sun, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locSunCol, sunCol, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locAmb, amb, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locFog, FOG, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locFogRange, fr, SHADER_UNIFORM_VEC2);

    atlas = LoadTexture(assetPath("models/Textures/colormap.png").c_str());
    if (!IsTextureValid(atlas)) return false;
    const char *tileFiles[3] = {"track-straight.glb", "track-corner.glb", "track-finish.glb"};
    const char *decoFiles[3] = {"decoration-forest.glb", "decoration-tents.glb", "decoration-empty.glb"};
    const char *carFiles[M_COUNT] = {"vehicle-truck-red.glb", "vehicle-truck-green.glb", "vehicle-truck-yellow.glb",
                                     "vehicle-truck-purple.glb", "vehicle-motorcycle.glb"};
    for (int i = 0; i < 3; i++) {
        tiles[i] = LoadModel(assetPath("models/" + std::string(tileFiles[i])).c_str());
        decos[i] = LoadModel(assetPath("models/" + std::string(decoFiles[i])).c_str());
        if (tiles[i].meshCount == 0 || decos[i].meshCount == 0) return false;
        useShader(tiles[i], lit);
        useShader(decos[i], lit);
        useAtlas(tiles[i], atlas);
        useAtlas(decos[i], atlas);
    }
    for (int i = 0; i < M_COUNT; i++) {
        CarModel &cm = cars[i];
        cm.model = LoadModel(assetPath("models/" + std::string(carFiles[i])).c_str());
        if (cm.model.meshCount == 0) return false;
        useShader(cm.model, lit);
        useAtlas(cm.model, atlas);
        // wheels are the small repeated meshes: 160 vertices on the trucks, 280 on the bike
        int wheelVerts = i == M_BIKE ? 280 : 160;
        for (int k = 0; k < cm.model.meshCount && cm.wheelCount < 4; k++) {
            if (cm.model.meshes[k].vertexCount != wheelVerts) continue;
            BoundingBox b = GetMeshBoundingBox(cm.model.meshes[k]);
            cm.wheels[cm.wheelCount] = k;
            cm.wheelC[cm.wheelCount] = Vector3Scale(Vector3Add(b.min, b.max), 0.5f);
            cm.front[cm.wheelCount] = cm.wheelC[cm.wheelCount].z > 0;
            cm.wheelCount++;
        }
    }
    Mesh gm = GenMeshPlane(900, 900, 4, 4);
    ground = LoadModelFromMesh(gm);
    useShader(ground, lit);
    ground.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = {104, 180, 96, 255};

    smoke = LoadTexture(assetPath("sprites/smoke.png").c_str());
    Image g = GenImageGradientRadial(64, 64, 0.f, WHITE, BLANK);
    glow = LoadTextureFromImage(g);
    UnloadImage(g);
    Image b = GenImageGradientRadial(64, 64, 0.2f, {0, 0, 0, 150}, BLANK);
    blob = LoadTextureFromImage(b);
    UnloadImage(b);
    SetTextureFilter(glow, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(blob, TEXTURE_FILTER_BILINEAR);

    cam.up = {0, 1, 0};
    cam.fovy = fov;
    cam.projection = CAMERA_PERSPECTIVE;
    return true;
}

void Renderer::unload() {
    for (auto &m : tiles) { dropAtlas(m, atlas); UnloadModel(m); }
    for (auto &m : decos) { dropAtlas(m, atlas); UnloadModel(m); }
    for (auto &c : cars) { dropAtlas(c.model, atlas); UnloadModel(c.model); }
    UnloadTexture(atlas);
    UnloadModel(ground);
    UnloadTexture(smoke); UnloadTexture(glow); UnloadTexture(blob);
    UnloadShader(lit);
}

void Renderer::followCar(const Car &c, const Track &tr, float shake, float dt, bool snap) {
    float spd = c.speed();
    float travel = spd > 3 && c.fwdSpeed() > 0 ? yawOf(c.v) : c.yaw;
    float want = c.yaw + wrapAngle(travel - c.yaw) * 0.4f;  // in a drift, look partly along the slide
    if (snap) camYaw = want;
    camYaw = wrapAngle(camYaw + wrapAngle(want - camYaw) * (1 - expf(-4.5f * dt)));
    float back = 6.3f + spd * 0.06f + (c.nitroOn ? 1.2f : 0.f);
    float h = 2.5f + spd * 0.016f;
    Vector2 b = c.p - fwdOf(camYaw) * back;
    // keep the camera between the barriers so it never ends up inside a wall or a tree
    TrackPos tp = tr.project(b, c.hint);
    if (fabsf(tp.lat) > WALL - 1.2f) b = tp.c + rightOfDir(tp.t) * (signf(tp.lat) * (WALL - 1.2f));
    Vector3 wantPos = {b.x, h, b.y};
    if (snap) camPos = wantPos;
    camPos = Vector3Lerp(camPos, wantPos, 1 - expf(-10.f * dt));
    Vector2 look = c.p + fwdOf(camYaw) * 3.5f;
    float wantFov = 60 + spd * 0.4f + (c.nitroOn ? 10.f : 0.f);
    fov = snap ? wantFov : approach(fov, wantFov, 4.f, dt);
    Vector3 jit = {frand(-1, 1) * shake * 0.25f, frand(-1, 1) * shake * 0.2f, frand(-1, 1) * shake * 0.25f};
    cam.position = Vector3Add(camPos, jit);
    cam.target = Vector3Add({look.x, 1.1f, look.y}, Vector3Scale(jit, 0.5f));
    cam.fovy = fov;
}

void Renderer::drawCar(const Car &c, float t) const {
    const CarModel &cm = cars[c.spec.model];
    bool bike = c.spec.model == M_BIKE;
    float lean = bike ? clampf(-c.yawRate * c.fwdSpeed() * 0.03f, -0.6f, 0.6f) : 0.f;
    Matrix place = MatrixMultiply(MatrixRotateY(c.yaw), MatrixTranslate(c.p.x, 0, c.p.y));
    Matrix body = MatrixMultiply(MatrixMultiply(MatrixRotateX(c.pitch), MatrixRotateZ(c.roll + lean)), place);
    Matrix chassis = MatrixMultiply(MatrixRotateZ(lean), place);
    Model m = cm.model;
    for (int k = 0; k < m.meshCount; k++) {
        Material mat = m.materials[m.meshMaterial[k]];
        mat.maps[MATERIAL_MAP_DIFFUSE].color = c.tint;
        int w = -1;
        for (int q = 0; q < cm.wheelCount; q++) if (cm.wheels[q] == k) w = q;
        if (w < 0) { DrawMesh(m.meshes[k], mat, body); continue; }
        Vector3 wc = cm.wheelC[w];
        Matrix wm = MatrixTranslate(-wc.x, -wc.y, -wc.z);
        wm = MatrixMultiply(wm, MatrixRotateX(c.wheelSpin));
        if (cm.front[w]) wm = MatrixMultiply(wm, MatrixRotateY(-c.steerVis * 0.45f));
        wm = MatrixMultiply(wm, MatrixTranslate(wc.x, wc.y, wc.z));
        DrawMesh(m.meshes[k], mat, MatrixMultiply(wm, chassis));
    }
    (void)t;
}

static void groundQuad(Vector2 a0, Vector2 a1, Vector2 b1, Vector2 b0, float y, Color c) {
    rlColor4ub(c.r, c.g, c.b, c.a);
    rlTexCoord2f(0, 0); rlVertex3f(a0.x, y, a0.y);
    rlTexCoord2f(0, 1); rlVertex3f(b0.x, y, b0.y);
    rlTexCoord2f(1, 1); rlVertex3f(b1.x, y, b1.y);
    rlTexCoord2f(1, 0); rlVertex3f(a1.x, y, a1.y);
}

void Renderer::draw(const Game &g, bool lowDetail) {
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangleGradientV(0, 0, sw, sh, SKY_TOP, SKY_LOW);
    SetShaderValue(lit, locCam, &cam.position, SHADER_UNIFORM_VEC3);

    BeginMode3D(cam);
    const Track &tr = g.tr;
    Vector3 mid = {(tr.minX + tr.maxX) / 2, -0.02f, (tr.minZ + tr.maxZ) / 2};
    DrawModel(ground, mid, 1, WHITE);
    for (auto &d : tr.decos) {
        if (lowDetail && d.kind == D_EMPTY) continue;
        DrawModelEx(decos[d.kind], {d.cx * TILE, 0, d.cz * TILE}, {0, 1, 0}, d.rot, {TILE_SCALE, TILE_SCALE, TILE_SCALE}, WHITE);
    }
    for (auto &t : tr.tiles)
        DrawModelEx(tiles[t.type], {t.cx * TILE, 0, t.cz * TILE}, {0, 1, 0}, t.rot, {TILE_SCALE, TILE_SCALE, TILE_SCALE}, WHITE);
    for (auto &c : g.cars) drawCar(c, g.t);

    // flat things on the road: skid marks, then blob shadows (no depth writes, so they never fight)
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    for (auto &s : g.skids) {
        float a = clampf(s.t / 3.f, 0, 1);
        groundQuad(s.a0, s.a1, s.b1, s.b0, 0.025f, {18, 16, 22, (unsigned char)(150 * a)});
    }
    rlEnd();
    rlSetTexture(blob.id);
    rlBegin(RL_QUADS);
    for (auto &c : g.cars) {
        Vector2 f = fwdOf(c.yaw) * 1.9f, r = rightOf(c.yaw) * (c.spec.model == M_BIKE ? 0.7f : 1.15f);
        groundQuad(c.p - f - r, c.p - f + r, c.p + f + r, c.p + f - r, 0.035f, WHITE);
    }
    rlEnd();
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    rlEnableDepthMask();

    // particles
    for (auto &p : g.parts) {
        float a = p.life / p.max;
        if (p.kind == 0) DrawBillboard(cam, smoke, p.p, p.size, fadeC(p.c, a));
        else DrawCube(p.p, p.size, p.size, p.size, fadeC(p.c, a));
    }

    // lights: additive glows
    BeginBlendMode(BLEND_ADDITIVE);
    for (auto &c : g.cars) {
        Vector2 f = fwdOf(c.yaw), r = rightOf(c.yaw);
        bool bike = c.spec.model == M_BIKE;
        // brake lights
        bool braking = c.fwdSpeed() > 1 && (&c == &g.cars[0] ? g.lastPlayerIn.brake > 0.1f : false);
        Color tail = braking ? Color{255, 40, 40, 255} : Color{200, 20, 30, 150};
        for (int k = bike ? 0 : -1; k <= (bike ? 0 : 1); k += 2) {
            Vector2 q = c.p - f * 1.42f + r * (0.5f * k);
            DrawBillboard(cam, glow, V3(q, 0.75f), braking ? 0.9f : 0.5f, tail);
            if (bike) break;
        }
        if (c.nitroOn) {
            float fl = 0.8f + 0.4f * sinf(g.t * 60 + c.id);
            Vector2 q = c.p - f * 1.6f;
            DrawBillboard(cam, glow, V3(q, 0.5f), 1.3f * fl, {80, 160, 255, 255});
            DrawBillboard(cam, glow, V3(c.p - f * 1.9f, 0.5f), 0.9f * fl, {255, 140, 40, 255});
        }
        if (c.role == R_COP && !c.patrol) {
            bool ph = fmodf(g.t * 4 + c.id * 0.37f, 1.f) < 0.5f;
            Vector2 lp = c.p + r * 0.35f, rp = c.p - r * 0.35f;
            DrawBillboard(cam, glow, V3(lp, 1.6f), ph ? 2.2f : 0.7f, {255, 30, 40, 255});
            DrawBillboard(cam, glow, V3(rp, 1.6f), ph ? 0.7f : 2.2f, {40, 80, 255, 255});
        }
    }
    EndBlendMode();
    // cop light bars (solid)
    for (auto &c : g.cars) {
        if (c.role != R_COP) continue;
        Vector2 r = rightOf(c.yaw);
        bool on = !c.patrol, ph = fmodf(g.t * 4 + c.id * 0.37f, 1.f) < 0.5f;
        DrawCube(V3(c.p + r * 0.25f, 1.45f), 0.3f, 0.14f, 0.3f, on && ph ? Color{255, 60, 60, 255} : Color{120, 20, 30, 255});
        DrawCube(V3(c.p - r * 0.25f, 1.45f), 0.3f, 0.14f, 0.3f, on && !ph ? Color{80, 120, 255, 255} : Color{20, 30, 120, 255});
    }
    EndMode3D();
}
