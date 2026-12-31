// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/animation/PlayerReactions.h"
#include "src/core/Game.h"
#include "src/weapons/Weapon.h"
#include "src/weapons/RiderLanding.h"
#include "src/audio/CharacterSoundEvents.h"
#include "src/audio/AudioRandom.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
constexpr float Radians = 0.01745329251994329577f;

void updatePenanceAudio(CGame& runtime) {
    auto& stare=runtime.penance;
    const float elapsed=runtime.elapsed-stare.start;
    const auto* world=runtime.missionEnvironment;
    const bool audible=runtime.sounds&&!runtime.paused&&!runtime.pauseMenu&&
        (!world||(!world->cutscene.playing&&VcsAudioEventAdmitted(
            world->audioSubsystemEnabled,world->vcsAudioServiceSuppressed)));
    if(!stare.voiceTriggered) {
        stare.voiceTriggered=true;
        if(audible&&(!world||world->playerSpeechEnabled)) {
            CSoundEvent voice(eSound::PenanceVoice);
            StampCharacterSoundEvent(runtime,voice);
            runtime.soundEvents.push_back(voice);
        }
    }
    if(!stare.flameTriggered&&elapsed>=CPenance::ignition) {
        stare.flameTriggered=true;
        if(audible) {
            CSoundEvent flame(eSound::PenanceFlame);
            flame.position=stare.eyePosition(runtime);
            flame.positioned=true;
            flame.speaker=stare.slot;
            flame.speakerIdentity=stare.identity;
            runtime.soundEvents.push_back(flame);
        }
    }
    if(!stare.screamTriggered&&elapsed>=CPenance::reveal) {
        stare.screamTriggered=true;
        if(audible)QueueGrappleScream(runtime,stare.slot,stare.eyePosition(runtime));
    }
}

CPlayerReactionContext reactionContext(const CGame& runtime,
    const CVector& player, float heading, float seconds) {
    CPlayerReactionContext result;
    result.position = player;
    result.heading = heading;
    result.health = runtime.health;
    result.movementSpeed = runtime.movementSpeed;
    result.seconds = seconds;
    result.vcs = runtime.crime.vcs;
    result.now = uint32_t(runtime.elapsed * 1000.0f);
    result.controlFrame = uint32_t(runtime.elapsed * VehicleStepsPerSecond);
    result.onFoot = runtime.occupiedVehicle < 0 &&
        runtime.vehicleAction == eVehicleAction::None && runtime.entryTransition < 0;
    result.grounded = runtime.grounded;
    result.control = runtime.playerControl && !runtime.paused && !runtime.pauseMenu &&
        !runtime.busted && !runtime.wastedActive;
    result.water = runtime.playerWater.active;
    result.extendedMovement = runtime.extendedAndSaFeatures;
    result.advancedCombat = runtime.advancedSaAnimations();
    result.crouched = runtime.extendedMovement.crouched;
    if (runtime.equippedWeapon < runtime.weapons.size()) {
        const auto& weapon = runtime.weapons[runtime.equippedWeapon];
        result.unarmed = weapon.nativeId == 0;
        result.meleeWeapon = weapon.fireType == 0;
        result.meleeReach = weapon.range;
    }
    if (runtime.missionEnvironment) {
        const auto& environment = *runtime.missionEnvironment;
        result.now = environment.gameMilliseconds;
        result.controlFrame = environment.nativeFrameCounter;
        result.control = result.control && environment.control;
        const bool attached = environment.activeVcsCharacterAttachment(0);
        result.onFoot = result.onFoot && !environment.playerPositionFrozen && !attached &&
            (environment.remoteVehicle < 0);
        result.scripted = environment.cutscene.playing || environment.camera.active || environment.playerCutsceneSafe ||
            environment.mobilePhones.count(0) != 0 || environment.pedAnimationRequests.count(0) != 0 ||
            environment.scriptedCharacterAnimations.count(0) != 0;
    }
    return result;
}

