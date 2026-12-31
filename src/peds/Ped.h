// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/GameTypes.h"

enum class ePedState { Walk, Idle, Flee, Combat, Dead };
struct CRangedAttack {
    bool active = false, reloading = false, reloadPending = false, cancelling = false;
    size_t weapon = SIZE_MAX;
    int32_t animationId = -1;
    float time = 0, blend = 0;
};
struct CInfectedStreetState {
    CVector waypoint{};
    uint32_t leg = 0;
    float wanderSeconds = 0, swing = 0;
    int car = -1;
    bool wandering = false;
};
struct CInfectedHorde {
    CVector focus{};
    float nextCheck = 3, remaining = 0;
    uint32_t serial = 0;
};
struct CZombiePedestrianState {
    CTyrantSlash slash;
    CTyrantCharge charge;
    struct Pursuit {
        int target = -2;
        uint64_t identity = 0;
        bool provoked = false;
        bool usedGapLeap = false;
        float firstHit = 0;
        unsigned hits = 0;
        uint64_t lastShooter = 0;
        uint32_t lastShot = 0;

        bool registerShot(float now, uint64_t shooter, uint32_t serial) {
            if (provoked)
                return false;
            if (hits && lastShooter == shooter && lastShot == serial)
                return false;
            lastShooter = shooter;
            lastShot = serial;
            if (!hits || now - firstHit > 3.f || now < firstHit) {
                hits = 0;
                firstHit = now;
            }
            provoked = ++hits >= 3;
            return provoked;
        }
    } pursuit;
    bool canSprint() const { return runner || (tyrant && pursuit.provoked) || (chainsaw && chainsawProvoked); }
    CTyrantLeap leap;
    CInfectedStreetState street;
    bool active = false;
    bool halloween = false;
    bool chainsaw = false, chainsawProvoked = false, runner = false, sprinting = false, burning = false,
         tyrant = false, lanky = false;
    bool alexia = false, secondLife = false, reinforced = false;
    bool regularBiter() const { return active && !tyrant && !alexia && !chainsaw && !lanky; }
    bool fastBiter() const { return runner && regularBiter(); }
    bool usesZombieGait() const { return active && !alexia; }
    bool victorInReach = false, focusOnVictor = false;
    uint32_t victorApproaches = 0;
    float flameWait = 0;
    float lankyReach = 0;
    uint32_t tackleSequence = 0;
    size_t originalModel = 0, originalWeapon = 0;
    CPedStats originalStats;
    int originalAmmunition = 0, originalMagazine = 0;
    float originalHealth = 0, initialHealth = 0, maximumHealth = 0, originalArmour = 0;
    bool originalHostile = false;
};
enum class eHalloweenSpawn : uint8_t { Unassigned, Survivor, Infected };

