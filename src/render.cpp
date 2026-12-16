#include "render.hpp"

#include "rlgl.h"

#include <cstring>

// Android: the vertex shader must run at highp. At mediump (16-bit floats on many phone GPUs) the far
// corners of the big ground plane land in the wrong depth and show through the road as squares.
#if defined(PLATFORM_ANDROID)
#include <GLES2/gl2.h>
#define VS_HEAD "#version 100\nprecision highp float;\n"
#define FS_HEAD "#version 100\n#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
#define VS_IN "attribute"
#define VS_OUT "varying"
#define FS_IN "varying"
#define FS_OUT ""
#define FRAG "gl_FragColor"
#define TEX "texture2D"
#else
#define VS_HEAD "#version 330\n"
#define FS_HEAD "#version 330\n"
#define VS_IN "in"
#define VS_OUT "out"
#define FS_IN "in"
#define FS_OUT "out vec4 finalColor;\n"
#define FRAG "finalColor"
#define TEX "texture"
#endif

static const int MAXL = 16, MAXS = 6;

static const char *VS = VS_HEAD
    VS_IN " vec3 vertexPosition;\n" VS_IN " vec2 vertexTexCoord;\n" VS_IN " vec3 vertexNormal;\n" VS_IN " vec4 vertexColor;\n"
    "uniform mat4 mvp;\nuniform mat4 matModel;\nuniform mat4 matNormal;\n"
    VS_OUT " vec2 fragTexCoord;\n" VS_OUT " vec3 fragNormal;\n" VS_OUT " vec3 fragPos;\n" VS_OUT " vec4 fragColor;\n"
    "void main() {\n"
    "  fragTexCoord = vertexTexCoord;\n"
    "  fragColor = vertexColor;\n"
    "  fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));\n"
    "  fragPos = vec3(matModel * vec4(vertexPosition, 1.0));\n"
    "  gl_Position = mvp * vec4(vertexPosition, 1.0);\n"
    "}\n";

// Sun + sky ambient, then street lamps (point lights) and headlights (spot lights) at night.
// Vertex alpha below 1 marks self-lit parts. Fog last.
static const char *FS = FS_HEAD
    FS_IN " vec2 fragTexCoord;\n" FS_IN " vec3 fragNormal;\n" FS_IN " vec3 fragPos;\n" FS_IN " vec4 fragColor;\n"
    "uniform sampler2D texture0;\nuniform vec4 colDiffuse;\n"
    "uniform vec3 sunDir;\nuniform vec3 sunCol;\nuniform vec3 ambCol;\nuniform vec3 fogCol;\nuniform vec3 camPos;\nuniform vec2 fogRange;\n"
    "uniform int numLights;\nuniform vec3 lightPos[16];\nuniform vec3 lightCol[16];\n"
    "uniform int numSpots;\nuniform vec3 spotPos[6];\nuniform vec3 spotDir[6];\nuniform vec3 spotCol[6];\n"
    "uniform float gloss;\nuniform float wet;\nuniform vec3 skyHi;\nuniform vec3 skyLo;\n"
    FS_OUT
    "void main() {\n"
    "  vec4 tex = " TEX "(texture0, fragTexCoord) * colDiffuse;\n"
    "  vec3 base = tex.rgb * fragColor.rgb;\n"
    "  vec3 n = normalize(fragNormal);\n"
    "  float d = max(dot(n, -sunDir), 0.0);\n"
    "  float sky = 0.6 + 0.4 * n.y;\n"
    "  vec3 light = ambCol * sky + sunCol * d;\n"
    // Shine: car paint (gloss, set per draw) or a wet road. A wet road is flat, dark and grey (asphalt, not grass
    // or kerbs) and wetter in slow patches, so the puddles don't tile.
    "  vec3 V = normalize(camPos - fragPos);\n"
    "  vec3 R = reflect(-V, n);\n"
    "  float wetK = 0.0;\n"
    "  if (wet > 0.0) {\n"
    "    float lum = dot(base, vec3(0.299, 0.587, 0.114));\n"
    "    float sat = max(base.r, max(base.g, base.b)) - min(base.r, min(base.g, base.b));\n"
    "    float pud = sin(fragPos.x * 0.31 + 2.0 * sin(fragPos.z * 0.23)) * sin(fragPos.z * 0.27 + 2.0 * sin(fragPos.x * 0.19));\n"
    "    wetK = wet * smoothstep(0.92, 0.99, n.y) * (1.0 - smoothstep(0.08, 0.2, sat)) * (1.0 - smoothstep(0.35, 0.6, lum))\n"
    "         * (0.45 + 0.55 * smoothstep(-0.2, 0.6, pud));\n"
    "  }\n"
    "  float shine = max(gloss, wetK);\n"
    "  vec3 spec = vec3(0.0);\n"
    "  for (int i = 0; i < 16; i++) {\n"
    "    if (i >= numLights) break;\n"
    "    vec3 L = lightPos[i] - fragPos;\n"
    "    float d2 = dot(L, L);\n"
    "    if (shine > 0.0 && d2 < 4900.0) {\n"  // a lamp's glint carries further than its light: 70 units
    "      float s = 0.7 * pow(max(dot(R, L * inversesqrt(d2)), 0.0), 60.0);\n"
    "      spec += lightCol[i] * s * (1.0 - smoothstep(30.0, 70.0, sqrt(d2)));\n"
    "    }\n"
    "    if (d2 > 576.0) continue;\n"  // 24 units: the lamp's light has faded to nothing
    "    float dd = sqrt(d2);\n"
    "    float att = (1.0 - smoothstep(12.0, 24.0, dd)) / (1.0 + 0.02 * d2);\n"
    "    float lam = 0.3 + 0.7 * max(dot(n, L / max(dd, 0.001)), 0.0);\n"
    "    light += lightCol[i] * att * lam;\n"
    "  }\n"
    "  for (int i = 0; i < 6; i++) {\n"
    "    if (i >= numSpots) break;\n"
    "    vec3 L = fragPos - spotPos[i];\n"
    "    float d2 = dot(L, L);\n"
    "    if (d2 > 1764.0) continue;\n"  // 42 units: past the headlight's reach
    "    float dd = sqrt(d2);\n"
    "    vec3 dir = L / max(dd, 0.001);\n"
    "    float cone = smoothstep(0.80, 0.95, dot(dir, spotDir[i]));\n"
    "    float att = cone * (1.0 - smoothstep(26.0, 42.0, dd)) / (1.0 + 0.006 * d2);\n"
    "    light += spotCol[i] * att * max(dot(n, -dir), 0.0);\n"
    "  }\n"
    "  vec3 c = base * light;\n"
    "  float emis = 1.0 - fragColor.a;\n"
    "  c = mix(c, base * 1.3, emis);\n"
    "  if (shine > 0.0) {\n"
    "    float fres = pow(1.0 - max(dot(n, V), 0.0), 3.0);\n"
    "    vec3 env = mix(skyLo, skyHi, clamp(R.y * 1.6, 0.0, 1.0));\n"
    "    c *= 1.0 - 0.3 * wetK;\n"  // wet asphalt is darker
    "    spec += sunCol * pow(max(dot(R, -sunDir), 0.0), 60.0) * 1.5;\n"
    "    c += (env * (0.12 + 0.7 * fres) + spec) * shine * (1.0 - emis);\n"
    "  }\n"
    "  float f = smoothstep(fogRange.x, fogRange.y, distance(camPos, fragPos)) * (1.0 - 0.35 * emis);\n"
    "  " FRAG " = vec4(mix(c, fogCol, f), tex.a);\n"
    "}\n";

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

