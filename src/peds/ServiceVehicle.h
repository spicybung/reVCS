// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/RunningScript.h"
#include "src/core/Game.h"

struct CServiceVehicleAutopilot {
    CScriptWorld::VehicleScriptState task;
    eServiceRole role=eServiceRole::Civilian;
    float arrivalRadius=3;
    bool arrived=false;
    int32_t incidentHandle=-1;
    uint64_t incidentVehicleIdentity=0;
    uint64_t incidentPedIdentity=0;
};

int SpawnVcsServiceVehicle(CGame& runtime,
    const CWorld& world,const CPathFind& paths,
    const std::vector<CTrafficActor>& pedestrians,
    std::vector<CTrafficActor>& cars,const CVector& player,
    const CVector& destination,eServiceRole role,
    uint32_t modelId,uint32_t driverModelId,float arrivalRadius);

bool RetargetVcsServiceVehicle(CGame& runtime,
    std::vector<CTrafficActor>& cars,size_t slot,
    const CVector& destination);

void CancelVcsServiceVehicle(CGame& runtime,
    std::vector<CTrafficActor>& cars,size_t slot);

void DispatchVcsFireEngine(CGame& runtime,
    const CWorld& world,const CPathFind& paths,
    const std::vector<CTrafficActor>& pedestrians,
    std::vector<CTrafficActor>& cars,const CVector& player);

void DispatchVcsAmbulance(CGame& runtime,
    const CWorld& world,const CPathFind& paths,
    const std::vector<CTrafficActor>& pedestrians,
    std::vector<CTrafficActor>& cars,const CVector& player);