struct CPed {
    VcsDismemberment::State dismemberment;
    VcsRagdoll::State ragdoll;
    bool bloodBurst = false, psychicControlled = false;
    int32_t scriptHandle = -1;
    uint64_t speechIdentity = 0;
    uint64_t turfWarActorId = 0;
    int32_t extendedGangIdentity = -1;
    int32_t naturalPedType = -1;
    CCharacterWaterState water;
    CSnowFootstepState snowFootsteps;
    CPedRoutineState routine;
    CWalkPartner partner;
    ePedState state = ePedState::Walk;
    float health = 100, armour = 0, timer = 0;
    float deathTime = 0;
    CCorpseBloodState corpseBlood;
    uint8_t renderAlpha = 255;
    bool populationFadeOut = false;
    CDeathAssociation death;
    CPlayerReactionPose pairedDeathPose;
    float nextVoiceTime = 0, nextVehicleHitTime = 0;
    float winterSlipWait = -1.0f;
    size_t model = 0;
    size_t weapon = 0;
    int ammunition = 60, magazine = 0;
    float weaponCooldown = 0, reloading = 0, fireFlash = 0, combatSpeed = 0;
    bool hostile = false, policePursuing = false, infectedResponder = false;
    bool lawCombatAim = false;
    VcsLawTask::Task lawTask;
    CPoliceTargetMemory lawTarget;
    uint32_t lawSeekNode = UINT32_MAX;
    uint32_t lawBlockedNode = UINT32_MAX;
    float lawSeekBlockedSeconds = 0;
    VcsLawNavigation::Cover lawCover;
    bool lawCoverDuck = false;
    float lawArrestTime = -1;
    bool extendedCrouch = false;
    float extendedCrouchBlend = 0.0f, extendedCrouchTime = 0.0f;
    float policeLastSeenAt = -100000.0f;
    float policeLastHeardAt = -100000.0f;
    CVector policeLastKnownPosition{};
    bool policeLastKnownPositionValid = false, policeCanSeePlayer = false;
    uint64_t policeAssailantIdentity = 0;
    int32_t policeAssailantMissionHandle = -1;
    float policeAssailantUntil = 0;
    bool playOptionHostile = false;
    bool gangPoliceSupport = false;
    uint64_t gangRivalIdentity = 0;
    CZombiePedestrianState zombie;
    CInfectedEncounter infectedEncounter;
    CInfectedTurn infectedTurn;
    bool formingTyrant() const { return infectedTurn.active() && (infectedTurn.tyrant || zombie.tyrant); }
    bool infectedByContact = false, secondRevivalChecked = false;
    bool halloweenDefending = false;
    int32_t halloweenTarget = -1;
    bool halloweenPopulationSpawn = false, halloweenBaxterCivilian = false;
    eHalloweenSpawn halloweenCivilianSpawn = eHalloweenSpawn::Unassigned;
    float halloweenViolenceUntil = 0;
    eServiceRole serviceRole = eServiceRole::Civilian;
    uint64_t serviceVehicleIdentity = 0;
    uint8_t servicePassengerSeat = 0;
    float policeLeaveVehicleAt = -1;
    VcsPoliceVehicle::CrewExit policeCrewExit;
    uint64_t emergencyIdentity = 0, emergencyTarget = 0;
    float emergencyTreatmentTime = 0;
    bool emergencyTreating = false, emergencyScriptOwned = false;
    int32_t emergencyFireHandle = -1;
    uint32_t emergencyFireDeadline = 0;
    uint64_t emergencyFireVehicle = 0;
    bool emergencyExtinguishing = false;
    bool fortBaxterSoldier = false, personallyProvoked = false;
    bool playerDamaged = false, playerKillCounted = false;
    CVector militaryPatrolAnchor;
    VcsBaxterDefense::Assignment baxter;
    CPatrolMember patrol;
    float coughTime = 0;
    unsigned burstShots = 0;
    CVector weaponMuzzle{};
    bool weaponMuzzleValid = false;
    CVector head{};
    bool headValid = false;
    CVector torso{};
    bool torsoValid = false;
    CVector nativeRoot{};
    bool nativeRootValid = false;
    uint32_t shotSerial = 0;
    CMeleeAttack melee;
    CRangedAttack ranged;
    CPedStats stats;
    CPedContactState contact;
    VcsBulletReaction bulletReaction;
    CPedVehicleContactState vehicleContact;
    bool fleeActive = false, fleeFromPlayer = false, fleeWalking = false;
    bool halloweenFear = false;
    CVector fleePosition{};
    uint32_t fleeLastNode = UINT32_MAX, fleeNextNode = UINT32_MAX;
    float fleeRouteTime = 0;
    int32_t threatAnimation = -1;
    float threatAnimationTime = 0, threatTimeRemaining = 0, threatClipDuration = 0, threatBlend = 0;
    bool threatWaiting = false;
    bool penanceDeath = false;
    bool usesTyrantDeath() const;
    bool isPolice(bool vcs) const;
    bool usesPoliceWeaponAnimation(bool vcs, bool psp) const;
    void startFlee(const CVector& source, float seconds, bool followPlayer = false);
    void clearFlee();
    void clearGunThreat();
};
