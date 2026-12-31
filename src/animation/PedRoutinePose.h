// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/peds/PedRoutine.h"
#include "src/peds/PlayerPed.h"

inline bool SamplePedRoutinePose(CPedAnimations& animation,
    const CModelFile& model,const CPedRoutineState& routine,bool vcs,
    float presentationSeconds,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true) {
    int32_t id=PedRoutineAnimation(routine,vcs);
    float time=PedRoutineAnimationTime(routine);
    if(routine.attractorWaiting&&routine.attractorSitDown>0&&routine.attractorStandUp>0) {
        using Routine=CPedRoutineState;
        const float elapsed=std::max(0.f,routine.attractorSitDown+Routine::benchIdleSeconds+
            routine.attractorStandUp-routine.attractorTime);
        if(elapsed<routine.attractorSitDown) {
            id=Routine::seatDownAnimation(vcs);
            time=elapsed;
        } else if(routine.attractorTime>routine.attractorStandUp) {
            id=Routine::seatIdleAnimation(vcs);
            time=elapsed-routine.attractorSitDown;
        } else {
            id=Routine::seatUpAnimation(vcs);
            time=std::max(0.f,routine.attractorStandUp-routine.attractorTime);
        }
    }
    if(id<0)return false;
    const float duration=animation.retailAnimationDuration(id,0);
    if(!std::isfinite(duration)||duration<=0)return false;
    blend.upperActive=false;blend.weaponAiming=false;blend.weaponAimBlend=0;
    blend.weaponAimDirectionValid=false;
    return animation.sampleRetailAnimationId(model,id,time,
        points,error,0,&blend.boneFrames,ePedMotion::Idle,-1,1,skinGeometry,
        &blend.poseTransition,routine.phase==ePedRoutinePhase::CrossRoadLook||
            routine.fleeRecoveryWalking?8.0f:4.0f,
        -1,presentationSeconds,false,false,&blend);
}