CReactionVehicle reactionVehicle(const CGame& runtime,
    const std::vector<CTrafficActor>& actors, size_t slot,bool forEvasion=false) {
    CReactionVehicle result;
    if (slot >= actors.size() || slot >= runtime.vehicles.size()) return result;
    const auto& vehicle = runtime.vehicles[slot];
    const auto& actor = actors[slot];
    result.slot = int32_t(slot);
    result.model = vehicle.nativeDefinition.modelId;
    result.position = actor.position;
    result.heading = actor.yaw;
    result.halfLength = vehicle.halfLength;
    result.halfWidth = vehicle.halfWidth;
    result.height = vehicle.bodyHeight;
    const float angle = actor.yaw * Radians;
    result.velocity = {vehicle.speed * std::cos(angle) - vehicle.lateralSpeed * std::sin(angle),
        vehicle.speed * std::sin(angle) + vehicle.lateralSpeed * std::cos(angle), vehicle.verticalSpeed};
    result.active = vehicle.visible && vehicle.clumpVisible && vehicle.collisionEnabled &&
        !vehicle.craneCarried && !actor.water;
    if(forEvasion&&result.active) {
        bool driven=vehicle.hasDriver||vehicle.missionDriver||vehicle.coopControlled;
        if(!vehicle.coopControlled&&runtime.missionEnvironment&&vehicle.scriptHandle>=0) {
            const auto& environment=*runtime.missionEnvironment;
            const auto car=environment.missionVehicles.find(vehicle.scriptHandle);
            if(car!=environment.missionVehicles.end()&&car->second.driver>=2) {
                const auto driver=environment.missionCharacters.find(car->second.driver);
                if(driver!=environment.missionCharacters.end())
                    driven=driver->second.alive&&driver->second.health>0&&!driver->second.removeFromWorld;
            }
        }
        // # Ignore stationary jitter and empty rolling vehicles for automatic evasion only. Physical collision queries keep the original body.
        const float speedSquared=result.velocity.x*result.velocity.x+result.velocity.y*result.velocity.y;
        result.active=driven&&std::isfinite(speedSquared)&&speedSquared>=.25f;
    }
    return result;
}

CReactionTarget ambientTarget(const CGame& runtime,
    const std::vector<CTrafficActor>& actors, int32_t slot) {
    CReactionTarget result;
    if (slot < 0 || size_t(slot) >= actors.size() || size_t(slot) >= runtime.pedestrians.size())
        return result;
    const auto& ped = runtime.pedestrians[size_t(slot)];
    result.kind = eReactionTargetKind::Ambient;
    result.handle = slot;
    result.model = ped.stats.modelId;
    result.position = actors[size_t(slot)].position;
    result.heading = actors[size_t(slot)].yaw;
    result.health = ped.health;
    result.armour = ped.armour;
    result.eligible = ped.scriptHandle < 0 && ped.health > 0 && !ped.water.active &&
        !ped.bulletReaction.knockdown && !ped.infectedEncounter.active() && !ped.ragdoll.held &&
        (!ped.psychicControlled || ped.ragdoll.impact.pending || ped.ragdoll.impact.balancing) &&
        ped.state != ePedState::Dead && !actors[size_t(slot)].vehicle && !actors[size_t(slot)].water;
    return result;
}

CReactionTarget missionTarget(const CGame& runtime, int32_t handle) {
    CReactionTarget result;
    if (!runtime.missionEnvironment || handle <= 0) return result;
    const auto& environment = *runtime.missionEnvironment;
    const auto found = environment.missionCharacters.find(handle);
    if (found == environment.missionCharacters.end()) return result;
    const auto& character = found->second;
    result.kind = eReactionTargetKind::Mission;
    result.handle = handle;
    result.model = uint32_t(character.model);
    result.position = {character.x, character.y, character.z};
    result.heading = character.heading + 90;
    result.health = character.health;
    result.armour = character.armour;
    const auto combat = runtime.missionCombat.find(handle);
    const bool unavailable = combat != runtime.missionCombat.end() &&
        (combat->second.water.active || combat->second.bulletReaction.knockdown || combat->second.ragdoll.held ||
            (combat->second.psychicControlled && !combat->second.ragdoll.impact.pending &&
                !combat->second.ragdoll.impact.balancing));
    result.eligible = character.alive && character.health > 0 && character.visible &&
        character.vehicle < 0 && !character.attached && !character.positionFrozen &&
        !character.neverTargeted && !character.playerFriend && !character.networkControlled &&
        (character.vcsScriptFlags.acceptsPairedActions) &&
        !character.removeFromWorld && !unavailable && character.animationId < 0 &&
        environment.pedAnimationRequests.count(handle) == 0 &&
        environment.scriptedCharacterAnimations.count(handle) == 0;
    return result;
}

