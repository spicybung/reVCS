// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

struct CDebugRender {
    bool enabled = false;
    bool comedyControls = false;
    bool hud = true, buildings = true, bigBuildings = true, objects = true;
    bool vehicles = true, boats = true, peds = true, water = true, roads = true, fading = true;
    bool wheelsOnly = false, trails = true, frameLimiter = true, vsync = true;
    bool backfaceCulling = false, alphaTest = true;
    int maxFPS = 30, brightness = 256;
    float timeScale = 1.f;

    bool freeCam = false, mouseCam = true, cameraInfo = false;
    bool pedPaths = false, carPaths = false, carLinks = false;
    bool collisionLines = false, collisionPolys = false;
    bool version = false, timebars = false, memory = false, showDebug = false;
    bool syncChanged = false, limitChanged = false, brightnessChanged = false;
    bool cullingChanged = false, alphaChanged = false, trailsChanged = false;
};

inline CDebugRender DebugRender;
