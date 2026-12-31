// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/modelinfo/ModelInfo.h"
#include "AnimManager.h"
#include "src/peds/PedLook.h"
#include <array>

struct CAnimationTransition {
    uint64_t key=0,appliedKey=0;
    float seconds=0,lastSeconds=0,blendRate=8,weight=1;
    bool initialized=false;
    std::vector<std::array<float,16>> previousLocal,sourceLocal;
};

bool BlendAnimationFrames(const std::vector<uint32_t>& parents,
    std::vector<std::array<float,16>>& frames,CAnimationTransition& transition,std::string& error);

bool NativeAnimationForwardAngle(const CModelFile& model,float& degrees);
std::array<float,2> NativeAnimationRootDelta(const CAnimFile& animation,
    uint16_t associationFlags,float fromSeconds,float toSeconds,bool mirrored);

bool SampleConvertedPedPose(const CModelFile& model,const CAnimFile& animation,
    const std::vector<CAnimTrack>& tracks,float seconds,std::vector<std::array<float,16>>& frames,
    CAnimationTransition* transition,std::vector<CModelPoint>& points,
    std::string& error,bool skinGeometry,const CAnimFile* secondary=nullptr,
    float secondarySeconds=0,float secondaryWeight=0);

struct CPlayerRunClip;

struct CAnimationPoseLayer {
    const CAnimFile* animation=nullptr;
    float seconds=0;
    float weight=1;
    bool partial=false;
    const std::vector<CAnimTrack>* tracks=nullptr;
    bool mirrored=false;
    bool upperBodyOnly=false;
    bool canonicalTracks=false;
    const CPlayerRunClip* running=nullptr;
    float runningSeconds=0;
    bool keepWeaponPose=false;
    bool lowerBodyOnly=false;
    const CPlayerRunClip* carry=nullptr;
    float carrySeconds=0;
};

enum class eNativeRootPose { Script, VcsPedestrian, VcsRelativeRoot };

bool SampleVcsScriptAssociations(const CModelFile& model,
    const std::vector<CAnimationPoseLayer>& associations,
    const std::vector<uint16_t>& nativeFlags,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& points,
    std::vector<CModelPoint>& bones,std::string& error,
    std::vector<std::array<float,16>>* frames=nullptr,
    CAnimationTransition* transition=nullptr);

bool SampleNativeRootAssociations(const CModelFile& model,
    const std::vector<CAnimationPoseLayer>& associations,
    const std::vector<uint16_t>& nativeFlags,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& points,
    std::vector<CModelPoint>& bones,std::string& error,
    std::vector<std::array<float,16>>* frames=nullptr,
    CAnimationTransition* transition=nullptr,
    eNativeRootPose pose=eNativeRootPose::Script);

struct CNativePedBoneFrame {
    uint32_t tag=0;
    std::array<float,16> matrix{};
};

bool SampleGameModelBonePosition(const CModelFile& model,
    const CAnimFile& animation,float seconds,bool lockRootMotion,bool mirrored,
    size_t boneIndex,CModelPoint& position,std::string& error);

bool SampleVcsPedEntityPose(const CModelFile& model,
    const CAnimFile& animation,float seconds,
    std::vector<CNativePedBoneFrame>& frames,std::string& error);

struct CPedAimState {
    float torsoYaw=0,torsoPitch=0,upperYaw=0,upperPitch=0,lowerYaw=0,lowerPitch=0;
    float stepFraction=0,upperRoll=45,handRoll=30;
    bool lowerActive=false;
    bool initialized=false;
};
struct CTorsoTurn {
    const CAnimTrack* track=nullptr;
    float seconds=0,weight=0;
};

struct CFootContacts {
    struct Contact {
        double x=0,y=0;
        double offsetX=0,offsetY=0;
        float clock=-1;
        bool planted=false;
    };
    std::array<Contact,2> feet{};
    float clock=-1;
    std::array<float,3> position{};
    float heading=0,speed=0;
};

