// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
namespace VcsRageIV { struct WeaponPose; }
struct CPed;
struct CCivilianAnimations;
#include "src/core/PsychicControls.h"
#include "src/events/halloween/HalloweenAppearance.h"
#include "src/modelinfo/VehicleModelInfo.h"
#include "src/modelinfo/PedStats.h"
#include "src/weapons/WeaponTypes.h"
#include "src/streaming/DtzArchive.h"
#include "src/animation/AnimManager.h"
#include "src/animation/AnimationGroups.h"
#include "src/modelinfo/ModelInfo.h"
#include "src/animation/MobileAnim.h"
#include "src/animation/PedGait.h"
#include "src/animation/PlayerRunBank.h"
#include "BrawnZombie.h"
#include "src/textures/Texture.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <set>
#include <utility>

enum class ePedMotion { Idle, Walk, Run, Sprint, Jump, Fall, Land, Cough, Dead, SwimIdle, Swim, SwimFast, Drown };

inline int32_t ZombieLocomotionGroup(bool vcs,bool infected,bool runner,bool sprinting,int32_t authored) {
    if(!infected)return authored;
    return runner&&sprinting?0:CBrawnZombie::animationGroup;
}

inline ePedMotion ZombieResolvedMotion(bool zombie,
    ePedMotion requested,float measuredSpeed) {
    if(!zombie || requested>ePedMotion::Sprint || !std::isfinite(measuredSpeed) || measuredSpeed<0)
        return requested;
    if(measuredSpeed<.025f)return ePedMotion::Idle;
    return requested==ePedMotion::Sprint?requested:ePedMotion::Walk;
}

bool NativeModelAvailable(const CDtzArchive& archive, int32_t model);
bool ValidateSpecialModelAsset(const CDtzArchive& archive, int32_t model,
    const std::string& name, std::string& error);
bool PendingModelNeedsAnimation(const CDtzArchive& archive,
    const std::set<int32_t>& requested, const std::set<int32_t>& resident, const std::string& bank);

struct CSeatedDriveByAnimationState {
    int32_t vehicle=-1,seat=-1,association=-1;
    float startedAt=0;
    bool targetLeft=false,front=true,ready=false;
};

#include "src/animation/WeaponAnimationPolicy.h"

struct CAnimationBlendState {
    int32_t nativeRunSprintGroup=-1;
    ePedMotion from = ePedMotion::Idle;
    ePedMotion to = ePedMotion::Idle;
    float startedAt = 0;
    float duration = 0.24f;
    bool initialized = false;
    int32_t ambientAnimationGroup = -1;
    float speed = 0;
    float measuredSpeed = -1;
    int32_t vcsStandingPose=-1;
    float vcsPoseSeconds=0;
    float vcsJawSeconds=-1, vcsJawWeight=0;
    float nativeMoveRatio=-1,nativeSprintWeight=-1;
    std::array<float,4> gaitWeights{1,0,0,0};
    float sprintAssociationWeight=0,sprintAssociationDelta=0;
    int nativeStopVariant=-1,runStopVariant=-1;
    float nativeStopTime=0,runStopStartedAt=0;
    float walkSpeed = 1.25f;
    float runSpeed = 3.8f;
    float locomotionPhase = 0;
    bool distanceDrivenPhase = false;
    bool infectedLocomotion = false;
    double travelledDistance = 0;
    double scriptWalkedDistance = 0;
    bool scriptDistanceInitialized = false;
    float lastSampleTime = 0;
    float upperStartedAt = 0;
    bool upperActive = false;
    float actionStartedAt = 0;
    float pedestrianWalkStartedAt = -1;
    float presentationTime = -1;
    bool weaponAiming=false,weaponReloading=false;
    bool allowAimedLocomotion=false;
    bool pspPoliceCombatPose=false;
    float weaponAnimationTime=-1,weaponAnimationWeight=1;
    // # Actual motion in the actor's facing frame, in metres per second.
    float movementForward=0,movementRight=0;
    float weaponLocomotionForward=1,weaponLocomotionRight=0;
    float weaponAimBlend=0,weaponAimTime=0;
    bool weaponAimWasActive=false;
    float weaponAimYaw=0,weaponAimPitch=0;
    bool weaponAimDirectionValid=false;
    bool hasWeaponModelTarget=false;
    std::array<float,3> weaponModelTarget{};
    CPedAimState weaponAimIk;
    uint32_t weaponShotSerial=0;
    size_t weaponIndex=SIZE_MAX;
    std::vector<std::array<float,16>> boneFrames;
    CAnimationTransition poseTransition;
    CSeatedDriveByAnimationState seatedDriveBy;