bool canReachTarget(const CWorld& world, const CPlayerReactionContext& context,
    const CReactionTarget& target) {
    if (!target.eligible || context.meleeReach <= 0) return false;
    const float dx = target.position.x - context.position.x;
    const float dy = target.position.y - context.position.y;
    if (std::hypot(dx, dy) > context.meleeReach || std::fabs(target.position.z - context.position.z) >= 1)
        return false;
    const float bearing = std::atan2(dy, dx) / Radians;
    if (std::fabs(std::remainder(bearing - context.heading, 360.0f)) > 60) return false;
    auto from = context.position, to = target.position;
    from.z += 1.1f;
    to.z += 1.1f;
    return TraceNativeSegment(world, from, to) >= 1;
}

CReactionTarget selectedTarget(const CGame& runtime,
    const CPlayerReactionState& state, const CWorld& world,
    const std::vector<CTrafficActor>& pedestrians,
    const CPlayerReactionContext& context, bool targetHeld) {
    if (state.holding()) {
        auto target = state.target.kind == eReactionTargetKind::Ambient ?
            ambientTarget(runtime, pedestrians, state.target.handle) : missionTarget(runtime, state.target.handle);
        // # A shove deliberately separates the pair. Its next root segment starts at the victim's last swept position, even outside the reach of Vic's hands.
        if (context.advancedCombat && state.action == ePlayerReaction::GrabShove && target.eligible &&
            state.elapsed + std::min(context.seconds, .1f) * state.playbackSpeed >= state.duration) {
            uint8_t surface = 0;
            const auto& p = target.position;
            target.supported = TraceNativeGround(world, {p.x, p.y, p.z + .36f},
                {p.x, p.y, p.z - .45f}, surface) < 1.0f;
        }
        const bool separating = state.action == ePlayerReaction::GrabShoveRecovery ||
            state.action == ePlayerReaction::GrabShoveLanding ||
            state.action == ePlayerReaction::GrabShove ||
            state.action == ePlayerReaction::GrabHeavyPunch ||
            state.action == ePlayerReaction::GrabRelease ||
            state.action == ePlayerReaction::RearGrabRelease;
        const auto& reference = separating ? state.target.position : context.position;
        const float distance = std::hypot(target.position.x - reference.x, target.position.y - reference.y);
        if (distance > std::max(context.meleeReach, state.gripDistance) ||
            std::fabs(target.position.z - reference.z) >= 1) target.eligible = false;
        return target;
    }
    if (!targetHeld || !context.unarmed) return {};
    if (runtime.targetedPed >= 0) return ambientTarget(runtime, pedestrians, runtime.targetedPed);
    if (runtime.missionEnvironment) {
        const auto& target = runtime.missionEnvironment->playerTarget;
        if (target.kind == CScriptWorld::TargetKind::Character)
            return missionTarget(runtime, target.handle);
        if (target.kind != CScriptWorld::TargetKind::None) return {};
    }
    CReactionTarget closest;
    float best = std::numeric_limits<float>::infinity();
    const auto consider = [&](const CReactionTarget& candidate) {
        if (!canReachTarget(world, context, candidate)) return;
        const float distance = std::hypot(candidate.position.x - context.position.x,
            candidate.position.y - context.position.y);
        if (distance < best) { best = distance; closest = candidate; }
    };
    for (size_t slot = 0; slot < pedestrians.size() && slot < runtime.pedestrians.size(); ++slot)
        consider(ambientTarget(runtime, pedestrians, int32_t(slot)));
    if (runtime.missionEnvironment)
        for (const auto& entry : runtime.missionEnvironment->missionCharacters)
            consider(missionTarget(runtime, entry.first));
    return closest;
}