// The Kenney corner tile carries a little forest on its outer side. Away from the forests (desert,
// snow, city) a copy without it is drawn: every green or brown triangle goes and the ground plane,
// in the track's own colour, shows through.
static Mesh stripTrees(const Mesh &src, const Image &atlas) {
    Mesh m{};
    if (!src.vertices || !src.texcoords || !src.normals) return m;
    int tris = src.indices ? src.triangleCount : src.vertexCount / 3;
    std::vector<float> v, n, uv;
    for (int t = 0; t < tris; t++) {
        int id[3];
        float u = 0, w = 0;
        for (int k = 0; k < 3; k++) {
            id[k] = src.indices ? src.indices[t * 3 + k] : t * 3 + k;
            u += src.texcoords[id[k] * 2] / 3;
            w += src.texcoords[id[k] * 2 + 1] / 3;
        }
        int px = std::max(0, std::min(atlas.width - 1, (int)(u * atlas.width)));
        int py = std::max(0, std::min(atlas.height - 1, (int)(w * atlas.height)));
        Color c = GetImageColor(atlas, px, py);
        bool green = c.g > c.r * 1.8f && c.g > c.b * 1.15f;
        bool brown = c.r < 0xF0 && c.r > c.g * 1.4f && c.g - c.b > 20;
        if (green || brown) continue;
        for (int k = 0; k < 3; k++) {
            v.insert(v.end(), src.vertices + id[k] * 3, src.vertices + id[k] * 3 + 3);
            n.insert(n.end(), src.normals + id[k] * 3, src.normals + id[k] * 3 + 3);
            uv.insert(uv.end(), src.texcoords + id[k] * 2, src.texcoords + id[k] * 2 + 2);
        }
    }
    if (v.empty()) return m;
    m.vertexCount = (int)v.size() / 3;
    m.triangleCount = m.vertexCount / 3;
    m.vertices = (float *)RL_MALLOC(v.size() * sizeof(float));
    m.normals = (float *)RL_MALLOC(n.size() * sizeof(float));
    m.texcoords = (float *)RL_MALLOC(uv.size() * sizeof(float));
    memcpy(m.vertices, v.data(), v.size() * sizeof(float));
    memcpy(m.normals, n.data(), n.size() * sizeof(float));
    memcpy(m.texcoords, uv.data(), uv.size() * sizeof(float));
    UploadMesh(&m, false);
    return m;
}

static Color mulC(Color a, Color b) {
    return {(unsigned char)(a.r * b.r / 255), (unsigned char)(a.g * b.g / 255), (unsigned char)(a.b * b.b / 255), (unsigned char)(a.a * b.a / 255)};
}