    float alexiaDropClearance=0;
    std::array<float,2> alexiaToeFlex{};

    struct PedFrame {
        CVector position{};
        float heading=0,height=0,width=1;
    } pedFrame;
    CFootContacts footContacts;
    bool vehicleApproachOwnsLocomotion=false;
    std::array<float,2> gazeOffset{};
    float gazeTime=-1.f;

    void setPedFrame(const CVector& position,float heading,float height=1.8f,float width=1.f) {
        pedFrame={position,heading,height,width};
    }

    void selectAmbientMovement(int32_t authoredGroup,bool infected) {
        if(ambientAnimationGroup!=authoredGroup) {
            const float speed=measuredSpeed,forward=movementForward,right=movementRight;
            const float phase=locomotionPhase;
            const bool useDistance=distanceDrivenPhase;
            const auto frame=pedFrame;
            *this={};
            pedFrame=frame;
            ambientAnimationGroup=authoredGroup;
            measuredSpeed=speed;movementForward=forward;movementRight=right;
            locomotionPhase=phase;
            distanceDrivenPhase=useDistance;
        }
        infectedLocomotion=infected;
    }
};

struct CVehicleAnimationOptions {
    bool low=false,boat=false,passenger=false,rightHandSide=false,seatRelative=false,reversing=false;
    bool rootMotion=false,twoWheels=false,quad=false,rearExit=false,vcsHelicopter=false;
    bool vcsHovercraft=false,jumpIn=false;
    bool skinGeometry=true;
    bool vcsJetSki=false,vcsOrdinaryBoat=false,strongWaterContact=false,highAlign=false;
    const revcs_vcs_jetski_pose::Sample* jetSkiPose=nullptr;
    std::string* liveVehicleError=nullptr;
    bool van=false,bus=false,rearDoor=false,doorMissing=false;
    eVehicleEntryVariant variant=eVehicleEntryVariant::Normal;
    int32_t animationGroup=0;
    float steering=0,elapsedSeconds=0;
    float riderLean=0;
    bool riderStill=false;
    CAnimationTransition* transition=nullptr;
    int driveBySide=0;
};
struct CVehicleRootMotion {
    CModelPoint start,current,end;
    float endGroundClearance=-1.f;
};
struct CBulletReaction;
struct CDeathGround;

struct CExtendedMovement;

