// Procedural low-poly meshes in the style of the Kenney kit: flat-shaded triangles with vertex
// colours. The new cars, the civilian traffic, the police interceptor and the scenery of the new
// tracks are all built here at start-up, so they need no asset files.
//
// Vertex alpha below 255 marks self-lit parts (lights, lit windows, neon): the shader blends those
// toward their own colour instead of shading them.
#pragma once
#include "common.hpp"

#include <functional>

static const Color MG_GLASS = {48, 60, 86, 255};
static const Color MG_TRIM = {34, 34, 40, 255};
static const Color MG_TYRE = {40, 40, 46, 255};
static const Color MG_CHROME = {190, 192, 200, 255};
static const Color MG_PLATE = {232, 230, 214, 255};
static const Color MG_HEAD = {255, 246, 220, 0};  // alpha 0: fully self-lit
static const Color MG_TAIL = {255, 40, 52, 0};

struct MeshBuf {
    std::vector<Vector3> p, n;
    std::vector<Color> c;

    // one flat triangle, wound so its normal faces the 'want' direction
    void tri(Vector3 a, Vector3 b, Vector3 c, Color col, Vector3 want);
    void quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col, Vector3 want);
    // box: centre, half sizes, then rotated by roll (Z), pitch (X) and yaw (Y)
    void box(Vector3 c, Vector3 h, Color col, float yaw = 0, float pitch = 0, float roll = 0);
    // cylinder or frustum along an axis; r2 < 0 means the same radius at both ends
    void cylinder(Vector3 c, Vector3 axis, float r, float halfLen, int segs, Color side, Color cap, float r2 = -1, bool caps = true);
    void append(const MeshBuf &o, Matrix m, Color tint = WHITE);
    Mesh upload() const;  // empty buffers give a mesh with vertexCount 0
    size_t size() const { return p.size(); }
};

// Physical layout of a car model: shared by physics (collision size), effects (skids) and drawing.
struct ModelGeom {
    float halfLen = 1.4f, halfWid = 0.75f, height = 1.3f;
    float wheelR = 0.3f, wheelX = 0.55f, wheelZf = 0.86f, wheelZr = -0.66f;
    float tailZ = -1.42f, tailX = 0.5f, tailY = 0.75f;  // brake-light glows
    float headZ = 1.4f, headX = 0.5f, headY = 0.6f;     // headlight beams
};

// A procedural car: the paint part is drawn with the car's paint colour, the detail part as is.
struct ProcCar {
    MeshBuf paint, detail, wheel;
    ModelGeom g;
    Color paintCol = WHITE;
};

bool isProcModel(int model);
ProcCar buildCar(int model);          // model is a ModelId from car.hpp
const ModelGeom &modelGeom(int model);
Color defaultPaint(int model);       // the factory colour of a built model (white for the Kenney ones)

// scenery pieces, built around the origin (x/z ground plane, y up)
void sceneBuilding(MeshBuf &mb, Vector3 base, float w, float d, float h, Color wall, Color window, std::mt19937 &r, bool night);
void sceneCactus(MeshBuf &mb, Vector3 base, float h, std::mt19937 &r);
void sceneRock(MeshBuf &mb, Vector3 base, float size, Color col, std::mt19937 &r);
void scenePine(MeshBuf &mb, Vector3 base, float h, Color leaves, Color snow, std::mt19937 &r);
void sceneLamp(MeshBuf &mb, Vector3 base, Vector2 toRoad, float h);
void sceneMountain(MeshBuf &mb, Vector3 base, float radius, float h, Color rock, Color cap, std::mt19937 &r);
void sceneNeon(MeshBuf &mb, Vector3 c, Vector3 h, float yaw, Color col);
void sceneBush(MeshBuf &mb, Vector3 base, float size, Color leaves, std::mt19937 &r);
void sceneRoof(MeshBuf &mb, Vector3 top, float w, float d, std::mt19937 &r);
void sceneStreetProp(MeshBuf &mb, Vector3 base, std::mt19937 &r);
void scenePole(MeshBuf &mb, Vector3 base, float yaw, float h);