bool Renderer::load() {
    // near/far planes: raylib's defaults (0.05 to 4000) waste depth precision; nothing is drawn closer
    // than the hood camera's 0.15 or further than the distant mountains
    rlSetClipPlanes(0.15, 1500.0);
    lit = LoadShaderFromMemory(VS, FS);
    if (!IsShaderValid(lit)) return false;
    locSun = GetShaderLocation(lit, "sunDir");
    locSunCol = GetShaderLocation(lit, "sunCol");
    locAmb = GetShaderLocation(lit, "ambCol");
    locFog = GetShaderLocation(lit, "fogCol");
    locCam = GetShaderLocation(lit, "camPos");
    locFogRange = GetShaderLocation(lit, "fogRange");
    locNumL = GetShaderLocation(lit, "numLights");
    locLPos = GetShaderLocation(lit, "lightPos");
    locLCol = GetShaderLocation(lit, "lightCol");
    locNumS = GetShaderLocation(lit, "numSpots");
    locSPos = GetShaderLocation(lit, "spotPos");
    locSDir = GetShaderLocation(lit, "spotDir");
    locSCol = GetShaderLocation(lit, "spotCol");
    locGloss = GetShaderLocation(lit, "gloss");
    locWet = GetShaderLocation(lit, "wet");
    locSkyHi = GetShaderLocation(lit, "skyHi");
    locSkyLo = GetShaderLocation(lit, "skyLo");
    setGloss(0);

    atlas = LoadTexture(assetPath("models/Textures/colormap.png").c_str());
    if (!IsTextureValid(atlas)) return false;
    const char *tileFiles[3] = {"track-straight.glb", "track-corner.glb", "track-finish.glb"};
    const char *decoFiles[3] = {"decoration-forest.glb", "decoration-tents.glb", "decoration-empty.glb"};
    const char *carFiles[5] = {"vehicle-truck-red.glb", "vehicle-truck-green.glb", "vehicle-truck-yellow.glb",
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
    {
        Image atlasImg = LoadImage(assetPath("models/Textures/colormap.png").c_str());
        Mesh bare = IsImageValid(atlasImg) && tiles[T_CORNER].meshCount > 0 ? stripTrees(tiles[T_CORNER].meshes[0], atlasImg) : Mesh{};
        UnloadImage(atlasImg);
        if (bare.vertexCount > 0) {
            cornerBare = LoadModelFromMesh(bare);
            useShader(cornerBare, lit);
            cornerBare.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = atlas;
        }
    }
    procMat = LoadMaterialDefault();
    procMat.shader = lit;
    for (int i = 0; i < M_COUNT; i++) {
        CarModel &cm = cars[i];
        cm.g = modelGeom(i);
        if (isProcModel(i)) {
            ProcCar pc = buildCar(i);
            cm.proc = true;
            cm.paint = pc.paint.upload();
            cm.detail = pc.detail.upload();
            cm.wheel = pc.wheel.upload();
            continue;
        }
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
    Mesh gm = GenMeshPlane(1200, 1200, 30, 30);  // small triangles keep depth accurate on phone GPUs
    ground = LoadModelFromMesh(gm);
    useShader(ground, lit);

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
    setTheme(TH_DUSK);
    setLights(nullptr);
    return true;
}

void Renderer::unload() {
    for (auto &m : tiles) { dropAtlas(m, atlas); UnloadModel(m); }
    for (auto &m : decos) { dropAtlas(m, atlas); UnloadModel(m); }
    if (cornerBare.meshCount) { dropAtlas(cornerBare, atlas); UnloadModel(cornerBare); }
    if (world.id) { UnloadRenderTexture(world); world = {}; }
    for (auto &c : cars) {
        if (c.proc) {
            if (c.paint.vertexCount) UnloadMesh(c.paint);
            if (c.detail.vertexCount) UnloadMesh(c.detail);
            if (c.wheel.vertexCount) UnloadMesh(c.wheel);
        } else {
            dropAtlas(c.model, atlas);
            UnloadModel(c.model);
        }
    }
    for (auto &kv : scenery) {
        if (kv.second.mesh.vertexCount) UnloadMesh(kv.second.mesh);
        if (kv.second.marks.vertexCount) UnloadMesh(kv.second.marks);
    }
    scenery.clear();
    RL_FREE(procMat.maps);  // the shader is ours and unloaded below; the texture is raylib's default
    UnloadTexture(atlas);
    UnloadModel(ground);
    UnloadTexture(smoke); UnloadTexture(glow); UnloadTexture(blob);
    UnloadShader(lit);
}

// How wet each track's road looks, to match its conditions line: Harbour Lights is damp, Whiteout has an icy glaze.
static const float WET[TH_COUNT] = {0.f, 1.f, 0.f, 0.f, 0.35f};

static void skyUniforms(Shader s, int hi, int lo, Color top, Color low) {
    float a[3] = {top.r / 255.f, top.g / 255.f, top.b / 255.f}, b[3] = {low.r / 255.f, low.g / 255.f, low.b / 255.f};
    SetShaderValue(s, hi, a, SHADER_UNIFORM_VEC3);
    SetShaderValue(s, lo, b, SHADER_UNIFORM_VEC3);
}

void Renderer::setTheme(int id) {
    id = std::max(0, std::min(TH_COUNT - 1, id));
    const Theme &th = THEMES[id];
    theme = id;
    Vector3 sun = Vector3Normalize(th.sunDir);
    float fog[3] = {th.fog.r / 255.f, th.fog.g / 255.f, th.fog.b / 255.f}, fr[2] = {th.fogNear, th.fogFar};
    SetShaderValue(lit, locSun, &sun, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locSunCol, th.sunCol, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locAmb, th.amb, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locFog, fog, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locFogRange, fr, SHADER_UNIFORM_VEC2);
    ground.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = th.ground;
    skyTop = th.skyTop;
    skyLow = th.skyLow;
    night = th.night;
    wet = WET[id];
    skyUniforms(lit, locSkyHi, locSkyLo, skyTop, skyLow);
}

void Renderer::setGloss(float k) const { SetShaderValue(lit, locGloss, &k, SHADER_UNIFORM_FLOAT); }

// ------------------------------------------------------------------ lights
void Renderer::setLights(const Game *g) {
    int nl = 0, ns = 0;
    float lp[MAXL * 3] = {}, lc[MAXL * 3] = {}, sp[MAXS * 3] = {}, sd[MAXS * 3] = {}, sc[MAXS * 3] = {};
    if (g && night) {
        Vector2 eye = {cam.position.x, cam.position.z};
        Vector2 fwd = norm(V(cam.target.x - cam.position.x, cam.target.z - cam.position.z));
        Vector2 focus = eye + fwd * 22.f;
        // street lamps nearest the spot the camera looks at
        std::vector<std::pair<float, int>> near;
        const auto &lamps = g->tr.lamps;
        for (size_t i = 0; i < lamps.size(); i++) {
            float d = dist(lamps[i].p, focus);
            if (d < 75) near.push_back({d, (int)i});
        }
        std::sort(near.begin(), near.end());
        Color lampC = theme == TH_CITY ? Color{255, 176, 104, 255} : Color{226, 220, 196, 255};
        float lampI = theme == TH_CITY ? 1.7f : 1.5f;
        // flashing cop lights first: they matter most
        for (auto &c : g->cars) {
            if (nl >= 4) break;
            if (c.role != R_COP || c.patrol || dist(c.p, focus) > 60) continue;
            bool ph = fmodf(g->t * 4 + c.id * 0.37f, 1.f) < 0.5f;
            Vector2 r = rightOf(c.yaw);
            Vector2 q = c.p + r * (ph ? 0.4f : -0.4f);
            lp[nl * 3] = q.x; lp[nl * 3 + 1] = 2.2f; lp[nl * 3 + 2] = q.y;
            lc[nl * 3] = ph ? 2.4f : 0.3f; lc[nl * 3 + 1] = 0.25f; lc[nl * 3 + 2] = ph ? 0.3f : 2.6f;
            nl++;
        }
        for (auto &n : near) {
            if (nl >= MAXL) break;
            const Lamp &L = lamps[n.second];
            Vector2 h = L.p + L.toRoad * 1.75f;
            lp[nl * 3] = h.x; lp[nl * 3 + 1] = 4.9f; lp[nl * 3 + 2] = h.y;
            lc[nl * 3] = lampC.r / 255.f * lampI; lc[nl * 3 + 1] = lampC.g / 255.f * lampI; lc[nl * 3 + 2] = lampC.b / 255.f * lampI;
            nl++;
        }
        // headlights: the player first, then the cars nearest the camera
        std::vector<std::pair<float, int>> carsNear;
        for (size_t i = 0; i < g->cars.size(); i++) {
            float d = i == (size_t)g->focus ? -1.f : dist(g->cars[i].p, focus);
            if (d < 70) carsNear.push_back({d, (int)i});
        }
        std::sort(carsNear.begin(), carsNear.end());
        for (auto &n : carsNear) {
            if (ns >= MAXS) break;
            const Car &c = g->cars[n.second];
            const ModelGeom &mg = cars[c.spec.model].g;
            Vector2 f = fwdOf(c.yaw);
            Vector2 q = c.p + f * (mg.headZ - 0.1f);
            Vector3 dir = Vector3Normalize({f.x, -0.13f, f.y});
            sp[ns * 3] = q.x; sp[ns * 3 + 1] = mg.headY + 0.05f; sp[ns * 3 + 2] = q.y;
            sd[ns * 3] = dir.x; sd[ns * 3 + 1] = dir.y; sd[ns * 3 + 2] = dir.z;
            float k = n.second == g->focus ? 2.6f : 2.0f;
            sc[ns * 3] = 1.0f * k; sc[ns * 3 + 1] = 0.94f * k; sc[ns * 3 + 2] = 0.80f * k;
            ns++;
        }
    }
    SetShaderValue(lit, locNumL, &nl, SHADER_UNIFORM_INT);
    SetShaderValue(lit, locNumS, &ns, SHADER_UNIFORM_INT);
    if (nl > 0) {
        SetShaderValueV(lit, locLPos, lp, SHADER_UNIFORM_VEC3, nl);
        SetShaderValueV(lit, locLCol, lc, SHADER_UNIFORM_VEC3, nl);
    }
    if (ns > 0) {
        SetShaderValueV(lit, locSPos, sp, SHADER_UNIFORM_VEC3, ns);
        SetShaderValueV(lit, locSDir, sd, SHADER_UNIFORM_VEC3, ns);
        SetShaderValueV(lit, locSCol, sc, SHADER_UNIFORM_VEC3, ns);
    }
}

// ------------------------------------------------------------------ scenery
Scenery &Renderer::sceneFor(const Game &g) {
    const Track &tr = g.tr;
    Scenery &sc = scenery[tr.id];
    if (!sc.built) {
        sc.built = true;
        MeshBuf mb;
        std::mt19937 r(TRACKS[tr.id].seed * 7919u + 13u);
        auto rnd = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
        auto roadCell = [&](int x, int z) {
            for (auto &t : tr.tiles) if (t.cx == x && t.cz == z) return true;
            return false;
        };
        float cxm = (tr.minX + tr.maxX) / 2, czm = (tr.minZ + tr.maxZ) / 2;
        float ext = std::max(tr.maxX - tr.minX, tr.maxZ - tr.minZ) / 2;
        auto ring = [&](int n, float r0, float r1, const std::function<void(Vector3)> &put) {
            for (int i = 0; i < n; i++) {
                float a = 2 * PI * (i + rnd(-0.3f, 0.3f)) / n, d = ext + rnd(r0, r1);
                put({cxm + cosf(a) * d, 0, czm + sinf(a) * d});
            }
        };
        const Theme &th = THEMES[tr.theme];
        // phase D detail draws from its own generator, so the older scenery keeps its layout
        std::mt19937 r2(TRACKS[tr.id].seed * 104729u + 7u);
        auto rnd2 = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r2); };
        switch (tr.theme) {
            case TH_DUSK: {
                const Color greens[] = {{70, 140, 74, 255}, {92, 156, 70, 255}, {58, 120, 84, 255}};
                for (auto &cell : tr.freeCells) {
                    Vector3 c = {cell.first * TILE, 0, cell.second * TILE};
                    for (int k = 0, n = (int)rnd2(2, 5.9f); k < n; k++)
                        sceneBush(mb, {c.x + rnd2(-5.5f, 5.5f), 0, c.z + rnd2(-5.5f, 5.5f)}, rnd2(0.5f, 1.1f), greens[(int)rnd2(0, 2.99f)], r2);
                    if (rnd2(0, 1) < 0.5f) sceneRock(mb, {c.x + rnd2(-5, 5), 0, c.z + rnd2(-5, 5)}, rnd2(0.5f, 1.3f), {150, 140, 150, 255}, r2);
                }
                // low wooded hills on the horizon, lit warm by the setting sun
                ring(14, 80, 160, [&](Vector3 p) { sceneMountain(mb, p, rnd2(45, 80), rnd2(18, 34), {58, 104, 70, 255}, {86, 128, 76, 255}, r2); });
                break;
            }
            case TH_CITY: {
                const Color walls[] = {{96, 98, 112, 255}, {120, 104, 92, 255}, {84, 92, 118, 255}, {132, 128, 124, 255},
                                       {70, 74, 86, 255},  {110, 86, 96, 255}};
                const Color neon[] = {{255, 60, 160, 255}, {40, 230, 255, 255}, {255, 214, 60, 255}, {90, 240, 120, 255}, {180, 90, 255, 255}};
                for (auto &cell : tr.freeCells) {
                    Vector3 base = {cell.first * TILE, 0, cell.second * TILE};
                    // which side faces a road?
                    int nx = 0, nz = 0;
                    if (roadCell(cell.first + 1, cell.second)) nx = 1;
                    else if (roadCell(cell.first - 1, cell.second)) nx = -1;
                    else if (roadCell(cell.first, cell.second + 1)) nz = 1;
                    else if (roadCell(cell.first, cell.second - 1)) nz = -1;
                    bool front = nx || nz;
                    float w = rnd(9.f, 12.5f), d = rnd(9.f, 12.5f), h = front ? rnd(6.f, 18.f) : rnd(12.f, 32.f);
                    sceneBuilding(mb, base, w, d, h, walls[(int)rnd(0, 5.99f)], {44, 52, 72, 255}, r, th.night);
                    sceneRoof(mb, {base.x, h + 0.3f, base.z}, w, d, r2);
                    if (front)  // hydrants and bins along the pavement
                        for (int k = 0, n = (int)rnd2(1, 3.9f); k < n; k++) {
                            float along = rnd2(-4.5f, 4.5f);
                            Vector3 p = nx ? Vector3{base.x + nx * (w / 2 + 0.7f), 0, base.z + along} : Vector3{base.x + along, 0, base.z + nz * (d / 2 + 0.7f)};
                            sceneStreetProp(mb, p, r2);
                        }
                    if (front && rnd(0, 1) < 0.65f) {
                        Vector3 c = base;
                        float y = rnd(3.f, std::max(3.5f, h - 1.5f));
                        Color nc = neon[(int)rnd(0, 4.99f)];
                        if (nx) { c.x += nx * (w / 2 + 0.12f); c.y = y; sceneNeon(mb, c, {0.1f, 0.35f, rnd(1.5f, 3.2f)}, 0, nc); }
                        else { c.z += nz * (d / 2 + 0.12f); c.y = y; sceneNeon(mb, c, {rnd(1.5f, 3.2f), 0.35f, 0.1f}, 0, nc); }
                    }
                }
                ring(18, 60, 140, [&](Vector3 p) {
                    float w = rnd(14, 26), d = rnd(14, 26), h = rnd(30, 70);
                    sceneBuilding(mb, p, w, d, h, walls[(int)rnd(0, 5.99f)], {44, 52, 72, 255}, r, th.night);
                    sceneRoof(mb, {p.x, h + 0.3f, p.z}, w, d, r2);  // the masts' red lights dot the skyline
                });
                break;
            }
            case TH_TOUGE:
                ring(16, 70, 150, [&](Vector3 p) { sceneMountain(mb, p, rnd(40, 75), rnd(45, 95), {44, 66, 56, 255}, {70, 84, 92, 255}, r); });
                for (auto &cell : tr.freeCells) {  // a dark mountain forest with boulders
                    Vector3 c = {cell.first * TILE, 0, cell.second * TILE};
                    for (int k = 0, n = (int)rnd2(1, 3.9f); k < n; k++)
                        scenePine(mb, {c.x + rnd2(-5.5f, 5.5f), 0, c.z + rnd2(-5.5f, 5.5f)}, rnd2(5.f, 9.5f), {34, 70, 56, 255}, {0, 0, 0, 0}, r2);
                    for (int k = 0, n = (int)rnd2(0, 2.9f); k < n; k++)
                        sceneRock(mb, {c.x + rnd2(-5.5f, 5.5f), 0, c.z + rnd2(-5.5f, 5.5f)}, rnd2(0.7f, 1.9f), {104, 110, 118, 255}, r2);
                    if (rnd2(0, 1) < 0.6f) sceneBush(mb, {c.x + rnd2(-5, 5), 0, c.z + rnd2(-5, 5)}, rnd2(0.5f, 0.9f), {44, 86, 60, 255}, r2);
                }
                break;
            case TH_DESERT: {
                for (auto &cell : tr.freeCells) {
                    Vector3 c = {cell.first * TILE, 0, cell.second * TILE};
                    int n = (int)rnd(0, 3.6f);
                    for (int k = 0; k < n; k++) sceneCactus(mb, {c.x + rnd(-5.5f, 5.5f), 0, c.z + rnd(-5.5f, 5.5f)}, rnd(2.2f, 4.2f), r);
                    int m = (int)rnd(0, 2.5f);
                    for (int k = 0; k < m; k++) sceneRock(mb, {c.x + rnd(-5.5f, 5.5f), 0, c.z + rnd(-5.5f, 5.5f)}, rnd(0.6f, 1.8f), {196, 132, 92, 255}, r);
                }
                for (auto &cell : tr.freeCells)  // dry scrub
                    for (int k = 0, n = (int)rnd2(0, 3.5f); k < n; k++)
                        sceneBush(mb, {cell.first * TILE + rnd2(-5.5f, 5.5f), 0, cell.second * TILE + rnd2(-5.5f, 5.5f)}, rnd2(0.35f, 0.7f), {150, 150, 84, 255}, r2);
                {  // a line of telegraph poles off towards the horizon
                    float a = rnd2(0, 2 * PI), off = ext + 22;
                    Vector2 dir = {cosf(a + PI / 2), sinf(a + PI / 2)};
                    Vector2 c0 = {cxm + cosf(a) * off, czm + sinf(a) * off};
                    for (int k = -14; k <= 14; k++) {
                        Vector2 p = c0 + dir * (k * 14.f);
                        scenePole(mb, {p.x, 0, p.y}, -a, 7.f);
                    }
                }
                ring(14, 60, 150, [&](Vector3 p) {
                    float rad = rnd(20, 45), h = rnd(18, 40);
                    Color rock = {192, 108, 70, 255};
                    mb.cylinder({p.x, h / 2, p.z}, {0, 1, 0}, rad, h / 2, 9, rock, mixC(rock, WHITE, 0.1f), rad * 0.78f);
                });
                break;
            }
            case TH_SNOW: {
                for (auto &cell : tr.freeCells) {
                    Vector3 c = {cell.first * TILE, 0, cell.second * TILE};
                    int n = (int)rnd(1, 4.8f);
                    for (int k = 0; k < n; k++)
                        scenePine(mb, {c.x + rnd(-5.5f, 5.5f), 0, c.z + rnd(-5.5f, 5.5f)}, rnd(4.f, 8.5f), {44, 92, 74, 255}, {244, 248, 255, 255}, r);
                    if (rnd(0, 1) < 0.4f) sceneRock(mb, {c.x + rnd(-5, 5), 0, c.z + rnd(-5, 5)}, rnd(0.6f, 1.4f), {170, 176, 190, 255}, r);
                    for (int k = 0, n = (int)rnd2(0, 2.9f); k < n; k++)  // drifts and snowy shrubs
                        sceneBush(mb, {c.x + rnd2(-5.5f, 5.5f), 0, c.z + rnd2(-5.5f, 5.5f)}, rnd2(0.5f, 1.f), {226, 234, 246, 255}, r2);
                }
                ring(16, 70, 150, [&](Vector3 p) { sceneMountain(mb, p, rnd(40, 80), rnd(50, 110), {120, 130, 150, 255}, {246, 250, 255, 255}, r); });
                break;
            }
            default: break;
        }
        if (th.night)
            for (auto &L : tr.lamps) sceneLamp(mb, {L.p.x, 0, L.p.y}, L.toRoad, 5.2f);
        sc.mesh = mb.upload();
    }
    int key = g.set.traffic;
    if (sc.marksKey != key) buildMarks(sc, g);
    return sc;
}