class CPedAnimations {
public:
    bool load(const CDtzArchive& archive, bool player, std::string& error);
    bool loadFromDtzBytes(const std::vector<uint8_t>& bytes,bool vcs,bool player,std::string& error);
    bool hasAnimationGroup(int32_t group) const;
    bool validateNativeRunSprintGroup(int32_t group,std::string& error);
    bool zombieLocomotionPrepared() const {return zombieMovementPrepared;}
    bool retailAnimationLoops(int32_t animationId,int32_t group) const;
    bool retailAnimationAssociationFlags(int32_t animationId,int32_t group,uint16_t& flags) const {
        if(animationId<0||group<0)return false;
        const auto* association=groups.find(uint32_t(group),uint32_t(animationId));
        if(!association)return false;
        flags=association->flags;return true;
    }
    bool loadAnimationGroup(const CDtzArchive& archive,int32_t group,std::string& error);
    bool loadNamedAnimationBank(const CDtzArchive& archive,const std::string& bank,
        const std::vector<std::string>& clips,std::string& error);
    bool importNamedAnimationBank(const std::vector<uint8_t>& bytes,const std::string& bank,
        const std::vector<std::string>& clips,std::string& error);
    bool hasNamedAnimationBank(const std::string& bank,const std::vector<std::string>& clips) const;
    void unloadNamedAnimationBank(const std::string& bank);
    float bankClipDuration(const std::string& bank,const std::string& clip) const;
    bool sampleBankClip(const CModelFile& model,const std::string& bank,const std::string& clip,
        float seconds,bool repeat,std::vector<CModelPoint>& points,std::string& error,
        std::vector<std::array<float,16>>* frames=nullptr,bool partial=false);
    bool hasAnimationBank(const std::string& bank) const;
    bool knowsAnimationBank(const std::string& bank) const;
    bool loadAnimationBank(const CDtzArchive& archive,const std::string& bank,std::string& error);
    void removeAnimationBank(const std::string& bank);
    std::string animationGroupBank(int32_t group) const;
    bool importWeaponBank(const std::vector<uint8_t>& bytes,const std::string& bank,std::string& error);
    const std::string& bankReport() const {return bankDiagnostic;}
    bool sample(const CModelFile& model, ePedMotion motion, float seconds,
        std::vector<CModelPoint>& points, std::string& error);
    bool sampleBlended(const CModelFile& model, ePedMotion motion, float seconds,
        CAnimationBlendState& state, std::vector<CModelPoint>& points, std::string& error);
    bool sampleCivilian(const CModelFile& model,const CPed& ped,
        const CCivilianAnimations& bank,bool stepping,float seconds,CAnimationBlendState& state,
        std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true);
    // # Bone queries use the same pose and blend state with skinGeometry=false, leaving points empty instead of deforming a mesh that will not be drawn.
    bool sampleTree(const CModelFile& model, ePedMotion motion, float seconds,
        CAnimationBlendState& state, std::vector<CModelPoint>& points, std::string& error,
        bool skinGeometry=true,const CPlayerRunBank* runBank=nullptr,
        bool keepWeaponPose=false,CTorsoTurn torsoTurn={},bool directionalTurning=false);
    bool sampleTree(const CModelFile& model,
    ePedMotion motion,float seconds,CAnimationBlendState& state,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,
    const CPlayerRunBank* runBank,bool keepWeaponPose,CTorsoTurn torsoTurn,bool directionalTurning,
    const VcsRageIV::WeaponPose& weaponPose);
    // # Select this actor's native movement associations before sampling a shared animation bank. A script group must provide all four movement clips.
    bool selectLocomotionGroup(int32_t group,std::string& error);
    bool advanceLocomotionDistance(int32_t group,ePedMotion motion,float travelled,
        float seconds,CAnimationBlendState& state,std::string& error,bool matchGaitStride=false,
        float authoredStride=0);
    bool sampleVehicleAction(const CModelFile& model, const std::string& action,
        float fraction, std::vector<CModelPoint>& points, std::string& error);
    bool sampleVehicleAction(const CModelFile& model,const std::string& action,float fraction,
        const CVehicleAnimationOptions& options,std::vector<CModelPoint>& points,std::string& error,
        CVehicleRootMotion* root=nullptr,std::vector<std::array<float,16>>* frames=nullptr);
    bool sampleVcsBoatDriverPose(const CModelFile& model,const CVehicleDefinition& definition,
        std::vector<CNativePedBoneFrame>& frames,std::string& error);
    bool sampleSeatedDriveBy(const CModelFile& model,int32_t vehicle,int32_t seat,
        const CVector& localTarget,float seconds,CAnimationBlendState& blend,
        std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true);
    float vehicleActionDuration(const std::string& action,bool low=false,bool rightHandSide=false,bool requireNative=false) const;
    float vehicleActionDuration(const std::string& action,const CVehicleAnimationOptions& options,
        bool requireNative=false) const;
    CVehicleAnimationOptions vehicleAnimationOptions(const CVehicleDefinition& definition,
        const revcs_vcs_jetski_pose::Sample* jetSkiPose=nullptr,std::string* liveVehicleError=nullptr) const;
    void configureVehicleAnimations(CVehicleDefinition& definition);
    void configureVehicleAnimations(CVehicleDefinition& definition,const CModelFile* pedestrian);
    void alignMotorcycleDriver(CVehicleDefinition& definition,const CModelFile& vehicle,
        const CModelFile& rider);
    bool sampleMovementAction(const CModelFile& model, ePedMotion motion,
        float seconds, std::vector<CModelPoint>& points, std::string& error,
        float locomotionPhase=-1.0f,std::vector<std::array<float,16>>* frames=nullptr,bool skinGeometry=true,
        CAnimationTransition* transition=nullptr,float presentationSeconds=-1.0f);
    float movementActionDuration(ePedMotion motion) const;
    float runStopDuration(unsigned variant) const;
    float runStopDistance(unsigned variant,float fromSeconds,float toSeconds) const;
    std::string runStopClipName(unsigned variant) const;
    bool hasNamedClip(const std::string& name) const;
    float namedClipDuration(const std::string& name) const;
    bool sampleNamedClip(const CModelFile& model,const std::string& name,float seconds,
        std::vector<CModelPoint>& points,std::string& error);
    float retailAnimationDuration(int32_t animationId,int32_t group=-1) const;
    CVector retailAnimationRootDelta(const CModelFile& model,
        int32_t animationId,int32_t group,float fromSeconds,float toSeconds);
    CVector retailAnimationExtractedRootDelta(int32_t animationId,int32_t group,
        float fromSeconds,float toSeconds);
    float retailAnimationContactTime(const CModelFile& model,
        int32_t animationId,int32_t group,uint32_t boneId);
    float weaponAnimationDuration(int32_t group,int32_t animationId) const;
    bool sampleRetailAnimationId(const CModelFile& model,int32_t animationId,float seconds,
        std::vector<CModelPoint>& points,std::string& error,int32_t group=-1,
        std::vector<std::array<float,16>>* frames=nullptr,
        ePedMotion baseMotion=ePedMotion::Idle,float basePhase=-1,
        float associationWeight=1,bool skinGeometry=true,CAnimationTransition* transition=nullptr,
        float blendRate=8,int32_t associationFlags=-1,float transitionSeconds=-1,
        bool retainAuthoredRoot=false,bool forceNativePartial=false,
        CAnimationBlendState* standingBlend=nullptr);
    bool layerHitReaction(const CModelFile& model,const CBulletReaction& reaction,
        float clock,CAnimationBlendState& blend,std::vector<CModelPoint>& points,
        std::string& error,bool skinGeometry=true);
    bool sampleDeathAnimation(const CModelFile& model,int32_t animationId,float seconds,
        std::vector<CModelPoint>& points,std::string& error,
        std::vector<std::array<float,16>>* frames=nullptr,bool skinGeometry=true,
        CAnimationTransition* transition=nullptr,float blendRate=4,float speed=1,
        float presentationSeconds=-1,const CDeathGround* ground=nullptr);
    bool sampleScriptAnimation(const CModelFile& model,int32_t animationId,int32_t group,
        float seconds,float weight,CAnimationBlendState& blend,
        std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true,
        bool forceNativePartial=false);
    bool sampleScriptAnimation(const CModelFile& model,int32_t animationId,int32_t group,
        float seconds,float weight,CAnimationBlendState& blend,
        std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,
        ePedMotion baseMotion,float basePhase,bool forceNativePartial=false);
    bool sampleCrouchPose(const CModelFile& model,int32_t animationId,int32_t group,
        float seconds,float weight,CAnimationBlendState& blend,
        std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true);
    bool sampleExternalClip(const CModelFile& model,CAnimFile& external,float seconds,
        std::vector<CModelPoint>& points,std::string& error);
    bool sampleExternalNamedClip(const CModelFile& model,CAnimFile& external,
        const std::string& clipName,float seconds,bool loop,
        std::vector<CModelPoint>& points,std::string& error,
        std::vector<std::array<float,16>>* frames=nullptr,
        bool preserveRootVertical=false,CAnimationTransition* transition=nullptr,
        float transitionTime=0.0f);
    bool sampleExternalClimbPose(const CModelFile& model,CAnimFile& external,
        const std::string& clipName,float seconds,bool loop,float sampleTime,
        CAnimationBlendState& blend,std::vector<CModelPoint>& points,std::string& error);
    void crouchWeaponLayer(const CModelFile& model,CAnimationBlendState& state,
        float sampleTime,CAnimationPoseLayer& upper,CPedAimPose& aim);
    bool samplePlayerCrouch(const CModelFile& model,CAnimFile& basicCrouch,
        const CExtendedMovement& stance,bool advanced,float clock,CAnimationBlendState& blend,
        std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true);
    bool samplePlayerCrouch(const CModelFile& model,CAnimFile& basicCrouch,
    const CExtendedMovement& stance,bool advanced,float clock,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,
    const VcsRageIV::WeaponPose& weaponPose);
    bool sampleExternalCrouchPose(const CModelFile& model,CAnimFile& external,
        const std::string& clipName,float seconds,float stanceWeight,float moveWeight,
        std::vector<CModelPoint>& points,std::string& error,
        std::vector<std::array<float,16>>* frames=nullptr);
    bool sampleExternalCrouchPose(const CModelFile& model,CAnimFile& external,
        const std::string& clipName,float seconds,float stanceWeight,float moveWeight,
        std::vector<CModelPoint>& points,std::string& error,
        std::vector<std::array<float,16>>* frames,
        CAnimationBlendState* weaponState,float sampleTime);
    float selectedWeaponClipDuration() const;
    bool hasUpperBodyAction() const;
    bool hasDeathAnimation() const;
    std::string selectedMovementName() const {
        return animation.activeClipIndex()<animation.clips().size()?animation.clips()[animation.activeClipIndex()].name:std::string{};
    }
    bool selectWeaponAction(const CWeaponDefinition& weapon,const std::string& phase,
        bool moving=false,uint32_t serial=0,int pedGroup=-1,bool fighting=false,bool police=false);
    void configureCombatDefinitions(std::vector<CWeaponDefinition>& definitions,
        const CModelFile* model=nullptr);
    std::string selectedActionBank() const;
    std::string selectedActionName() const;
    std::string clipName(ePedMotion motion) const;
    bool locomotionLayer(ePedMotion motion,float phase,float weight,CAnimationPoseLayer& layer);
    float locomotionStride(ePedMotion motion) const;
    float locomotionStrideAtSpeed(float speed) const;
    float locomotionStrideAtSpeed(float speed,const CAnimationBlendState& state,
        const CPlayerRunBank* gaitBank=nullptr) const;
    float locomotionSpeed(ePedMotion motion) const;
    float locomotionDuration(ePedMotion motion) const;
private:
    void updateLocomotionMetrics();
    void setAimPose(const CModelFile& model,CAnimationBlendState& state,
        float delta,float weight,CPedAimPose& aim) const;
    struct GaitDirection {
        std::array<int32_t,2> groups{};
        std::array<float,2> weights{1,0};
        float stride=0;
    };
    GaitDirection gaitDirection(const std::array<float,4>& gait,float forward,float right,
        const CPlayerRunBank* gaitBank=nullptr) const;
    std::string bankDiagnostic;
    CAnimationGroups groups;
    std::map<std::string,std::vector<std::string>> bankClips;
    std::map<std::string,std::map<std::string,uint32_t>> decodedClips;
    void indexDecodedClips();
    uint32_t decodedAssociation(uint32_t group,uint32_t animationId) const;
    std::map<uint32_t,uint32_t> vehicleAnimationGroups;
    bool playerAnimation=false,fullBodyAction=false,weaponUsesArmAim=false;
    bool weaponUsesMovingAim=false,weaponUsesRocketLocomotion=false,weaponIsMelee=false;
    bool reloadUsesAimHold=false;
    std::array<float,3> vcsBarrel{},vcsMuzzle{};
    bool vcsAuthoredArmGrip=false;
    uint32_t sprint=UINT32_MAX;
    int locomotionGroup=-1;
    std::array<std::array<int32_t,3>,3> directionalLocomotionGroups{};
    std::array<std::array<std::array<float,3>,3>,3> directionalStrides{};
    bool zombieMovementPrepared=false;
    float aimPoseTime=0,firePoseStart=0,firePoseEnd=0,reloadDuration=1;
    uint32_t aimAction=UINT32_MAX;
    uint16_t upperAssociationFlags=0,aimAssociationFlags=0;
    CAnimFile animation;
    CAnimFile secondaryAnimation;
    CAnimFile upperAnimation;
    std::map<uint32_t,std::vector<CAnimTrack>> locomotionTracks;
    std::vector<CAnimTrack> vcsJawTracks;
    void addVcsJawLayer(const CAnimationBlendState& state,
        std::vector<CAnimationPoseLayer>& layers,std::vector<uint16_t>& flags) const;
    std::array<std::vector<CAnimKey>,2> runStopRootKeys;
    uint32_t idle = UINT32_MAX, walk = UINT32_MAX, run = UINT32_MAX;
    uint32_t upperAction = UINT32_MAX;
    bool deathAnimationAvailable = false;
    bool lastDeathClipSampled = false;
    std::array<uint32_t,2> nativeCrouchWalk{UINT32_MAX,UINT32_MAX};
    float walkStride = 1.25f;
    float runStride = 2.4f;
    float sprintStride = 3.2f;
    int32_t measuredMilitaryGroup=-1;
    std::array<float,2> militaryStrides{};
    float walkDuration = 1.0f;
    float runDuration = 0.7f;
    float sprintDuration = 0.6f;
};