struct CPedAimPose {
    CPedAimState* state=nullptr;
    float yaw=0,pitch=0,seconds=0,weight=0,modelForwardAngle=90;
    bool aiming=false,arm=false;
    CAnimationTransition* transition=nullptr;
    std::array<float,3> barrel{},muzzle{},modelTarget{};
    bool hasModelTarget=false,authoredArmGrip=false;
    CTorsoTurn torsoTurn;
    CFootContacts* contacts=nullptr;
    std::array<float,16> standingFrame{};
};

bool LayerPedHit(const CModelFile& model,const CAnimFile& clip,
    float seconds,float end,float weight,std::vector<std::array<float,16>>& frames,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,bool mirrored=false);

bool LayerPedLegs(const CModelFile& model,
    const std::vector<std::array<float,16>>& legs,float weight,
    std::vector<std::array<float,16>>& frames,std::string& error);

struct CDeathGround;
bool GroundPedPose(const CModelFile& model,const CDeathGround& ground,
    std::vector<CModelPoint>& points,std::vector<std::array<float,16>>* frames,
    CAnimationTransition* transition,std::string& error,bool maintainContact=false);

bool ApplyNativePedLook(const CModelFile& model,const CPedLookPose& look,
    std::vector<std::array<float,16>>& frames,std::vector<CModelPoint>& points,
    std::string& error,bool skinGeometry=true);

bool BlendSampledPedFrames(const CModelFile& model,const CAnimFile& animation,
    CAnimationTransition& transition,std::vector<std::array<float,16>>& frames,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry);

bool SeedPedPoseTransition(const CModelFile& model,const CAnimFile& animation,
    const std::vector<std::array<float,16>>& displayed,CAnimationTransition& transition,
    float clock,std::string& error);

bool SkinSampledBoneFrames(const CModelFile& model,
    const std::vector<std::array<float,16>>& frames,
    std::vector<CModelPoint>& points,std::string& error);

bool SampleAnimationAssociations(const CModelFile& model,
    const std::vector<CAnimationPoseLayer>& associations,bool lockRootMotion,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& points,
    std::vector<CModelPoint>& bones,std::string& error,
    std::vector<std::array<float,16>>* frames=nullptr);

bool SampleNativeWeaponAssociations(const CModelFile& model,
    const std::vector<CAnimationPoseLayer>& associations,const CPedAimPose& aim,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& points,
    std::vector<CModelPoint>& bones,std::string& error,
    std::vector<std::array<float,16>>* frames=nullptr,
    const std::vector<uint16_t>* nativeRootFlags=nullptr);

bool SampleModelAnimationRelativeRoot(
    const CModelFile& model,
    const CAnimFile& firstAnimation,float firstSeconds,
    const CAnimFile& secondAnimation,float secondSeconds,float secondWeight,
    const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,
    std::vector<CModelPoint>& animatedBones,
    std::vector<std::array<float,16>>& animatedFrames,std::string& errorMessage,
    bool retainFirstRootOffset=false,CAnimationTransition* transition=nullptr,
    const CPedAimPose* aim=nullptr);

bool SampleModelAnimation(
    const CModelFile& model,
    const CAnimFile& animation,
    float seconds,
    bool lockRootMotion,
    const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,
    std::vector<CModelPoint>& animatedBones,
    std::string& errorMessage);

bool SampleGameModelAnimation(
    const CModelFile& model,
    const CAnimFile& animation,
    float seconds,
    bool lockRootMotion,
    const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,
    std::vector<CModelPoint>& animatedBones,
    std::string& errorMessage);

bool SampleModelAnimationBlended(
    const CModelFile& model,
    const CAnimFile& firstAnimation, float firstSeconds,
    const CAnimFile& secondAnimation, float secondSeconds, float secondWeight,
    bool lockRootMotion, const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,
    std::vector<CModelPoint>& animatedBones, std::string& errorMessage);

