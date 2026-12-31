// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/animation/MobileAnim.h"
#include "src/events/halloween/AlexiaGripPose.h"
#include "src/core/Game.h"

namespace VcsWalkPartnerPose {
using namespace VcsRagdoll;

inline float ease(float t) {
    t=std::clamp(t,0.f,1.f);
    return t*t*(3.f-2.f*t);
}

inline bool reach(const std::vector<CModelBone>& bones,std::vector<Matrix>& frames,
    const Matrix& inverseRoot,const CWalkPartner& partner,Point forward,Point side) {
    const auto arm=AlexiaGrip::findLimb(bones,partner.rightHand?22:32);
    if(arm.upper>=bones.size()||arm.lower>=bones.size()||arm.end>=bones.size()||
        bones[arm.lower].parentIndex!=arm.upper||bones[arm.end].parentIndex!=arm.lower)return false;
    const auto joint=[&](size_t index){return position(frames[index]);};
    const float upper=length(subtract(joint(arm.upper),joint(arm.lower)));
    const float lower=length(subtract(joint(arm.lower),joint(arm.end)));
    if(!(upper>.001f&&lower>.001f))return false;
    const float weight=ease(partner.grip);
    const float scale=length(vector(inverseRoot,{0,0,1}));
    // # The hand tag is the wrist. Bring the palms together, keeping the wrists apart.
    const Point contact=subtract(transform(inverseRoot,partner.hand),multiply(side,.021f*scale));
    float palm=.079f*scale;
    for(size_t i=0;i<bones.size();++i)if(bones[i].parentIndex==arm.end&&
        bones[i].boneId==bones[arm.end].boneId+1) {
        palm=std::clamp(.76f*length(subtract(joint(i),joint(arm.end))),.06f*scale,.095f*scale);
        break;
    }
    const float reachLimit=(upper+lower)*.987f;
    const Point initial=subtract(contact,joint(arm.upper));
    if(!finite(initial)||length(initial)<.05f*scale)return false;
    const auto clavicle=bones[arm.upper].parentIndex;
    if(clavicle<bones.size()&&bones[clavicle].boneId+1==bones[arm.upper].boneId) {
        // # Shorter rigs can lower the shoulder a little without stretching the arm.
        const Point shoulder=subtract(joint(arm.upper),joint(clavicle));
        const Point aim=subtract(contact,joint(clavicle));
        const float a=length(shoulder),b=length(aim),limit=reachLimit+palm;
        if(a>.001f&&b>.001f&&length(initial)>limit) {
            const float angle=std::acos(std::clamp(dot(shoulder,aim)/(a*b),-1.f,1.f));
            const float required=std::acos(std::clamp((a*a+b*b-limit*limit)/(2*a*b),-1.f,1.f));
            const float turn=weight*std::clamp(angle-required,0.f,.32f);
            const Point axis=normalized(shoulder);
            const Point tangent=normalized(subtract(aim,multiply(axis,dot(aim,axis))));
            const Point direction=add(multiply(axis,std::cos(turn)),multiply(tangent,std::sin(turn)));
            AlexiaGrip::rotateBranch(bones,frames,clavicle,joint(arm.upper),add(joint(clavicle),direction));
        }
    }
    const Point shoulder=joint(arm.upper);
    const Point ray=normalized(subtract(contact,shoulder));
    const Point palmDirection=normalized(add(ray,multiply(side,.12f)));
    const Point wristGoal=subtract(contact,multiply(palmDirection,palm));
    const Point delta=limited(subtract(wristGoal,shoulder),reachLimit);
    const Point naturalBend=subtract(joint(arm.lower),shoulder);
    const Point back=add(multiply(forward,-1.f),multiply(side,.18f));
    const Point pole=add(multiply(naturalBend,1-weight),multiply(back,weight*upper));
    AlexiaGrip::placeLimb(bones,frames,arm,add(shoulder,delta),weight,pole,nullptr,true);
    // # Both Leeds hand chains point along their local X axis towards the knuckles.
    const Point wrist=joint(arm.end);
    const Point current=normalized(vector(frames[arm.end],{1,0,0}));
    const Point desired=add(multiply(current,1-weight),multiply(palmDirection,weight));
    AlexiaGrip::rotateBranch(bones,frames,arm.end,add(wrist,current),add(wrist,desired));
    return true;
}

inline bool solve(const std::vector<CModelBone>& bones,std::vector<Matrix>& frames,
    const Matrix& root,const CWalkPartner& partner,float yaw) {
    if(!partner.paired()||frames.empty()||frames.size()!=bones.size()||
        !std::isfinite(partner.grip)||!std::isfinite(yaw)||!finite(partner.hand))return false;
    Matrix inverseRoot{};
    if(!inverse(root,inverseRoot))return false;
    const float angle=yaw*.01745329251994329577f;
    const Point front{std::cos(angle),std::sin(angle),0};
    const Point right{front.y,-front.x,0};
    const Point forward=normalized(vector(inverseRoot,front));
    const Point side=normalized(vector(inverseRoot,multiply(right,partner.rightHand?1.f:-1.f)));
    bool changed=partner.grip>0&&reach(bones,frames,inverseRoot,partner,forward,side);
    if(partner.lookTime>0)for(size_t i=0;i<bones.size();++i)if(bones[i].boneId==5) {
        const float turn=.61f*ease(partner.lookTime/.5f);
        const Point desired=add(multiply(forward,std::cos(turn)),multiply(side,std::sin(turn)));
        const Point head=position(frames[i]);
        AlexiaGrip::rotateBranch(bones,frames,i,add(head,forward),add(head,desired));
        changed=true;
        break;
    }
    return changed;
}

// # Never feed presentation offsets back into the shared locomotion and transition frames.
inline const std::vector<Matrix>& apply(const CPed& ped,const CModelFile& model,
    const Matrix& root,float yaw,const std::vector<Matrix>& sampled,std::vector<Matrix>& displayed,
    std::vector<CModelPoint>& posed) {
    if(!ped.partner.paired()||!(ped.partner.grip>0||ped.partner.lookTime>0)||ped.health<=0||
        ped.ragdoll.active||ped.ragdoll.requested||ped.water.active||ped.psychicControlled||
        ped.zombie.active||ped.infectedEncounter.active()||ped.melee.active||ped.ranged.active||
        (ped.state!=ePedState::Walk&&ped.state!=ePedState::Idle))return sampled;
    displayed=sampled;
    if(!solve(model.armatureBones(),displayed,root,ped.partner,yaw))return sampled;
    std::vector<CModelPoint> points;
    std::string error;
    if(!SkinSampledBoneFrames(model,displayed,points,error)||points.empty())return sampled;
    posed.swap(points);
    return displayed;
}
}
