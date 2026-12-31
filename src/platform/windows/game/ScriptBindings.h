// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/platform/windows/game/scripts/Audio.h"
#include "src/platform/windows/game/scripts/Characters.h"
#include "src/platform/windows/game/scripts/World.h"
#include "src/platform/windows/game/scripts/Vehicles.h"
#include "src/platform/windows/game/scripts/Session.h"

// # Bind the script commands that need the active window, loaded models or sound devices.
static bool prepareVcsScripts(HWND hwnd, bool foreground, CScriptWorld& environment) {
    revcs::bindScriptHost({
        environment, gRuntime, gDtzArchive, gMissionVm.vcs,
        gMissionVm, gMissionProgram, gNativeCutscene,
        gNativeVehicles, gNativePedestrians, gMissionCharacterAssets,
        gPlayerAnimation, gPedestrianAnimation,
        gPlayerBlend, gPedestrianBlends, gMissionCharacterBlends
    });
    bindVcsPlayerModels(environment);
    if (!bindVcsWorldStreaming(hwnd, environment)) return false;
    bindVcsCharacterState(environment);
    bindVcsVehicleCamera(environment);
    bindVcsEmpireBuildings(environment);
    bindVcsCharacterAssets(environment);
    bindVcsMissionAudio(environment);
    bindVcsObjectModels(environment);
    bindVcsCharacterPose(environment);
    if (!bindVcsBuildingSwaps(hwnd, environment)) return false;
    bindVcsWorldEffects(environment);
    bindVcsObjectCollision(environment);
    updateVcsMissionPad(hwnd, foreground, environment);
    bindVcsWorldQueries(environment);
    bindVcsVehicleQueries(environment);
    bindVcsCharacterQueries(environment);
    bindVcsVehicleTasks(environment);
    bindVcsCharacterHitSpheres(environment);
    bindVcsVehicleTraffic(environment);
    bindVcsMissionState(environment);
    return true;
}
