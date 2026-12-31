// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "RunningScript.h"
#include "src/streaming/World.h"
#include <algorithm>
#include <cmath>

inline void ApplyScriptCamera(CScriptWorld::ScriptCamera& camera,
    uint32_t now,const CVector& previousEye,const CVector& previousTarget,
    CVector& eye,CVector& target) {
    const CVector destination{camera.x,camera.y,camera.z};
    const CVector destinationTarget{camera.targetX,camera.targetY,camera.targetZ};
    if(camera.cutsceneOwned||!camera.transitioning||camera.interpolationMilliseconds<=0) {
        camera.transitioning=false;camera.transitionPending=false;
        eye=destination;target=destinationTarget;return;
    }
    if(camera.transitionPending) {
        camera.previousX=previousEye.x;camera.previousY=previousEye.y;camera.previousZ=previousEye.z;
        camera.previousTargetX=previousTarget.x;camera.previousTargetY=previousTarget.y;
        camera.previousTargetZ=previousTarget.z;
        camera.transitionStartedAt=now;camera.transitionPending=false;
    }
    const auto elapsed=uint32_t(now-camera.transitionStartedAt);
    float weight=1;
    if(elapsed>=uint32_t(camera.interpolationMilliseconds))camera.transitioning=false;
    else {
        const float progress=float(elapsed)/camera.interpolationMilliseconds;
        const float stop=std::clamp(camera.interpolationWeight,0.0f,1.0f);
        const float catchUp=stop>=1?0:std::clamp((progress-stop)/(1-stop),0.0f,1.0f);
        weight=0.5f-0.5f*std::cos(catchUp*3.14159265358979323846f);
    }
    const auto blend=[&](float from,float to){return from+(to-from)*weight;};
    eye={blend(camera.previousX,destination.x),blend(camera.previousY,destination.y),
        blend(camera.previousZ,destination.z)};
    target={blend(camera.previousTargetX,destinationTarget.x),blend(camera.previousTargetY,destinationTarget.y),
        blend(camera.previousTargetZ,destinationTarget.z)};
}