// Road markings for street traffic: a double yellow centre line when traffic runs both ways,
// dashed white lane lines either way. A race with no traffic keeps the plain circuit look.
void Renderer::buildMarks(Scenery &sc, const Game &g) {
    if (sc.marks.vertexCount) UnloadMesh(sc.marks);
    sc.marks = Mesh{};
    sc.marksKey = g.set.traffic;
    if (g.set.traffic == TR_OFF) return;
    const Track &tr = g.tr;
    MeshBuf mb;
    const Color white = {226, 226, 222, 255}, yellow = {242, 192, 44, 255};
    auto strip = [&](float lat, float hw, Color col, bool dashed) {
        const float step = 0.75f;
        for (float s = 4.f; s < tr.length - 4.f; s += step) {
            if (dashed && fmodf(s, 4.5f) > 2.2f) continue;
            Vector2 t0 = tr.tangentAt(s), t1 = tr.tangentAt(s + step);
            Vector2 p0 = tr.pointAt(s) + rightOfDir(t0) * lat, p1 = tr.pointAt(s + step) + rightOfDir(t1) * lat;
            Vector2 n0 = rightOfDir(t0) * hw, n1 = rightOfDir(t1) * hw;
            mb.quad(V3(p0 - n0, 0.03f), V3(p0 + n0, 0.03f), V3(p1 + n1, 0.03f), V3(p1 - n1, 0.03f), col, {0, 1, 0});
        }
    };
    if (g.set.traffic == TR_TWOWAY) {
        strip(-0.14f, 0.055f, yellow, false);
        strip(0.14f, 0.055f, yellow, false);
    } else {
        strip(0, 0.06f, white, true);
    }
    strip(-3.3f * ROAD_K, 0.06f, white, true);
    strip(3.3f * ROAD_K, 0.06f, white, true);
    sc.marks = mb.upload();
}