bool SampleModelAnimationLayered(
    const CModelFile& model,
    const CAnimFile& firstAnimation, float firstSeconds,
    const CAnimFile& secondAnimation, float secondSeconds, float secondWeight,
    const CAnimFile* upperAnimation, float upperSeconds, float upperWeight,
    bool lockRootMotion, const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,
    std::vector<CModelPoint>& animatedBones, std::string& errorMessage);

bool SampleModelAnimationLayered(
    const CModelFile& model,
    const CAnimFile& firstAnimation, float firstSeconds,
    const CAnimFile& secondAnimation, float secondSeconds, float secondWeight,
    const CAnimFile* upperAnimation, float upperSeconds, float upperWeight,
    bool lockRootMotion, const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,
    std::vector<CModelPoint>& animatedBones, std::string& errorMessage,
    std::vector<std::array<float,16>>* animatedFrames,
    CAnimationTransition* transition=nullptr,
    bool preserveRootVertical=false);

bool SampleModelAnimationLayeredAim(
    const CModelFile& model,const CAnimFile& firstAnimation,float firstSeconds,
    const CAnimFile& secondAnimation,float secondSeconds,float secondWeight,
    const CAnimFile* upperAnimation,float upperSeconds,float upperWeight,bool lockRootMotion,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& animatedPoints,
    std::vector<CModelPoint>& animatedBones,std::string& errorMessage,
    std::vector<std::array<float,16>>* animatedFrames,CAnimationTransition* transition,
    bool preserveRootVertical,const CPedAimPose* aim);

bool SampleRetargetedCrouchTransition(const CModelFile& model,
    const CAnimFile& standing,const CAnimFile& crouch,float seconds,
    float weight,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::string& error,
    std::vector<std::array<float,16>>* frames=nullptr);

bool SampleRetargetedCrouchTransitionAim(const CModelFile& model,
    const CAnimFile& standing,const CAnimFile& crouch,float seconds,
    float weight,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::string& error,
    std::vector<std::array<float,16>>* frames,const CAnimFile* upperAnimation,
    float upperSeconds,float upperWeight,const CPedAimPose* aim);

bool GroundRetargetedLegs(const CModelFile& model,
    std::vector<CModelPoint>& points,
    std::vector<std::array<float,16>>* frames,std::string& error,bool allowKneeContact);

inline bool PlantRetargetedCrouchFeet(const CModelFile& model,
    std::vector<CModelPoint>& points,std::vector<std::array<float,16>>* frames,std::string& error) {
    return GroundRetargetedLegs(model,points,frames,error,false);
}

bool SampleMirroredModelAnimation(const CModelFile& model,
    const CAnimFile& animation,float seconds,bool lockRootMotion,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& points,
    std::vector<CModelPoint>& bones,std::string& error,
    std::vector<std::array<float,16>>* frames=nullptr,
    CAnimationTransition* transition=nullptr);

// # Native ASSOC_PARTIAL overrides the bones for which the clip has tracks. It does not impose the upper-body mask used by the weapon aiming layer.
bool SampleModelAnimationPartial(const CModelFile& model,
    const CAnimFile& baseAnimation,float baseSeconds,
    const CAnimFile& partialAnimation,float partialSeconds,bool lockRootMotion,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& points,
    std::vector<CModelPoint>& bones,std::string& error,
    std::vector<std::array<float,16>>* frames=nullptr);

struct CCutsceneFramePose {
    uint32_t offset=0,boneId=UINT32_MAX;
    std::string name;
    std::array<float,16> matrix{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
};

bool SampleCutsceneModelAnimation(const CModelFile& model,const CAnimFile& animation,
    float seconds,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::vector<CModelPoint>& animatedBones,std::string& errorMessage,
    std::vector<CCutsceneFramePose>* frames=nullptr,bool staticBindPose=false,
    bool replaceRigidClumpRoot=false);

void NativeCrouchSteps(const std::vector<CAnimTrack>& stance,float stanceTime,
    const std::vector<CAnimTrack>& walk,float phase,float duration,
    std::vector<CAnimTrack>& steps);