void applyGrabContact(CGame& runtime, const CReactionTarget& target,
    bool fatal, float nativeDamage, uint8_t contactCue, const CPlayerReactionPose& terminalPose) {
    if (runtime.equippedWeapon >= runtime.weapons.size()) return;
    const auto& weapon = runtime.weapons[runtime.equippedWeapon];
    const auto rememberFatalPose = [&](CPlayerReactionPose& pose) {
        pose = terminalPose;
        pose.repeat = false;
        runtime.statistics["NecksSnapped"] += 1;
    };
    const float strength = runtime.playerStats.valid ? runtime.playerStats.attackStrength : 1;
    float damage = (nativeDamage >= 0 ? nativeDamage : weapon.damage) * strength;
    if (!std::isfinite(damage) || (!fatal && damage <= 0)) return;
    if (target.kind == eReactionTargetKind::Ambient && target.handle >= 0 &&
        size_t(target.handle) < runtime.pedestrians.size()) {
        const auto& ped = runtime.pedestrians[size_t(target.handle)];
        if (ped.stats.modelId != target.model) return;
        if (fatal) {
            const float weakness = ped.stats.valid ? std::clamp(ped.stats.defendWeakness, 0.35f, 3.0f) : 1;
            damage = std::max(damage, (ped.health + ped.armour) / weakness);
        }
        DamageGamePedWithMelee(runtime, size_t(target.handle), damage, target.position,
            weapon, runtime.playerPosition);
        auto& damaged = runtime.pedestrians[size_t(target.handle)];
        if (fatal && target.health > 0 && damaged.health <= 0)
            rememberFatalPose(damaged.pairedDeathPose);
    } else if (target.kind == eReactionTargetKind::Mission && runtime.missionEnvironment) {
        const auto found = runtime.missionEnvironment->missionCharacters.find(target.handle);
        if (found == runtime.missionEnvironment->missionCharacters.end() ||
            uint32_t(found->second.model) != target.model) return;
        const auto& character = found->second;
        const bool critical = fatal && character.suffersCriticalHits && character.criticalHits;
        if (critical) {
            const float weakness = character.pedStat >= 0 ? character.behavior.statDefendWeakness : 1;
            if (std::isfinite(weakness) && weakness > 0)
                damage = std::max(damage, (character.health + character.armour) / weakness);
        }
        CMissionCharacterDamage request;
        request.handle = target.handle;
        request.model = int32_t(target.model);
        request.amount = damage;
        request.playerAttack = true;
        request.kind = 16;
        request.weapon = weapon.nativeId;
        request.sourceKind = uint8_t(CScriptWorld::DamageSourceKind::Character);
        request.sourceHandle = 0;
        request.critical = critical;
        request.attackTime = runtime.elapsed;
        if (!runtime.routeMissionCharacterDamage || !runtime.routeMissionCharacterDamage(request))
            ApplyMissionCharacterDamage(runtime, request);
        const auto damaged = runtime.missionEnvironment->missionCharacters.find(target.handle);
        if (fatal && target.health > 0 && damaged != runtime.missionEnvironment->missionCharacters.end() &&
            damaged->second.health <= 0)
            rememberFatalPose(runtime.missionCombat[target.handle].pairedDeathPose);
        runtime.crime.report(eCrime::Assault, target.position, runtime.elapsed,
            character.type == 6, uint32_t(target.handle));
    } else return;
    CSoundEvent sound(eSound::Melee);
    sound.position = target.position;
    sound.positioned = true;
    sound.weapon = int(runtime.equippedWeapon);
    if (contactCue) sound.nativePedAudioEvent = contactCue;
    runtime.soundEvents.push_back(sound);
}
}

CReactionVehicle PlayerReactionVehicle(const CGame& runtime,
    const std::vector<CTrafficActor>& vehicles, size_t slot) {
    return reactionVehicle(runtime, vehicles, slot);
}

void NotifyPlayerVehicleAnnoyance(CGame& runtime,
    CPlayerReactionState& state, const std::vector<CTrafficActor>& vehicles,
    size_t slot, uint32_t serial, bool policeEvent) {
    auto context = reactionContext(runtime, runtime.playerPosition, 0, 1.0f / VehicleStepsPerSecond);
    context.firing = runtime.playerMelee.active || runtime.elapsed == runtime.playerLastShotTime;
    if (!state.temperInitialized) {
        state.temper = runtime.playerStats.valid ? runtime.playerStats.temper : 50;
        state.temperInitialized = true;
    }
    NotifyPlayerVehicleAnnoyance(state, context, reactionVehicle(runtime, vehicles, slot), serial, policeEvent);
}