// ------------------------------------------------------------------ camera
void Renderer::followCar(const Car &c, const Track &tr, float shake, float dt, bool snap) {
    float spd = c.speed();
    const ModelGeom &mg = cars[c.spec.model].g;
    float travel = spd > 3 && c.fwdSpeed() > 0 ? yawOf(c.v) : c.yaw;
    float want = c.yaw + wrapAngle(travel - c.yaw) * 0.4f;  // in a drift, look partly along the slide
    if (snap) camYaw = want;
    camYaw = wrapAngle(camYaw + wrapAngle(want - camYaw) * (1 - expf(-4.5f * dt)));
    float viewYaw = lookBack ? wrapAngle(camYaw + PI) : camYaw;
    Vector3 jit = {frand(-1, 1) * shake * 0.25f, frand(-1, 1) * shake * 0.2f, frand(-1, 1) * shake * 0.25f};

    if (camMode == CAM_HOOD && !lookBack) {
        Vector2 eye = c.p + fwdOf(c.yaw) * (mg.halfLen * 0.15f);
        float h = std::max(0.9f, mg.height * 0.92f);
        camPos = {eye.x, h, eye.y};
        Vector2 look = c.p + fwdOf(c.yaw) * 12.f;
        float wantFov = 70 + spd * 0.35f + (c.nitroOn ? 8.f : 0.f);
        fov = snap ? wantFov : approach(fov, wantFov, 4.f, dt);
        cam.position = Vector3Add(camPos, Vector3Scale(jit, 0.3f));
        cam.target = {look.x, h - 0.35f, look.y};
        cam.fovy = fov;
        return;
    }
    bool far = camMode == CAM_FAR;
    float back = (far ? 9.0f : 6.3f) + spd * (far ? 0.08f : 0.06f) + (c.nitroOn ? 1.2f : 0.f);
    float h = (far ? 3.6f : 2.5f) + spd * 0.016f;
    Vector2 b = c.p - fwdOf(viewYaw) * back;
    // keep the camera between the barriers so it never ends up inside a wall or a tree
    TrackPos tp = tr.project(b, c.hint);
    if (fabsf(tp.lat) > WALL - 1.2f) b = tp.c + rightOfDir(tp.t) * (signf(tp.lat) * (WALL - 1.2f));
    Vector3 wantPos = {b.x, h, b.y};
    if (snap) camPos = wantPos;
    camPos = Vector3Lerp(camPos, wantPos, 1 - expf(-10.f * dt));
    Vector2 look = c.p + fwdOf(viewYaw) * 3.5f;
    float wantFov = 60 + spd * 0.4f + (c.nitroOn ? 10.f : 0.f);
    fov = snap ? wantFov : approach(fov, wantFov, 4.f, dt);
    cam.position = Vector3Add(camPos, jit);
    cam.target = Vector3Add({look.x, 1.1f, look.y}, Vector3Scale(jit, 0.5f));
    cam.fovy = fov;
}

