// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/peds/Swimming.h"
#include "src/core/Water.h"
#include "src/peds/PedDamage.h"
#include "src/peds/PlayerPed.h"
#include "src/weapons/WeaponAttachment.h"

bool OffsetPedPose(const CModelFile& model,float lift,
    std::vector<CModelPoint>& points,std::vector<std::array<float,16>>* frames,
    CAnimationTransition* transition,std::string& error);

inline bool SampleSurfaceSwimmingPose(CPedAnimations& animation,
    const CModelFile& model,const CCharacterWaterState& water,
    bool alive,float presentationSeconds,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true) {
    if(!water.active||(water.diving&&alive&&!water.drowning))return false;
    blend.upperActive=false;blend.weaponAiming=false;blend.weaponAimBlend=0;
    blend.weaponAimDirectionValid=false;
    blend.weaponAimWasActive=false;
    blend.hasWeaponModelTarget=false;
    const float seconds=std::isfinite(water.surfaceAnimationTime)?
        std::max(0.f,water.surfaceAnimationTime):0.f;
    if(!alive||water.drowning) {
        // # A fatal hit can arrive between the movement tick and this draw. Only inherit time from DROWN itself, never from the previous swim stroke.
        const float time=water.surfaceAnimationId==DrowningAnimationId?seconds:0;
        return animation.sampleDeathAnimation(model,DrowningAnimationId,time,points,error,
            &blend.boneFrames,skinGeometry,&blend.poseTransition,4.0f,1.0f,presentationSeconds);
    }
    int32_t id=water.surfaceAnimationId>=250&&water.surfaceAnimationId<=262?water.surfaceAnimationId:250;
    // # The PSP and PS2 banks share these tracks. A speed-state change inside the same stroke must not start a second transition from a frozen arm.
    if(id==252)id=251;
    if(id==255)id=254;
    if(id==262)id=250;
    const auto motion=id==250?ePedMotion::SwimIdle:
        id==253?ePedMotion::SwimFast:ePedMotion::Swim;
    const bool climbing=water.exitSupported&&id>=257&&id<=260;
    if(!animation.sampleRetailAnimationId(model,id,seconds,points,error,60,
        &blend.boneFrames,motion,-1,1,skinGeometry,&blend.poseTransition,
        4.f,climbing?0xd8:-1,presentationSeconds,true))return false;
    if(!climbing)return true;
    const float rise=VcsSwimClimbRise(id,seconds)*VcsSwimClimbHeight;
    return OffsetPedPose(model,-rise,points,&blend.boneFrames,&blend.poseTransition,error);
}

inline void CaptureSwimmingLimbs(CCharacterWaterState& water,
    const CModelFile& model,const std::vector<std::array<float,16>>& frames,
    const std::array<float,16>& worldFrame) {
    auto& state=water.particles;
    state.limbSampleMask=0;
    if(!water.active||water.diving||water.underwater)return;
    // # SLUS-21590 0x1F4078 uses CPed nodes 5,6,9,10. Native 0x3A8270 maps those nodes to these hand/foot skin identifiers.
    constexpr std::array<uint32_t,4> bones{34,24,43,53};
    for(unsigned index=0;index<bones.size();++index) {
        CVector point;
        if(!PoseBoneWorldPoint(model,frames,bones[index],worldFrame,point))continue;
        state.limbPositions[index]={point.x,point.y,point.z};
        state.limbSampleMask|=uint8_t(1u<<index);
    }
}
