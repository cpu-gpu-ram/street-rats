// 3D drawing: lit Kenney models and the built (procedural) cars and scenery, each track's sky, fog
// and light, street lamps and headlights at night, chase cameras, skid marks, smoke, cop lights.
#pragma once
#include "game.hpp"
#include "meshgen.hpp"

#include <map>

struct CarModel {
    bool proc = false;
    // Kenney model
    Model model{};
    int wheels[4] = {-1, -1, -1, -1};
    Vector3 wheelC[4]{};
    bool front[4] = {};
    int wheelCount = 0;
    // built model
    Mesh paint{}, detail{}, wheel{};
    ModelGeom g;
};

struct Scenery {  // everything static a track adds to the Kenney tiles
    Mesh mesh{}, marks{};
    int marksKey = -1;
    bool built = false;
};

enum CamMode { CAM_CHASE, CAM_FAR, CAM_HOOD, CAM_COUNT };

struct Renderer {
    Model tiles[3]{}, decos[3]{};
    Model cornerBare{};  // the corner tile without its little forest, for the desert, snow and city
    CarModel cars[M_COUNT];
    Model ground{};
    Shader lit{};
    Material procMat{};
    Texture2D smoke{}, glow{}, blob{}, atlas{};
    int locSun = -1, locSunCol = -1, locAmb = -1, locFog = -1, locCam = -1, locFogRange = -1;
    int locNumL = -1, locLPos = -1, locLCol = -1, locNumS = -1, locSPos = -1, locSDir = -1, locSCol = -1;
    int locGloss = -1, locWet = -1, locSkyHi = -1, locSkyLo = -1;
    std::map<int, Scenery> scenery;
    int theme = -1;
    Color skyTop{}, skyLow{};
    bool night = false;
    float wet = 0;  // how wet the road looks on this track (0 dry .. 1 soaked)
    void setGloss(float k) const;

    Camera3D cam{};
    float camYaw = 0, fov = 62;
    Vector3 camPos{0, 5, 0};
    int camMode = CAM_CHASE;
    bool lookBack = false;

    // weather (snow): flakes in a box around the camera
    std::vector<Vector3> flakes;

    bool load();
    void unload();
    void setTheme(int themeId);
    void followCar(const Car &c, const Track &tr, float shake, float dt, bool snap);
    void draw(const Game &g, bool lowDetail, float dt = 1 / 60.f);
    void drawCar(const Car &c, float t) const;
    void drawShowroomCar(const Car &c, Vector3 camPos);  // lit for the car-select screen
    void setLights(const Game *g);                       // null: no lamps, no headlights
    void drawSky(int sw, int sh);
    bool useWorldTarget(int sw, int sh);  // Android: world drawn at ~720 lines, see render.cpp
    RenderTexture2D world{};
    bool worldFailed = false;

  private:
    Scenery &sceneFor(const Game &g);
    void buildMarks(Scenery &sc, const Game &g);
};