struct CPadState {
    bool forward = false, backward = false, left = false, right = false, running = true;
    bool sprinting = false;
    bool handbrake = false;
    bool ascend = false, descend = false;
    bool analogMovement = false;
    float analogHorizontal = 0, analogForward = 0;
    // # -1 means that input came from the existing digital/analog movement path.
    int acceleratorPressure = -1, brakePressure = -1;
    float bikeLean=0;
    bool pcControls=false, grab=false, scopeToggle=false, cancelAim=false;
    bool grabCharge=false,grabQuickStrike=false,grabBodyStrike=false;
    CPsychicInput psychic;
    bool weaponFireHeld=false,weaponAimHeld=false;
    float flyingCarPitchKeyboard=0;
    bool nitro=false,hydraulicsToggle=false,hydraulicsAll=false;
    float hydraulicsX=0,hydraulicsY=0;
    int driveBySide=0; // -1 left, +1 right

    std::array<uint8_t,2> vehiclePedalPressures() const {
        if(acceleratorPressure>=0 && brakePressure>=0)
            return {uint8_t(std::clamp(acceleratorPressure,0,255)),
                uint8_t(std::clamp(brakePressure,0,255))};
        if(analogMovement && !(forward&&backward)) {
            const float amount=forwardAmount();
            return {uint8_t(std::lround(std::max(0.0f,amount)*255)),
                uint8_t(std::lround(std::max(0.0f,-amount)*255))};
        }
        return {uint8_t(forward?255:0),uint8_t(backward?255:0)};
    }
    float horizontal() const {
        if(!analogMovement)return float(right)-float(left);
        return (right||left)&&std::isfinite(analogHorizontal)?std::clamp(analogHorizontal,-1.0f,1.0f):0;
    }
    float forwardAmount() const {
        if(!analogMovement)return float(forward)-float(backward);
        return (forward||backward)&&std::isfinite(analogForward)?std::clamp(analogForward,-1.0f,1.0f):0;
    }
    float movementAmount() const {
        return analogMovement?std::min(1.0f,std::hypot(horizontal(),forwardAmount())):1.0f;
    }
};
struct CPedMovement {
    float x = 0, y = 0, heading = 0;
    ePedMotion motion = ePedMotion::Idle;
};
CPedMovement MoveGamePlayer(float x, float y, float heading,
    float cameraYaw, const CPadState& input, float seconds);
