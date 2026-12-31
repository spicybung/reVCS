// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Camera.h"
#include "PedDamage.h"
#include "src/animation/PlayerReactions.h"
#include "src/core/Water.h"
#include "src/world/WaterDepth.h"
#include <cmath>

// # Swimming at the surface uses a separate set of animations.
inline ePedMotion VcsPedWaterMotion(bool vcs,
    const CCharacterWaterState& water, float movementSpeed) {
    if (water.drowning) return ePedMotion::Drown;
    if ((water.surfaceAnimationId>=251&&water.surfaceAnimationId<=261)||
        (std::isfinite(movementSpeed) && movementSpeed > 0.01f))
        return water.surfaceAnimationId==253?ePedMotion::SwimFast:
            ePedMotion::Swim;
    return ePedMotion::SwimIdle;
}

// # Group 60 has the same lengths on PSP and PS2. Keep native timing while the animation archive is unavailable, including the zero-motion launch.
inline float VcsSwimDuration(const CPlayerReactionBindings& animation,int32_t id) {
    if(id<250||id>262)return 0;
    const float decoded=animation.duration?animation.duration(id,60):0;
    if(std::isfinite(decoded)&&decoded>=1.0f/30.0f)return decoded;
    constexpr uint8_t frames[]={40,41,41,25,40,40,15,30,20,12,16,11,40};
    return float(frames[id-250])/30.0f;
}

inline float StepPedSurfaceSwimming(CCharacterWaterState& water,
    uint8_t movementState,float seconds,const CPlayerReactionBindings& animation,
    float movementAmount=1.0f,bool alive=true,float strokeRate=1.f) {
    if(!std::isfinite(seconds)||seconds<=0)return 0;
    float remaining=std::min(seconds,.1f);
    auto& id=water.surfaceAnimationId;
    auto& time=water.surfaceAnimationTime;
    if(!std::isfinite(time)||time<0)time=0;
    if(!alive||water.drowning) {
        if(id!=DrowningAnimationId)time=0;
        id=DrowningAnimationId;
        time+=remaining;
        return 0;
    }
    if(water.climbingOut())return 0;
    movementAmount=std::isfinite(movementAmount)?std::clamp(movementAmount,0.0f,1.0f):0;
    const bool moving=movementState>1&&movementAmount>0;
    const int32_t stroke=movementState>=5?253:movementState>=4?252:251;
    const bool stroking=id>=251&&id<=253;
    const bool stopping=id==254||id==255;
    if(moving&&id!=256&&id!=stroke) {
        // # SLUS 1F31A0 preserves the fraction of a stroke when switching speeds.
        if(stroking) {
            const float duration=VcsSwimDuration(animation,id);
            time=std::fmod(time,duration)*VcsSwimDuration(animation,stroke)/duration;
        } else time=0;
        id=stroking||stopping?stroke:256;
    } else if(!moving&&id!=250&&!stopping) {
        id=stroking?(id==253?255:254):250;
        time=0;
    }
    float distance=0;
    while(remaining>0) {
        const float duration=VcsSwimDuration(animation,id);
        const bool swimming=id>=251&&id<=253;
        const float rate=swimming?movementAmount*strokeRate:1.0f;
        const float begin=std::min(time,duration);
        const float end=std::min(duration,begin+remaining*rate);
        if((swimming||id==254||id==255)&&end>begin) {
            if(animation.rootDelta) {
                const auto delta=animation.rootDelta(id,60,begin,end);
                if(std::isfinite(delta.x))distance+=delta.x;
            } else {
                const float stride=id==253?2.38013f:swimming?1.87036f:1.37817f;
                distance+=stride*(end-begin)/duration;
            }
        }
        if(end<duration) {
            time=end;
            break;
        }
        remaining=std::max(0.0f,remaining-(duration-begin)/rate);
        time=0;
        if(id==256)id=stroke;
        else if(id==254||id==255)id=250;
    }
    return distance;
}

inline bool CharacterInDeepWater(const CWorld& world,
    const CVector& feet,float& surface,bool vcs) {
    if(!NativeWaterHeight(world,feet.x,feet.y,surface)||
        (!VcsWaterDepthAllowsContact(feet.z,surface))||
        !WaterIsDeep(feet.z,surface,false,0))return false;
    const CVector top{feet.x,feet.y,surface+.1f},bottom{feet.x,feet.y,surface-3};
    uint8_t material=0;
    const float hit=TraceNativeGround(world,top,bottom,material);
    return WaterIsDeep(feet.z,surface,hit<1,top.z+(bottom.z-top.z)*hit);
}

inline CCharacterWaterBody SamplePedWaterBody(
    const CWorld& world,uint32_t model,const CVector& feet,
    float heading,float originOffset,float centerSurface) {
    CCharacterWaterBody body;
    const auto found=world.collisionModels.find(model);
    if(found==world.collisionModels.end()||!std::isfinite(originOffset)||
        !std::isfinite(centerSurface)||!std::isfinite(heading))return body;
    const auto& collision=found->second;
    const auto minimum=collision.minimum,maximum=collision.maximum;
    if(!std::isfinite(minimum.x)||!std::isfinite(minimum.y)||!std::isfinite(minimum.z)||
        !std::isfinite(maximum.x)||!std::isfinite(maximum.y)||!std::isfinite(maximum.z)||
        maximum.x<=minimum.x||maximum.y<=minimum.y||maximum.z<=minimum.z)return body;
    body.originOffset=originOffset;body.minimumZ=minimum.z;body.maximumZ=maximum.z;
    const float angle=(heading-90.0f)*.01745329251994329577f;
    const float cosine=std::cos(angle),sine=std::sin(angle);
    for(unsigned row=0;row<3;++row)for(unsigned column=0;column<3;++column) {
        const float x=minimum.x+(maximum.x-minimum.x)*float(column)*.5f;
        const float y=minimum.y+(maximum.y-minimum.y)*float(row)*.5f;
        float surface=centerSurface;
        if(!NativeWaterHeight(world,feet.x+x*cosine-y*sine,feet.y+x*sine+y*cosine,surface))
            surface=centerSurface;
        body.surfaces[row*3+column]=surface;
    }
    body.valid=true;
    return body;
}
