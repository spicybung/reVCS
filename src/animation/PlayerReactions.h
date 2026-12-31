// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/World.h"
#include "src/weapons/MeleeData.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

enum class ePlayerReaction : uint8_t {
    None, EvadeDive, CarGesture, GrabStart, GrabHold, GrabWalk,
    GrabJab, GrabStomachPunch, GrabWindup, GrabHeavyPunch, GrabShove, GrabShoveRecovery, GrabShoveLanding, GrabRelease, RearGrabStart,
    RearGrabHold, RearGrabJabHigh, RearGrabJabLow, RearGrabKnee, RearGrabRelease,
    RearGrabNeckBreak, RearGrabNeckBreakEnd
};

enum class eReactionTargetKind : uint8_t { None, Ambient, Mission };

struct CReactionTarget {
    eReactionTargetKind kind = eReactionTargetKind::None;
    int32_t handle = -1;
    uint32_t model = 0;
    CVector position;
    float heading = 0, health = 0, armour = 0;
    bool eligible = false, supported = false;
};

struct CReactionVehicle {
    int32_t slot = -1;
    uint32_t model = 0;
    CVector position, velocity;
    float heading = 0, halfLength = 0, halfWidth = 0, height = 0;
    bool active = false;
};

class CPedAnimations;
class CModelFile;
float FrontGripDistance(CPedAnimations& animation,
    const CModelFile& player, const CModelFile& victim);

struct CPlayerReactionBindings {
    std::function<float(int32_t, int32_t)> duration;
    std::function<float(int32_t, int32_t, uint32_t)> contactTime;
    // # Local forward, right and up displacement from the actual root track.
    std::function<CVector(int32_t, int32_t, float, float)> rootDelta;
    std::function<bool(int32_t, int32_t, uint16_t&)> associationFlags;
    std::function<CNativeFightMove(uint32_t)> fightMove;
    std::function<float(const CReactionTarget&)> frontGripDistance;
};

struct CPlayerReactionContext {
    CVector position;
    float heading = 0, health = 0, movementSpeed = 0, meleeReach = 0;
    float seconds = 0;
    uint32_t now = 0, controlFrame = 0;
    bool vcs = true, onFoot = true, grounded = true, control = true;
    bool water = false, scripted = false, unarmed = false, meleeWeapon = false;
    bool firing = false, crouched = false, extendedMovement = false, advancedCombat = false;
};

struct CPlayerReactionInput {
    bool jump = false, interact = false, fire = false, target = false;
    bool forward = false, grab = false, cancel = false;
    bool pcControls = false, chargeStrike = false, quickStrike = false, bodyStrike = false;
};

struct CPlayerReactionPose {
    int32_t group = 0, animation = -1;
    float seconds = 0, blendRate = 8;
    bool repeat = false;
};

struct CPlayerReactionState {
    ePlayerReaction action = ePlayerReaction::None;
    CReactionTarget target;
    CReactionVehicle evadingVehicle;
    uint32_t lastControlFrame = UINT32_MAX;
    uint32_t annoyanceSerial = 0, gestureExpiresAt = 0;
    uint8_t evadeFrames = 0, temper = 50;
    bool temperInitialized = false, gesturePending = false, vcs = true;
    bool jumpHeld = false, interactHeld = false, fireHeld = false, grabHeld = false;
    bool chargeHeld = false, quickStrikeHeld = false, bodyStrikeHeld = false;
    bool latchedGrip = false, snapAfterGrab = false;
    bool contactApplied = false, scriptForcedDive = false;
    float elapsed = 0, duration = 0, victimDuration = 0, contactAt = -1, heading = 0;
    float playerHealth = 0, gripDistance = 0, playerAnimationDuration = 0;
    float frontGripDistance = 0;
    float playbackSpeed = 1, contactDamage = -1, contactWindowStart = 0, blendRate = 8;
    int32_t playerAnimation = -1, victimAnimation = -1;
    ePlayerReaction queuedAction = ePlayerReaction::None;
    uint8_t contactAudioEvent = 0;