bool RequestScriptedPlayerEvasiveDive(CGame& runtime,
    int32_t vehicle, std::string& error) {
    if (!runtime.missionEnvironment) {
        error = "The player evasive dive requires the live mission world.";
        return false;
    }
    auto& world = *runtime.missionEnvironment;
    const auto found = world.missionVehicles.find(vehicle);
    if (found == world.missionVehicles.end() || found->second.deleted) {
        error = "Evasive dive requires an existing vehicle.";
        return false;
    }
    // # 41C128 forces SetEvasiveDive; 1FD9E0 tests physical ped control, independently of the script's disabled player input or camera.
    if (!(world.health > 0) || !(runtime.health > 0) || runtime.wastedActive || runtime.busted ||
        runtime.occupiedVehicle >= 0 || world.inVehicle || runtime.entryTransition >= 0 ||
        runtime.vehicleAction != eVehicleAction::None || world.activeVcsCharacterAttachment(0) ||
        runtime.vehicleExitPose.active || runtime.playerJetSkiFallActive ||
        !runtime.grounded || runtime.jumpLaunching || runtime.landingTime > 0 ||
        runtime.playerReaction.action == ePlayerReaction::EvadeDive) return true;
    std::array<float,3> velocity = found->second.velocity;
    if (world.vehicleWorldVelocity && !world.vehicleWorldVelocity(vehicle, velocity)) {
        error = "The evasive target vehicle has no live velocity.";
        return false;
    }
    if (!std::isfinite(velocity[0]) || !std::isfinite(velocity[1])) {
        error = "The evasive target velocity is non-finite.";
        return false;
    }
    if (!runtime.reactionBindings.duration || !runtime.reactionBindings.rootDelta ||
        !(runtime.reactionBindings.duration(146, 0) > 0)) {
        error = "The native player EV_dive animation and root track are unavailable.";
        return false;
    }
    const uint8_t direction = world.playerVcsScriptFlags.evasiveDirection;
    const uint32_t random = direction == 0 ? world.nextNativeRandom() : 0;
    const float heading = VcsForcedEvasionHeading(velocity[0], velocity[1], direction, random);
    if (!BeginScriptedPlayerEvasiveDive(runtime.playerReaction, heading, runtime.reactionBindings)) {
        error = "The native player evasive dive could not start.";
        return false;
    }
    runtime.playerReaction.playerHealth = world.health;
    world.playerWalkTask.clear();
    world.heading = heading - 90;
    ClearGameTarget(runtime);
    error.clear();
    return true;
}

