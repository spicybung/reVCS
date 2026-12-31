// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "debugmenu.h"
#include "DebugRender.h"
#include <vector>

struct CGame;
struct CScriptWorld;
class CDtzArchive;
class CScriptFile;
class CTheScripts;
struct CRunningScript;
struct CCamera;
struct CTrafficActor;
struct CGameModel;

struct CDebugGame {
    CGame& runtime;
    CScriptWorld& world;
    CDtzArchive& archive;
    CScriptFile& script;
    CTheScripts& program;
    CRunningScript& mission;
    CCamera& camera;
    std::vector<CTrafficActor>& vehicles;
    std::vector<CTrafficActor>& pedestrians;
    std::vector<CGameModel>& vehicleAssets;
    float &x, &y, &z, &heading;
    bool active;
};

void AddGameOptions(CDebugMenu& menu, CDebugGame& game);
void AddDebugOptions(CDebugMenu& menu, CDebugGame& game);
void DrawDebugInfo(CDebugGame& game);
void UpdateDebugCamera(CCamera& camera);
