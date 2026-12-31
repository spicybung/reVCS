// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/core/Game.h"
#include <string>

struct CScriptWorld;
size_t MissionVehicleSlot(const CGame& runtime,
    const std::vector<CTrafficActor>& vehicles,CScriptWorld& environment,
    const CVector& player);
void RemoveMissionVehicle(CGame& runtime,
    std::vector<CTrafficActor>& vehicles,CScriptWorld& environment,int32_t handle);
void ClearMissionVehicleSpace(CGame& runtime,
    std::vector<CTrafficActor>& vehicles,CScriptWorld& environment,
    const CWorld& world,int32_t handle);
bool JoinMissionCarWithRoad(const CPathFind& paths,CTrafficActor& actor);
void ApplyMissionVehicleAutopilot(CGame& runtime,
    std::vector<CTrafficActor>& vehicles,CScriptWorld& environment,
    const CPathFind& paths);
void ClearMissionArea(CGame& runtime,
    std::vector<CTrafficActor>& vehicles,
    std::vector<CTrafficActor>& pedestrians,
    CScriptWorld& environment,const std::array<float,6>& bounds,bool cars);
void ClearMissionRadius(CGame& runtime,
    std::vector<CTrafficActor>& vehicles,
    std::vector<CTrafficActor>& pedestrians,
    CScriptWorld& environment,const CVector& center,float radius);
void CaptureMissionWeapons(const CGame& runtime,CScriptWorld& environment);
bool ApplyMissionWeapons(CGame& runtime,CScriptWorld& environment,
    std::string& error,bool vcs=true);

bool CaptureMissionCrouches(const CGame& runtime,CScriptWorld& captured);

void CleanupVcsMissionActors(CScriptWorld& world);