float PedModelForwardAngle(const CModelFile& model);

bool LoadGamePedestrian(const CDtzArchive& archive, const std::string& playerName,
    CModelFile& model, std::vector<RgbaImage>& images, std::vector<std::string>& textureNames,
    std::string& modelName, std::string& error);

struct CCameraInput {
    bool up = false, down = false, left = false, right = false, refocus = false;
    bool freeAim = false;
    float yawDelta = 0, pitchDelta = 0;
    bool suspended = false, activity = false;
};
// # A reflected view keeps WASD, camera orbit and the analog stick aligned with the screen.
inline void InvertPlayControls(CPadState& player,
    CCameraInput& camera) {
    std::swap(player.left, player.right);
    if (player.analogMovement) player.analogHorizontal = -player.analogHorizontal;
    std::swap(camera.left, camera.right);
    camera.yawDelta = -camera.yawDelta;
}
struct CGameCamera {
    float yaw = 0, pitch = 15;
};
// # Orbit stays anchored to the player. Refocus independently returns behind their heading.
CGameCamera MoveGameCamera(float yaw, float pitch, float playerHeading,
    const CCameraInput& input, float seconds);

struct CGameModel {
    std::shared_ptr<CGameModel> sharedWheel;
    std::shared_ptr<const CGameModel> standardCharacter;
    CPedStats pedStats;
    eVehicleDomain vehicleDomain = eVehicleDomain::Unknown;
    CVehicleDefinition vehicleDefinition;
    CModelFile model;
    std::string name;
    std::vector<RgbaImage> images;
    std::vector<std::string> textureNames;
    PedSkinTextures halloweenSkinTextures;
    uint64_t geometryIdentity = 0;
    std::vector<uint32_t> materialColors;
};
bool SetHdCharacter(CGameModel& asset,eDtzGameVariant game,bool psp,
    const std::filesystem::path& root,bool enabled,bool hdTextures=false);