// ------------------------------------------------------------------ cars
void Renderer::drawCar(const Car &c, float t) const {
    const CarModel &cm = cars[c.spec.model];
    (void)t;
    if (cm.proc) {
        const ModelGeom &g = cm.g;
        Matrix place = MatrixMultiply(MatrixRotateY(c.yaw), MatrixTranslate(c.p.x, 0, c.p.y));
        Matrix body = MatrixMultiply(MatrixMultiply(MatrixRotateX(c.pitch), MatrixRotateZ(c.roll)), place);
        Material m = procMat;
        m.maps[MATERIAL_MAP_DIFFUSE].color = mulC(c.paint, c.tint);
        setGloss(0.9f);  // clear-coated paint
        if (cm.paint.vertexCount) DrawMesh(cm.paint, m, body);
        m.maps[MATERIAL_MAP_DIFFUSE].color = c.tint;
        setGloss(0.35f);  // glass, chrome and trim
        if (cm.detail.vertexCount) DrawMesh(cm.detail, m, body);
        setGloss(0);
        for (int w = 0; w < 4; w++) {
            bool front = w < 2;
            float x = (w % 2 ? -1.f : 1.f) * g.wheelX, z = front ? g.wheelZf : g.wheelZr;
            Matrix wm = MatrixRotateX(c.wheelSpin);
            if (front) wm = MatrixMultiply(wm, MatrixRotateY(-c.steerVis * 0.45f));
            wm = MatrixMultiply(wm, MatrixTranslate(x, g.wheelR, z));
            DrawMesh(cm.wheel, m, MatrixMultiply(wm, place));
        }
        m.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
        return;
    }
    bool bike = c.spec.model == M_BIKE;
    float lean = bike ? clampf(-c.yawRate * c.fwdSpeed() * 0.03f, -0.6f, 0.6f) : 0.f;
    Matrix place = MatrixMultiply(MatrixRotateY(c.yaw), MatrixTranslate(c.p.x, 0, c.p.y));
    Matrix body = MatrixMultiply(MatrixMultiply(MatrixRotateX(c.pitch), MatrixRotateZ(c.roll + lean)), place);
    Matrix chassis = MatrixMultiply(MatrixRotateZ(lean), place);
    Model m = cm.model;
    for (int k = 0; k < m.meshCount; k++) {
        Material mat = m.materials[m.meshMaterial[k]];
        Color keep = mat.maps[MATERIAL_MAP_DIFFUSE].color;
        mat.maps[MATERIAL_MAP_DIFFUSE].color = c.tint;
        int w = -1;
        for (int q = 0; q < cm.wheelCount; q++) if (cm.wheels[q] == k) w = q;
        if (w < 0) {
            setGloss(0.6f);  // a Kenney car is one mesh for paint, glass and trim: a lighter coat
            DrawMesh(m.meshes[k], mat, body);
            setGloss(0);
        } else {
            Vector3 wc = cm.wheelC[w];
            Matrix wm = MatrixTranslate(-wc.x, -wc.y, -wc.z);
            wm = MatrixMultiply(wm, MatrixRotateX(c.wheelSpin));
            if (cm.front[w]) wm = MatrixMultiply(wm, MatrixRotateY(-c.steerVis * 0.45f));
            wm = MatrixMultiply(wm, MatrixTranslate(wc.x, wc.y, wc.z));
            DrawMesh(m.meshes[k], mat, MatrixMultiply(wm, chassis));
        }
        mat.maps[MATERIAL_MAP_DIFFUSE].color = keep;
    }
}

