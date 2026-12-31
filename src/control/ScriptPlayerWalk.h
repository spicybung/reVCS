// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

struct CScriptPlayerNavigation {
    bool seekNodes=false;
    bool localAvoidanceSolver=false;
    bool alternateObstructionHandling=false;
    uint32_t seekNode=UINT32_MAX;
    uint32_t seekWaitUntil=0;
    uint32_t seekRouteCursor=0;
    std::vector<uint32_t> seekRoute;
    std::array<float,2> seekDestination{};

    void clearRoute() {
        seekNode=UINT32_MAX;
        seekWaitUntil=0;
        seekRouteCursor=0;
        seekRoute.clear();
        seekDestination={};
    }
    template<class Archive> void saveState(Archive& archive) {
        archive(seekNodes,localAvoidanceSolver,alternateObstructionHandling,
            seekNode,seekWaitUntil,seekRouteCursor,seekRoute,seekDestination);
    }
};

inline bool ValidScriptPlayerNavigation(const CScriptPlayerNavigation& navigation) {
    return navigation.seekRoute.size()<=65536&&navigation.seekRouteCursor<=navigation.seekRoute.size()&&
        std::isfinite(navigation.seekDestination[0])&&std::isfinite(navigation.seekDestination[1]);
}

enum class eScriptPlayerMoveMode : uint8_t { Walk=2, Run=4, Sprint=5 };

struct CScriptPlayerWalkTask {
    bool active=false,completed=false;
    float targetX=0,targetY=0,targetZ=0;
    float radius=.5f;
    eScriptPlayerMoveMode moveMode=eScriptPlayerMoveMode::Walk;

    void clear() { *this={}; }
    template<class Archive> void saveState(Archive& archive) {
        archive(active,completed,targetX,targetY,targetZ,radius);
    }
};

inline bool ValidScriptPlayerWalkTask(const CScriptPlayerWalkTask& task) {
    const bool validMode=task.moveMode==eScriptPlayerMoveMode::Walk||
        task.moveMode==eScriptPlayerMoveMode::Run||task.moveMode==eScriptPlayerMoveMode::Sprint;
    return validMode&&!(task.active&&task.completed)&&
        (task.moveMode==eScriptPlayerMoveMode::Walk||task.active||task.completed)&&
        std::isfinite(task.targetX)&&std::isfinite(task.targetY)&&
        std::isfinite(task.targetZ)&&std::isfinite(task.radius)&&task.radius==.5f;
}

inline bool ScriptPlayerWalkArrived(const CScriptPlayerWalkTask& task,float x,float y) {
    return std::hypot(task.targetX-x,task.targetY-y)<=task.radius;
}