bool LoadGameVehicle(const CDtzArchive& archive,uint32_t modelId,
    CGameModel& asset,std::string& error,bool extendedAndSaFeatures=false);
bool LoadAmbientPlaneAssets(const CDtzArchive& archive,
    std::vector<CGameModel>& assets, std::string& error);
bool LoadGamePopulation(const CDtzArchive& archive,
    const CModelFile& player, const std::string& playerName,
    std::vector<CGameModel>& pedestrians,
    std::vector<CGameModel>& vehicles, std::string& error,bool extendedAndSaFeatures=false);

bool FindRequiredGameScm(const std::wstring& dtzPath,const std::wstring& worldPath,
    bool vcs,std::wstring& result,std::string& error);

struct CRetailAsset {
    std::wstring path;
    std::string group;
    uint64_t bytes = 0;
};

struct CRetailAssetIndex {
    std::vector<CRetailAsset> files;
    size_t movieCount = 0;
    size_t audioCount = 0;
    size_t scriptCount = 0;
    size_t modelCount = 0;
    bool truncated = false;
};

CRetailAssetIndex DiscoverRetailAssets(
    const std::wstring& dtzPath, const std::wstring& worldPath,
    const std::wstring& scmPath = {});

bool LoadGameWeapons(const CDtzArchive& archive,
    std::vector<CWeaponDefinition>& definitions,std::vector<CGameModel>& assets,
    std::string& diagnostic);

bool LoadGameWaterTexture(const CDtzArchive& archive,RgbaImage& image,std::string& error);

// # Cutscene requests can pin each already resolved archive entry. SIZE_MAX means a name lookup; for scenes that lookup must be unique.
bool revcsLoadModels(const CDtzArchive& archive,const std::vector<std::string>& names,
    std::vector<CGameModel>& assets,std::string& error,
    const std::vector<size_t>& cutsceneEntries={});

struct CGame;
bool LoadGameCharacterSkin(const CDtzArchive& archive,int32_t model,
    const std::string& name,CGameModel& asset,std::string& error);

bool LoadGameEscalatorStep(const CDtzArchive& archive,uint32_t model,
    CGameModel& asset,std::string& error);