void Renderer::drawShowroomCar(const Car &c, Vector3 eye) {
    Vector3 sun = Vector3Normalize({-0.45f, -0.7f, -0.55f});
    float sunCol[3] = {1.0f, 0.92f, 0.86f}, amb[3] = {0.50f, 0.46f, 0.66f}, fr[2] = {500.f, 900.f};
    SetShaderValue(lit, locSun, &sun, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locSunCol, sunCol, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locAmb, amb, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locFogRange, fr, SHADER_UNIFORM_VEC2);
    SetShaderValue(lit, locCam, &eye, SHADER_UNIFORM_VEC3);
    setLights(nullptr);
    float dry = 0;
    SetShaderValue(lit, locWet, &dry, SHADER_UNIFORM_FLOAT);
    skyUniforms(lit, locSkyHi, locSkyLo, {64, 156, 255, 255}, {150, 228, 255, 255});  // the menu's daylight sky
    drawCar(c, 0);
    theme = -1;  // the next race frame puts the track's light back
}

// ------------------------------------------------------------------ sky
void Renderer::drawSky(int sw, int sh) {
    DrawRectangleGradientV(0, 0, sw, sh, skyTop, skyLow);
    if (!night) return;
    static std::vector<Vector3> stars;  // azimuth, height (0 horizon .. 1 top), size
    if (stars.empty()) {
        std::mt19937 r(99);
        for (int i = 0; i < 220; i++)
            stars.push_back({std::uniform_real_distribution<float>(0, 2 * PI)(r), powf(std::uniform_real_distribution<float>(0.05f, 1)(r), 0.7f),
                             std::uniform_real_distribution<float>(0.6f, 1.8f)(r)});
    }
    float hfov = 2 * atanf(tanf(cam.fovy * DEG2RAD / 2) * sw / (float)sh);
    float horizon = sh * 0.52f;
    for (auto &s : stars) {
        float a = wrapAngle(s.x + camYaw);
        if (fabsf(a) > hfov / 2 + 0.05f) continue;
        float x = sw / 2.f + a / hfov * sw, y = horizon - s.y * horizon;
        float k = sh / 720.f;
        DrawRectangleV({x, y}, {s.z * k, s.z * k}, fadeC(WHITE, 0.35f + 0.45f * s.y));
    }
}

// ------------------------------------------------------------------ the frame
static void groundQuad(Vector2 a0, Vector2 a1, Vector2 b1, Vector2 b0, float y, Color c) {
    rlColor4ub(c.r, c.g, c.b, c.a);
    rlTexCoord2f(0, 0); rlVertex3f(a0.x, y, a0.y);
    rlTexCoord2f(0, 1); rlVertex3f(b0.x, y, b0.y);
    rlTexCoord2f(1, 1); rlVertex3f(b1.x, y, b1.y);
    rlTexCoord2f(1, 0); rlVertex3f(a1.x, y, a1.y);
}

