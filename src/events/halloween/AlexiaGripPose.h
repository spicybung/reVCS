// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/peds/RagdollMath.h"
#include "InfectedEncounter.h"
#include "src/weapons/WeaponAttachment.h"

namespace AlexiaGrip {
using namespace VcsRagdoll;

inline void rotateBranch(const std::vector<CModelBone>& bones,std::vector<Matrix>& frames,
    size_t root,Point current,Point desired) {
    const Point pivot=position(frames[root]);
    Matrix rotation=rotationBetween(subtract(current,pivot),subtract(desired,pivot));
    const Point offset=subtract(pivot,vector(rotation,pivot));
    rotation[12]=offset.x;rotation[13]=offset.y;rotation[14]=offset.z;
    for(size_t i=0;i<bones.size();++i) {
        size_t parent=i;
        for(size_t depth=0;parent<bones.size()&&depth<bones.size();++depth) {
            if(parent==root) {frames[i]=product(rotation,frames[i]);break;}
            parent=bones[parent].parentIndex;
        }
    }
}

struct Limb {
    size_t upper=SIZE_MAX,lower=SIZE_MAX,end=SIZE_MAX;
};

inline Limb findLimb(const std::vector<CModelBone>& bones,unsigned upperId) {
    Limb limb;
    for(size_t i=0;i<bones.size();++i) {
        if(bones[i].boneId==upperId)limb.upper=i;
        if(bones[i].boneId==upperId+1)limb.lower=i;
        if(bones[i].boneId==upperId+2)limb.end=i;
    }
    return limb;
}

inline void placeLimb(const std::vector<CModelBone>& bones,std::vector<Matrix>& frames,
    const Limb& limb,Point target,float weight,Point preferredBend={},const Point* lowerAttachment=nullptr,
    bool fixedBend=false) {
    const auto endpoint=[&] {return lowerAttachment?transform(frames[limb.lower],*lowerAttachment):position(frames[limb.end]);};
    const Point base=position(frames[limb.upper]),joint=position(frames[limb.lower]),end=endpoint();
    const float upperLength=length(subtract(joint,base)),lowerLength=length(subtract(end,joint));
    if(upperLength<.001f||lowerLength<.001f)return;
    target=add(end,multiply(subtract(target,end),weight));
    const Point delta=subtract(target,base);
    const float distance=std::clamp(length(delta),std::abs(upperLength-lowerLength)+.0001f,upperLength+lowerLength-.0001f);
    const Point direction=normalized(delta);
    const float along=(upperLength*upperLength-lowerLength*lowerLength+distance*distance)/(2.f*distance);
    const float bend=std::sqrt(std::max(0.f,upperLength*upperLength-along*along));
    const Point sourceJoint=subtract(joint,base);
    Point pole=subtract(sourceJoint,multiply(direction,dot(sourceJoint,direction)));
    if(dot(preferredBend,preferredBend)>0.f) {
        const Point referencePole=normalized(subtract(preferredBend,multiply(direction,dot(preferredBend,direction))));
        if(fixedBend||dot(pole,referencePole)<.01f)pole=referencePole;
    }
    pole=normalized(pole,normalized(cross(direction,{0,0,1}),{1,0,0}));
    const Point nextJoint=add(base,add(multiply(direction,along),multiply(pole,bend)));
    const Point nextEnd=add(base,multiply(direction,distance));
    rotateBranch(bones,frames,limb.upper,joint,nextJoint);
    rotateBranch(bones,frames,limb.lower,endpoint(),nextEnd);
}

inline void placeArm(const std::vector<CModelBone>& bones,std::vector<Matrix>& frames,
    unsigned upperId,const Matrix& standing,const Matrix& inverseStanding,Point chest,float weight) {
    const auto arm=findLimb(bones,upperId);
    if(arm.upper==SIZE_MAX||arm.lower==SIZE_MAX||arm.end==SIZE_MAX)return;
    chest.y+=transform(standing,position(frames[arm.upper])).y>0.f?.145f:-.145f;
    placeLimb(bones,frames,arm,transform(inverseStanding,chest),weight);
}

inline void plantFeet(const CModelFile& model,std::vector<Matrix>& frames,
    const std::vector<Matrix>& stance,const Matrix& inverseStanding,float weight,bool fixedStance=false) {
    const auto& bones=model.armatureBones();
    const std::array<Limb,2> legs{findLimb(bones,41),findLimb(bones,51)};
    std::array<Point,2> anchors{};
    float lowerHips=0.f;
    for(size_t i=0;i<legs.size();++i) {
        const auto& leg=legs[i];
        if(leg.upper==SIZE_MAX||leg.lower==SIZE_MAX||leg.end==SIZE_MAX)return;
        anchors[i]=position(stance[leg.end]);
        // # Each retail shoe's own bind height places its sole on the ground.
        if(!fixedStance&&bones[leg.end].hasPreviewPosition)anchors[i].z=bones[leg.end].previewPosition.z;
        const Point hip=position(frames[leg.upper]),knee=position(frames[leg.lower]);
        const float reach=length(subtract(knee,hip))+length(subtract(position(frames[leg.end]),knee))-.0002f;
        const Point delta=subtract(hip,anchors[i]);
        const float vertical=std::sqrt(std::max(0.f,reach*reach-delta.x*delta.x-delta.y*delta.y));
        lowerHips=std::max(lowerHips,delta.z-vertical);
    }
    // # Lower the pelvis only as much as either leg needs to reach its planted boot.
    for(auto& frame:frames)frame[14]-=lowerHips*weight;
    const Point forward=normalized(vector(inverseStanding,{1,0,0}));
    for(size_t i=0;i<legs.size();++i) {
        const auto& leg=legs[i];
        placeLimb(bones,frames,leg,anchors[i],weight,forward,nullptr,fixedStance);
        const Point heel=position(frames[leg.end]);
        const Point translation=subtract(heel,position(stance[leg.end]));
        for(size_t bone=0;bone<bones.size();++bone) {
            size_t ancestor=bone;
            for(size_t depth=0;ancestor<bones.size()&&ancestor!=leg.end&&depth<bones.size();++depth)
                ancestor=bones[ancestor].parentIndex;
            if(ancestor!=leg.end)continue;
            Matrix planted=stance[bone];
            planted[12]+=translation.x;planted[13]+=translation.y;planted[14]+=translation.z;
            frames[bone]=weight>=1.f?planted:blendFrame(frames[bone],planted,weight);
        }
    }
}

inline void apply(const CInfectedEncounter& state,const CModelFile& model,
    std::vector<Matrix>& frames,const std::vector<Matrix>& stance) {
    const float frame=state.time*30.f;
    const float latch=std::clamp((frame-5.f)/9.f,0.f,1.f);
    float weight=latch*latch*(3.f-2.f*latch);
    if(state.alexiaReleasedAt>0) {
        const float drop=std::clamp((state.time-state.alexiaReleasedAt)*5.f,0.f,1.f);
        weight*=1.f-drop*drop*(3.f-2.f*drop);
    }
    if(model.armatureBones().size()!=frames.size()||stance.size()!=frames.size())return;
    Matrix standing{},inverseStanding{};
    if(!StandingPedWorldFrame(model,{},0,1.80f,standing)||!inverse(standing,inverseStanding))return;
    const float plant=std::clamp(frame/4.f,0.f,1.f);
    if(plant>0.f)plantFeet(model,frames,stance,inverseStanding,plant*plant*(3.f-2.f*plant));
    if(weight<=0.f)return;
    Point chest{state.alexiaGripCenter[0],state.alexiaGripCenter[1],state.alexiaGripCenter[2]};
    if(!(chest.z>0))chest={AlexiaGripDistance(state.time)-.085f,0,1.02f+AlexiaLiftHeight(state.time)};
    placeArm(model.armatureBones(),frames,22,standing,inverseStanding,chest,weight);
    placeArm(model.armatureBones(),frames,32,standing,inverseStanding,chest,weight);
}
}
