// 3D drawing: lit Kenney models, dusk sky and fog, chase camera, skid marks, smoke, cop lights.
#pragma once
#include "game.hpp"

struct CarModel {
    Model model{};
    int wheels[4] = {-1, -1, -1, -1};
    Vector3 wheelC[4]{};
    bool front[4] = {};
    int wheelCount = 0;
};

struct Renderer {
    Model tiles[3]{}, decos[3]{};
    CarModel cars[M_COUNT];
    Model ground{};
    Shader lit{};
    Texture2D smoke{}, glow{}, blob{}, atlas{};
    int locSun = -1, locSunCol = -1, locAmb = -1, locFog = -1, locCam = -1, locFogRange = -1;

    Camera3D cam{};
    float camYaw = 0, fov = 62;
    Vector3 camPos{0, 5, 0};

    bool load();
    void unload();
    void followCar(const Car &c, const Track &tr, float shake, float dt, bool snap);
    void draw(const Game &g, bool lowDetail);
    void drawCar(const Car &c, float t) const;
};