// Phones have tall screens (1080 to 1440 lines) and modest GPUs. There the world is drawn at about 720 lines and
// scaled up, which cuts the pixel work by 2 to 4 times. The HUD and touch buttons are drawn after, at full resolution.
// The target needs a 24-bit depth buffer: 16 bits brings back z-fighting between the road and the ground.
bool Renderer::useWorldTarget(int sw, int sh) {
#if defined(PLATFORM_ANDROID)
    const int H = 720;
    if (worldFailed || sh <= H + 60) return false;
    int w = (int)lroundf(sw * (float)H / sh);
    if (world.id == 0 || world.texture.width != w || world.texture.height != H) {
        if (world.id) UnloadRenderTexture(world);
        world = LoadRenderTexture(w, H);
        GLint bits = 0;
        if (IsRenderTextureValid(world)) {
            rlEnableFramebuffer(world.id);
            glGetIntegerv(GL_DEPTH_BITS, &bits);
            rlDisableFramebuffer();
        }
        if (bits < 24) {
            TraceLog(LOG_WARNING, "RENDER: %d-bit depth in a render target, drawing at full resolution", (int)bits);
            if (world.id) UnloadRenderTexture(world);
            world = {};
            worldFailed = true;
            return false;
        }
        SetTextureFilter(world.texture, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(world.texture, TEXTURE_WRAP_CLAMP);
        TraceLog(LOG_INFO, "RENDER: world drawn at %dx%d for a %dx%d screen", w, H, sw, sh);
    }
    return true;
#else
    (void)sw; (void)sh;
    return false;
#endif
}

void Renderer::draw(const Game &g, bool lowDetail, float dt) {
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    bool scaled = useWorldTarget(sw, sh);
    if (scaled) {
        BeginTextureMode(world);
        ClearBackground(BLACK);
        sw = world.texture.width;
        sh = world.texture.height;
    }
    if (theme != g.tr.theme) setTheme(g.tr.theme);
    float wetNow = lowDetail ? 0.f : wet;  // low detail drops the wet-road glints (phones)
    SetShaderValue(lit, locWet, &wetNow, SHADER_UNIFORM_FLOAT);
    drawSky(sw, sh);
    SetShaderValue(lit, locCam, &cam.position, SHADER_UNIFORM_VEC3);
    setLights(&g);
    Scenery &sc = sceneFor(g);

    BeginMode3D(cam);
    const Track &tr = g.tr;
    Vector3 mid = {(tr.minX + tr.maxX) / 2, -0.08f, (tr.minZ + tr.maxZ) / 2};
    DrawModel(ground, mid, 1, WHITE);

    // Skip what is clearly behind or beside the camera: about half of the tiles, scenery and cars. Each one is a
    // draw call, and phone GL drivers are slow at those. The test is on the ground plane, with a wide margin.
    Vector2 eye = {cam.position.x, cam.position.z}, fwd = {cam.target.x - cam.position.x, cam.target.z - cam.position.z};
    float fl = len(fwd);
    fwd = fl > 1e-4f ? fwd * (1 / fl) : Vector2{0, 1};
    float halfTan = tanf(cam.fovy * DEG2RAD / 2) * sw / (float)sh;  // tangent of half the horizontal view
    auto inView = [&](Vector2 p, float radius) {
        Vector2 v = p - eye;
        float z = dot(v, fwd), x = fabsf(v.x * fwd.y - v.y * fwd.x);
        if (z < -radius) return false;
        return x <= std::max(z, 0.f) * halfTan + radius * 1.6f;
    };
    const float cellR = TILE * 0.75f + 3.f;  // a tile's half diagonal, plus tree overhang
    if (tr.theme == TH_DUSK || tr.theme == TH_TOUGE)
        for (auto &d : tr.decos) {
            int kind = tr.theme == TH_TOUGE && d.kind == D_TENTS ? D_FOREST : d.kind;
            if (lowDetail && kind == D_EMPTY) continue;
            if (!inView({d.cx * TILE, d.cz * TILE}, cellR)) continue;
            DrawModelEx(decos[kind], {d.cx * TILE, 0, d.cz * TILE}, {0, 1, 0}, d.rot, {TILE_SCALE, TILE_SCALE, TILE_SCALE}, WHITE);
        }
    procMat.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
    if (sc.mesh.vertexCount) DrawMesh(sc.mesh, procMat, MatrixIdentity());
    bool bare = cornerBare.meshCount && (tr.theme == TH_DESERT || tr.theme == TH_SNOW || tr.theme == TH_CITY);
    for (auto &t : tr.tiles) {
        if (!inView({t.cx * TILE, t.cz * TILE}, cellR)) continue;
        DrawModelEx(bare && t.type == T_CORNER ? cornerBare : tiles[t.type], {t.cx * TILE, 0, t.cz * TILE}, {0, 1, 0}, t.rot,
                    {TILE_SCALE, TILE_HEIGHT, TILE_SCALE}, WHITE);
    }
    for (auto &c : g.cars)
        if (inView(c.p, 4.f)) drawCar(c, g.t);

    // flat things on the road: markings, skid marks, then blob shadows (no depth writes, so they never fight)
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    if (sc.marks.vertexCount) DrawMesh(sc.marks, procMat, MatrixIdentity());
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    for (auto &s : g.skids) {
        float a = clampf(s.t / 3.f, 0, 1);
        groundQuad(s.a0, s.a1, s.b1, s.b0, 0.035f, {18, 16, 22, (unsigned char)(150 * a)});
    }
    rlEnd();
    rlSetTexture(blob.id);
    rlBegin(RL_QUADS);
    for (auto &c : g.cars) {
        const ModelGeom &mg = cars[c.spec.model].g;
        Vector2 f = fwdOf(c.yaw) * (mg.halfLen * 1.35f), r = rightOf(c.yaw) * (c.spec.model == M_BIKE ? 0.7f : mg.halfWid * 1.5f);
        groundQuad(c.p - f - r, c.p - f + r, c.p + f + r, c.p + f - r, 0.04f, WHITE);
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

    // snow falling around the camera
    if (tr.theme == TH_SNOW) {
        if (flakes.empty()) {
            std::mt19937 r(5);
            for (int i = 0; i < 520; i++)
                flakes.push_back({std::uniform_real_distribution<float>(-28, 28)(r), std::uniform_real_distribution<float>(0, 14)(r),
                                  std::uniform_real_distribution<float>(-28, 28)(r)});
        }
        Vector3 c0 = cam.position;
        for (size_t i = 0; i < flakes.size(); i++) {
            Vector3 &f = flakes[i];
            f.y -= dt * (1.6f + (i % 7) * 0.12f);
            f.x += sinf(g.t * 0.7f + i) * dt * 0.5f;
            if (f.y < 0) f.y += 14;
            Vector3 w = {c0.x + fmodf(f.x - c0.x + 2800.f, 56.f) - 28, f.y, c0.z + fmodf(f.z - c0.z + 2800.f, 56.f) - 28};
            DrawBillboard(cam, glow, w, 0.16f, {255, 255, 255, 210});
        }
    }

    // lights: additive glows
    BeginBlendMode(BLEND_ADDITIVE);
    for (auto &c : g.cars) {
        const ModelGeom &mg = cars[c.spec.model].g;
        Vector2 f = fwdOf(c.yaw), r = rightOf(c.yaw);
        bool bike = c.spec.model == M_BIKE;
        bool braking = c.brakeLight;
        Color tail = braking ? Color{255, 40, 40, 255} : Color{200, 20, 30, night ? (unsigned char)200 : (unsigned char)150};
        for (int k = bike ? 0 : -1; k <= (bike ? 0 : 1); k += 2) {
            Vector2 q = c.p + f * (mg.tailZ - 0.02f) + r * (mg.tailX * k);
            DrawBillboard(cam, glow, V3(q, mg.tailY), braking ? 0.9f : 0.5f, tail);
            if (night) {
                Vector2 h = c.p + f * (mg.headZ + 0.05f) + r * (mg.headX * k);
                DrawBillboard(cam, glow, V3(h, mg.headY), 0.9f, {255, 240, 200, 180});
            }
            if (bike) break;
        }
        if (c.nitroOn) {
            float fl = 0.8f + 0.4f * sinf(g.t * 60 + c.id);
            Vector2 q = c.p + f * (mg.tailZ - 0.18f);
            DrawBillboard(cam, glow, V3(q, 0.5f), 1.3f * fl, {80, 160, 255, 255});
            DrawBillboard(cam, glow, V3(c.p + f * (mg.tailZ - 0.48f), 0.5f), 0.9f * fl, {255, 140, 40, 255});
        }
        if (c.role == R_COP && !c.patrol) {
            bool ph = fmodf(g.t * 4 + c.id * 0.37f, 1.f) < 0.5f;
            Vector2 lp = c.p + r * 0.35f, rp = c.p - r * 0.35f;
            DrawBillboard(cam, glow, V3(lp, 1.6f), ph ? 2.2f : 0.7f, {255, 30, 40, 255});
            DrawBillboard(cam, glow, V3(rp, 1.6f), ph ? 0.7f : 2.2f, {40, 80, 255, 255});
        }
    }
    if (night) {
        Vector2 eye = {cam.position.x, cam.position.z};
        for (auto &L : tr.lamps) {
            Vector2 h = L.p + L.toRoad * 1.75f;
            if (dist(h, eye) > 130) continue;
            DrawBillboard(cam, glow, V3(h, 4.95f), 2.4f, theme == TH_CITY ? Color{255, 190, 120, 170} : Color{230, 226, 210, 150});
        }
    }
    EndBlendMode();
    // cop light bars (solid)
    for (auto &c : g.cars) {
        if (c.role != R_COP) continue;
        Vector2 r = rightOf(c.yaw), f = fwdOf(c.yaw);
        float y = c.spec.model == M_POLICE ? 1.27f : 1.45f;
        Vector2 at = c.p + f * (c.spec.model == M_POLICE ? -0.10f : 0.f);
        bool on = !c.patrol, ph = fmodf(g.t * 4 + c.id * 0.37f, 1.f) < 0.5f;
        DrawCube(V3(at + r * 0.2f, y), 0.3f, 0.1f, 0.16f, on && ph ? Color{255, 60, 60, 255} : Color{120, 20, 30, 255});
        DrawCube(V3(at - r * 0.2f, y), 0.3f, 0.1f, 0.16f, on && !ph ? Color{80, 120, 255, 255} : Color{20, 30, 120, 255});
    }
    EndMode3D();
    if (scaled) {
        EndTextureMode();
        DrawTexturePro(world.texture, {0, 0, (float)sw, -(float)sh}, {0, 0, (float)GetScreenWidth(), (float)GetScreenHeight()}, {0, 0}, 0, WHITE);
    }
}
