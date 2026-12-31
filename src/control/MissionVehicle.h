// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class CDtzArchive;
struct CScriptWorld;
struct CVector;
struct CTrafficActor;
struct CGame;

namespace revcs {

// # The live game creates the car before its driver. A restored traffic actor can already have one.
enum class VehicleSpawn { Create, Synchronize };

struct MissionVehicles {
    CGame& runtime;
    CScriptWorld& environment;
    std::vector<CTrafficActor>& actors;
    const CDtzArchive& archive;
    const CVector& player;
    bool vcs;
    VehicleSpawn spawn;
    std::function<bool(uint32_t, std::string&)> loadModel;
    std::function<void(size_t)> spaceCleared;

    bool construct(int32_t handle, std::string& error);
};

}