bool UpdatePlayerCombatReactions(CGame& runtime,
    CPlayerReactionState& state, const CPlayerReactionBindings& bindings,
    const CWorld& world, std::vector<CTrafficActor>& pedestrians,
    const std::vector<CTrafficActor>& vehicles, CVector& player,
    float& heading, bool& jump, bool& interact, bool targetHeld, bool& fire, bool& reload,
    bool forward, float seconds) {
    if(PlayerBulletReactionActive(runtime)) {
        state.clearAction();runtime.playerMelee={};
        runtime.jumpButtonHeld=jump;
        jump=false;interact=false;fire=false;reload=false;
        runtime.movementSpeed=0;runtime.playerMoveBlend=0;
        return true;
    }
    const auto context = reactionContext(runtime, player, heading, seconds);
    auto target = selectedTarget(runtime, state, world, pedestrians, context,
        targetHeld || runtime.pcGrabHeld);
    if (!state.holding() && target.eligible && !canReachTarget(world, context, target)) target.eligible = false;
    std::vector<CReactionVehicle> candidates;
    if (!state.holding()) {
        candidates.reserve(std::min(vehicles.size(), runtime.vehicles.size()));
        for (size_t slot = 0; slot < vehicles.size() && slot < runtime.vehicles.size(); ++slot)
            candidates.push_back(reactionVehicle(runtime, vehicles, slot,true));
    }
    CPlayerReactionInput input{jump, runtime.pcCombatControls ? false : interact,
        fire, targetHeld, forward, runtime.pcGrabHeld,
        runtime.pcCancelAim, runtime.pcCombatControls, runtime.pcGrabCharge,
        runtime.pcGrabQuickStrike, runtime.pcGrabBodyStrike};
    const bool staring=runtime.penance.update(runtime,target,context.control&&context.unarmed&&
        !input.cancel&&!context.water&&context.grounded&&runtime.health>=state.playerHealth&&!context.scripted);
    if(staring) {
        input={};
        input.target=true;
        input.pcControls=true;
        jump=interact=fire=reload=false;
    }
    const auto result = UpdatePlayerReaction(state, context, input,
        target.kind == eReactionTargetKind::None ? nullptr : &target, candidates, bindings);
    if (result.consumeJump) { jump = false; runtime.jumpButtonHeld = input.jump; }
    if (result.consumeInteract) interact = false;
    if (result.consumeFire) { fire = false; reload = false; runtime.playerMelee = {}; }
    if (result.releasedTarget) ClearGameTarget(runtime);
    if (!result.ownsMovement) return false;
    if (state.holding()) {
        runtime.playerAiming = true;
        runtime.targetVisible = true;
        runtime.targetLockRequested = true;
        runtime.targetWeapon = runtime.equippedWeapon;
        runtime.targetedPed = target.kind == eReactionTargetKind::Ambient ? target.handle : -1;
        runtime.targetPosition = target.position;
        runtime.targetPosition.z += 1.0f;
        if (runtime.missionEnvironment) {
            auto& selected = runtime.missionEnvironment->playerTarget;
            selected = {};
            if (target.kind == eReactionTargetKind::Mission) {
                selected.kind = CScriptWorld::TargetKind::Character;
                selected.handle = target.handle;
            }
        }
        float maximumHealth = 100.0f;
        if (target.kind == eReactionTargetKind::Mission && runtime.missionEnvironment) {
            const auto character = runtime.missionEnvironment->missionCharacters.find(target.handle);
            if (character != runtime.missionEnvironment->missionCharacters.end())
                maximumHealth = std::max(1.0f, character->second.maximumHealth);
        }
        runtime.targetIndicator.update(runtime.targetedPed,
            uint8_t(target.kind == eReactionTargetKind::Mission ?
                CScriptWorld::TargetKind::Character : CScriptWorld::TargetKind::None),
            target.handle, target.health / maximumHealth, context.controlFrame);
    }
    runtime.movementSpeed = 0;
    runtime.playerMoveBlend = 0;
    runtime.playerSprintBlend = 0;
    runtime.playerSprintActive = false;
    if (state.holding()) {
        runtime.extendedMovement.cancel();
        runtime.extendedMovement.crouched = false;
        runtime.extendedMovement.crouchStanceBlend = 0;
        runtime.extendedMovement.crouchMoveBlend = 0;
        runtime.playerCrouchPose = {};
    }
    ResetPlayerSprint(runtime);
    runtime.playerStopVariant = -1;
    runtime.playerStopTime = 0;
    runtime.jumpLaunching = false;
    heading = state.heading;
    auto next = player;
    next.x += result.displacement.x;
    next.y += result.displacement.y;
    const int ignoredPed = target.kind == eReactionTargetKind::Ambient ? target.handle : -1;
    const int ignoredMissionPed = target.kind == eReactionTargetKind::Mission ? target.handle : -1;
    const bool movePair = result.victimPose.animation >= 0 && target.kind != eReactionTargetKind::None &&
        (!result.releasedTarget || context.advancedCombat);
    const auto movement = MoveGameCharacter(world, runtime, player, next, ignoredPed,
        false, true, true, -1, movePair ? ignoredMissionPed : -1);
    if (movePair) {
        auto nextVictim = target.position;
        nextVictim.x += result.victimDisplacement.x;
        nextVictim.y += result.victimDisplacement.y;
        const auto victimMovement = MoveGameCharacter(world, runtime,
            target.position, nextVictim, ignoredPed, false, true, true, -1, ignoredMissionPed);
        if (!victimMovement.clear || victimMovement.blocked || !movement.clear || movement.blocked) {
            state.clearAction();
            ClearGameTarget(runtime);
            return true;
        }
        player = movement.position;
        if (state.holding()) state.target.position = victimMovement.position;
        target.position = victimMovement.position;
        const float victimHeading = state.heading + (result.victimFacesForward ? 0 : 180);
        const auto ownPairedPose = [](auto& victim) {
            victim.melee = {};
            victim.ranged = {};
            victim.bulletReaction = {};
            victim.contact.clear();
            if (victim.ragdoll.impact.pending || victim.ragdoll.impact.balancing) {
                victim.ragdoll = {};
                victim.psychicControlled = false;
            }
        };
        if (target.kind == eReactionTargetKind::Ambient && target.handle >= 0 &&
            size_t(target.handle) < pedestrians.size()) {
            auto& actor = pedestrians[size_t(target.handle)];
            actor.position = victimMovement.position;
            actor.yaw = victimHeading;
            if (size_t(target.handle) < runtime.movementPedestrians.size())
                runtime.movementPedestrians[size_t(target.handle)] = actor.position;
            auto& ped = runtime.pedestrians[size_t(target.handle)];
            ownPairedPose(ped);
            ped.combatSpeed = 0;
        } else if (target.kind == eReactionTargetKind::Mission && runtime.missionEnvironment) {
            auto& character = runtime.missionEnvironment->missionCharacters.at(target.handle);
            character.x = victimMovement.position.x;
            character.y = victimMovement.position.y;
            character.z = victimMovement.position.z;
            character.heading = victimHeading - 90;
            character.movementSpeed = 0;
            auto& combat = runtime.missionCombat[target.handle];
            ownPairedPose(combat);
            character.psychicControlled = combat.psychicControlled;
            combat.nativeRootValid = false;
        }
    } else if (movement.clear) player = movement.position;
    runtime.playerPosition = player;
    if(staring&&runtime.penance.active(runtime))updatePenanceAudio(runtime);
    if(staring&&runtime.penance.active(runtime)&&runtime.elapsed-runtime.penance.start>=CPenance::impact) {
        const size_t slot=size_t(runtime.penance.slot);
        runtime.penance.slot=-1;
        if(runtime.equippedWeapon<runtime.weapons.size()) {
            auto& ped=runtime.pedestrians[slot];
            const float weakness=ped.stats.valid?ped.stats.defendWeakness:1.f;
            const float damage=std::isfinite(weakness)&&weakness>0?(ped.health+ped.armour+1.f)/weakness:0.f;
            DamageGamePedWithMelee(runtime,slot,damage,target.position,
                runtime.weapons[runtime.equippedWeapon],runtime.playerPosition,true);
            if(ped.health<=0) {
                ped.penanceDeath=true;
                runtime.riderWeapon.rewardPenance();
                ped.pairedDeathPose={};
                ped.ragdoll={};
                ped.bulletReaction={};
                ped.deathTime=0;
                ped.corpseBlood.suppressPool=true;
            }
        }
        state.clearAction();
        ClearGameTarget(runtime);
        return true;
    }
    if (result.damageContact) {
        auto terminalPose = result.victimPose;
        if (result.fatalContact) { terminalPose.animation = 311; terminalPose.group = 63; }
        if (bindings.duration)
            terminalPose.seconds = std::max(0.0f, bindings.duration(terminalPose.animation, terminalPose.group) - 0.001f);
        using Action=ePlayerReaction;
        const bool launch=runtime.riderVicActive()&&target.kind==eReactionTargetKind::Ambient&&
            size_t(target.handle)<pedestrians.size()&&size_t(target.handle)<runtime.pedestrians.size()&&
            (result.contactAction==Action::GrabHeavyPunch||result.contactAction==Action::GrabShove||
             result.contactAction==Action::RearGrabKnee);
        const auto vitality=[&]() {
            const auto& ped=runtime.pedestrians[size_t(target.handle)];
            return ped.health+ped.armour;
        };
        const float before=launch?vitality():0;
        applyGrabContact(runtime, target, result.fatalContact, result.damage, result.contactAudioEvent, terminalPose);
        const bool shove=result.contactAction==Action::GrabShove&&result.damage==0;
        if(launch&&(vitality()<before||(shove&&before>0))) {
            const auto strike=result.contactAction==Action::GrabShove?eRiderStrike::Throw:
                result.contactAction==Action::GrabHeavyPunch?eRiderStrike::HeavyPunch:eRiderStrike::Kick;
            // # Release the pair before the next animation frame can pull the victim back.
            if(RiderLaunch(runtime,size_t(target.handle),pedestrians[size_t(target.handle)],player,strike)) {
                state.clearAction();
                ClearGameTarget(runtime);
            }
        }
    }
    return true;
}

