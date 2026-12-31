// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "TheScripts.h"
#include "src/control/scm/ScriptFile.h"
#include <cmath>

inline bool CaptureIntroRestartPoint(CScriptWorld& world,
    bool martinezMeeting) {
    if (!world.introMissionProtected || world.introMissionRestartQueued ||
        world.introRestartMartinezCaptured || world.health <= 0 || world.playerArrested ||
        !std::isfinite(world.x) || !std::isfinite(world.y) ||
        !std::isfinite(world.z) || !std::isfinite(world.heading) ||
        std::hypot(world.x,world.y) < 1.0f) return false;
    if (martinezMeeting || !world.introRestartPositionValid) {
        world.introRestartPosition = {world.x,world.y,world.z};
        world.introRestartHeading = world.heading;
        world.introRestartPositionValid = true;
        world.introRestartMartinezCaptured = martinezMeeting;
        return true;
    }
    return false;
}

inline int32_t FindIntroMissionSlot(const CScriptFile& script, bool vcs) {
    for (size_t index = 0; index < script.missions().size(); ++index) {
        const auto& mission = script.missions()[index];
        if (mission.textTable == "JER_A1") return int32_t(index);
    }
    return -1;
}

inline void ConfigureIntroMission(CScriptWorld& world,
    const CScriptFile& script, bool vcs, bool playGame) {
    world.introMissionSlot = FindIntroMissionSlot(script, vcs);
    world.introMissionProtected = playGame && world.introMissionSlot >= 0;
    world.introMissionRestartQueued = false;
    world.introRestartPosition = {};
    world.introRestartHeading = 0;
    world.introRestartPositionValid = false;
    world.introRestartMartinezCaptured = false;
    CaptureIntroRestartPoint(world,false);
}

inline bool IntroPagerCheckpointEligible(const CScriptWorld& world,
    int activeMissionSlot,bool vcs,bool alreadyCaptured) {
    return !alreadyCaptured&&world.introMissionProtected&&
        !world.introMissionRestartQueued&&world.health>0&&
        activeMissionSlot==world.introMissionSlot&&world.introMissionSlot>=0&&
        world.cutscene.name=="JERA1"&&world.cutscene.playing&&
        world.cutscene.elapsedMilliseconds<=1000u&&
        std::isfinite(world.x)&&std::isfinite(world.y)&&std::isfinite(world.z);
}

inline bool HoldIntroMissionForRestart(CScriptWorld& world,
    const CTheScripts& program, const CRunningScript& mission,
    const CScriptFile& script) {
    const int32_t active = program.activeMission();
    if (active >= 0 && size_t(active) < script.missions().size() &&
        script.missions()[size_t(active)].textTable == "JER_A1") {
        // The retail mission table is authoritative after a checkpoint load or a mission selection.
        world.introMissionSlot = active;
        world.introMissionProtected = true;
    }
    if (!world.introMissionProtected && !world.introMissionRestartQueued) return false;
    if (active > world.introMissionSlot || world.passedMissions.count("JER_A01") ||
        (mission.missionSlot == world.introMissionSlot &&
            mission.missionOutcome == eMissionOutcome::Passed)) {
        world.introMissionProtected = false;
        world.introMissionRestartQueued = false;
        return false;
    }
    if (world.introMissionRestartQueued) return true;
    if (mission.missionSlot == world.introMissionSlot && world.cutscene.name == "JERA1" &&
        world.cutscene.playing && world.cutscene.elapsedMilliseconds <= 1000)
        CaptureIntroRestartPoint(world,true);
    else if (!world.introRestartPositionValid)
        CaptureIntroRestartPoint(world,false);
    if (world.health <= 0 || world.playerArrested || world.criticalMissionRestartRequested)
        world.introMissionRestartQueued = true;
    return world.introMissionRestartQueued;
}

void AdvanceIntroRestartClock(CScriptWorld& world,
    bool vcs,uint32_t elapsedMilliseconds,eVcsOpcodePlatform platform=eVcsOpcodePlatform::Ps2);
