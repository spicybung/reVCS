// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "PlayerPed.h"
#include "src/control/RunningScript.h"
#include "src/weapons/WeaponAttachment.h"

namespace VcsMissionGaze {
inline bool tracksPlayer(const CScriptWorld& world,int32_t handle,
                         const CScriptWorld::Character& actor) {
    if(!actor.alive||actor.health<=0||handle<=0)return false;
    const auto player=[&](int32_t id) {
        if(id==0)return true;
        const auto it=world.missionCharacters.find(id);
        return id>0&&it!=world.missionCharacters.end()&&it->second.type==0;
    };
    const auto task=world.scriptedPedLooks.find(handle);
    if(task!=world.scriptedPedLooks.end()&&task->second.active)return player(task->second.target);
    const auto aim=world.characterTargets.find(handle);
    using Kind=CScriptWorld::TargetKind;
    if(aim!=world.characterTargets.end()&&aim->second.kind!=Kind::None)
        return aim->second.kind==Kind::Character&&player(aim->second.handle);
    if(actor.objective==0xE4||actor.objective==0xE5)return player(actor.objectiveTarget);
    return player(actor.leader);
}

using Offset=std::array<float,2>;
inline Offset project(const std::array<float,16>& head,CVector target) {
    const float x=target.x-head[12],y=target.y-head[13],z=target.z-head[14];
    const auto dot=[&](int axis){return head[axis]*x+head[axis+1]*y+head[axis+2]*z;};
    const float forward=dot(4),right=-dot(8),up=dot(0)-.05f;
    const float length=std::hypot(forward,right,up);
    if(!(length>.12f&&forward>.12f*length))return {};
    const float fade=std::clamp((forward/length-.12f)*3.5f,0.f,1.f);
    return {-fade*.038f*std::clamp(right/length*2.1f,-1.f,1.f),
             fade*.029f*std::clamp(up/length*3.5f,-1.f,1.f)};
}

inline Offset update(CAnimationBlendState& blend,Offset goal,float now) {
    const float delta=now-blend.gazeTime;
    if(blend.gazeTime<0||delta<0||delta>.5f)blend.gazeOffset={};
    blend.gazeTime=now;
    const float t=1.f-std::exp(-18.f*std::clamp(delta,0.f,.12f));
    for(size_t i=0;i<2;++i)blend.gazeOffset[i]+=(goal[i]-blend.gazeOffset[i])*t;
    return blend.gazeOffset;
}

inline void shift(float& u,float& v,Offset offset) {
    const float du=(u-.25f)/.19f,dv=(v-.5f)/.14f;
    const float weight=std::clamp((1.f-du*du-dv*dv)*1.45f,0.f,1.f);
    u+=weight*offset[0];
    v+=weight*offset[1];
}
}