void UpdatePlayerCombatControls(CGame& runtime,
    const CPadState& input, bool aiming) {
    const int32_t weapon = runtime.equippedWeapon < runtime.weapons.size() ?
        runtime.weapons[runtime.equippedWeapon].nativeId : -1;
    const bool available = runtime.playerControl && runtime.health > 0 && !runtime.wastedActive &&
        !runtime.busted && !runtime.paused && !runtime.pauseMenu && !runtime.playerWater.active &&
        runtime.occupiedVehicle < 0 && runtime.vehicleAction == eVehicleAction::None &&
        (!runtime.missionEnvironment || (runtime.missionEnvironment->control &&
            !runtime.missionEnvironment->cutscene.playing && !runtime.missionEnvironment->camera.active));
    runtime.pcCombatControls = input.pcControls;
    runtime.pcGrabHeld = (input.grab && available) && weapon == 0;
    const bool grabbingAvailable = (available && input.pcControls) && weapon == 0;
    runtime.pcGrabCharge = grabbingAvailable && input.grabCharge;
    runtime.pcGrabQuickStrike = grabbingAvailable && input.grabQuickStrike;
    runtime.pcGrabBodyStrike = grabbingAvailable && input.grabBodyStrike;
    runtime.pcCancelAim = input.cancelAim;
    const bool pressed = input.scopeToggle && !runtime.equalizerScopeHeld;
    runtime.equalizerScopeHeld = input.scopeToggle;
    runtime.penance.request=pressed&&grabbingAvailable&&runtime.penance.enabled;
    if(!available||!runtime.penance.enabled||weapon!=0||input.cancelAim)runtime.penance.slot=-1;
    if ((weapon != runtime.combatControlWeapon || !available) || weapon != 31)
        runtime.equalizerScope = false;
    runtime.combatControlWeapon = weapon;
    if ((available && input.pcControls) && weapon == 31 && aiming && pressed)
        runtime.equalizerScope = !runtime.equalizerScope;
    if (input.cancelAim) runtime.equalizerScope = false;
    if ((!runtime.equalizerScope || !aiming) && runtime.manualAimMode == 7 && weapon == 31 &&
        (!runtime.missionEnvironment || !runtime.missionEnvironment->manualAim.forced)) {
        runtime.manualAimActive = false;
        runtime.manualAimMode = 0;
    }
}