    bool active() const { return action != ePlayerReaction::None; }
    bool scriptedDive() const { return action == ePlayerReaction::EvadeDive && scriptForcedDive; }
    bool holding() const;
    bool rearGrip() const;
    void clearAction();
    void reset();
};

struct CPlayerReactionResult {
    bool ownsMovement = false, consumeJump = false, consumeInteract = false;
    bool consumeFire = false, damageContact = false, fatalContact = false;
    ePlayerReaction contactAction = ePlayerReaction::None;
    bool releasedTarget = false;
    uint8_t contactAudioEvent = 0;
    bool victimFacesForward = false;
    float damage = -1;
    CVector displacement, victimDisplacement;
    CPlayerReactionPose playerPose, victimPose;
};

uint8_t AnnoyPlayerTemper(uint8_t temper, bool policeEvent);
void NotifyPlayerVehicleAnnoyance(CPlayerReactionState& state,
    const CPlayerReactionContext& context, const CReactionVehicle& vehicle,
    uint32_t serial, bool policeEvent = false);
bool VehicleThreatensPlayer(const CReactionVehicle& vehicle,
    const CPlayerReactionContext& context);
bool SweptVehicleTouchesPlayer(const CReactionVehicle& previous,
    const CReactionVehicle& current, const CVector& playerFrom,
    const CVector& playerTo, float playerRadius = .33f, float playerHeight = 1.8f);
void ArmPlayerEvasion(CPlayerReactionState& state,
    const CReactionVehicle& vehicle);
float VcsForcedEvasionHeading(float velocityX, float velocityY,
    uint8_t direction, uint32_t random);
bool BeginScriptedPlayerEvasiveDive(CPlayerReactionState& state,
    float heading, const CPlayerReactionBindings& bindings);
CPlayerReactionPose PlayerReactionPose(const CPlayerReactionState& state,
    bool victim = false);
CPlayerReactionResult UpdatePlayerReaction(CPlayerReactionState& state,
    const CPlayerReactionContext& context, const CPlayerReactionInput& input,
    const CReactionTarget* selectedTarget,
    const std::vector<CReactionVehicle>& vehicles,
    const CPlayerReactionBindings& bindings);

struct CGame;
struct CPadState;
void UpdatePlayerCombatControls(CGame& runtime,
    const CPadState& input, bool aiming);
CNativeFightMove PlayerNativePairedMove(const CGame& runtime,
    uint32_t entry);
int32_t PlayerWeaponManualAimMode(const CGame& runtime,
    int32_t weapon);
bool EqualizerUsesNormalAim(const CGame& runtime);
bool PlayerUsesBareHands(const CGame& runtime);
CPlayerReactionPose HeldVictimPose(const CGame& runtime,
    eReactionTargetKind kind, int32_t handle, uint32_t model,
    const CPlayerReactionPose& terminalPose);
bool RequestScriptedPlayerEvasiveDive(CGame& runtime,
    int32_t vehicle, std::string& error);
CReactionVehicle PlayerReactionVehicle(const CGame& runtime,
    const std::vector<CTrafficActor>& vehicles, size_t slot);
void NotifyPlayerVehicleAnnoyance(CGame& runtime,
    CPlayerReactionState& state, const std::vector<CTrafficActor>& vehicles,
    size_t slot, uint32_t serial, bool policeEvent = false);
bool UpdatePlayerCombatReactions(CGame& runtime,
    CPlayerReactionState& state, const CPlayerReactionBindings& bindings,
    const CWorld& world, std::vector<CTrafficActor>& pedestrians,
    const std::vector<CTrafficActor>& vehicles, CVector& player,
    float& heading, bool& jump, bool& interact, bool targetHeld, bool& fire, bool& reload,
    bool forward, float seconds);
bool PlayerReactionHoldsTarget(const CPlayerReactionState& state,
    eReactionTargetKind kind, int32_t handle, uint32_t model);
