// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <map>
#include <vector>

struct CAnimationBlendState;
class CCutsceneMgr;
class CDtzArchive;
struct CScriptWorld;
class CTheScripts;
struct CRunningScript;
struct CTrafficActor;
class CPedAnimations;
struct CGameModel;
struct CGame;

namespace revcs {

// # The game owns the objects used by these callbacks.
struct ScriptHost {
    CScriptWorld& environment;
    CGame& runtime;
    CDtzArchive& archive;
    bool vcs;
    CRunningScript& mission;
    CTheScripts& program;
    CCutsceneMgr& cutscene;
    std::vector<CTrafficActor>& vehicles;
    std::vector<CTrafficActor>& pedestrians;
    std::map<int32_t, CGameModel>& missionAssets;
    CPedAnimations& playerAnimation;
    CPedAnimations& pedestrianAnimation;
    CAnimationBlendState& playerBlend;
    std::vector<CAnimationBlendState>& pedestrianBlends;
    std::map<int32_t, CAnimationBlendState>& missionBlends;
};

void bindWorldCommands(const ScriptHost& host);
void bindVehicleCommands(const ScriptHost& host);
void bindScriptHost(const ScriptHost& host);

}