CNativeFightMove PlayerNativePairedMove(const CGame& runtime,
    uint32_t entry) {
    for (const auto& weapon : runtime.weapons)
        if (weapon.nativeId == 0 && entry < weapon.nativePairedMoves.size())
            return weapon.nativePairedMoves[entry];
    return {};
}

int32_t PlayerWeaponManualAimMode(const CGame& runtime,
    int32_t weapon) {
    if (runtime.pcCombatControls && weapon == 31 && !runtime.equalizerScope) return 0;
    return WeaponManualAimMode(weapon);
}

bool EqualizerUsesNormalAim(const CGame& runtime) {
    return runtime.pcCombatControls && !runtime.equalizerScope &&
        runtime.equippedWeapon < runtime.weapons.size() &&
        runtime.weapons[runtime.equippedWeapon].nativeId == 31;
}

bool PlayerUsesBareHands(const CGame& runtime) {
    return runtime.equippedWeapon < runtime.weapons.size() &&
        runtime.equippedWeapon < runtime.inventory.size() &&
        runtime.inventory[runtime.equippedWeapon].owned &&
        runtime.weapons[runtime.equippedWeapon].nativeId == 0;
}

CPlayerReactionPose HeldVictimPose(const CGame& runtime,
    eReactionTargetKind kind, int32_t handle, uint32_t model,
    const CPlayerReactionPose& terminalPose) {
    if (PlayerReactionHoldsTarget(runtime.playerReaction, kind, handle, model))
        return PlayerReactionPose(runtime.playerReaction, true);
    return terminalPose;
}
