// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Game.h"
#include "src/peds/AmbientRoutines.h"
#include "src/peds/PedDamage.h"
#include "src/control/RunningScript.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

inline void RiderFall(CGame& runtime,size_t index,
    const CTrafficActor& actor,float x,float y,float speed,float lift,uint32_t downTime) {
    auto& ped=runtime.pedestrians[index];
    auto* environment = runtime.missionEnvironment;
    const uint32_t now = environment ? environment->gameMilliseconds : runtime.trafficClockMilliseconds;
    const auto duration = [&](int32_t animation, float fallback) {
        if (environment && environment->animationDuration) {
            const float value = environment->animationDuration(0, animation);
            if (std::isfinite(value) && value > 0) return value;
        }
        if (runtime.reactionBindings.duration) {
            const float value = runtime.reactionBindings.duration(animation, 0);
            if (std::isfinite(value) && value > 0) return value;
        }
        return fallback;
    };

    CVcsPedFallState fall;
    fall.fallAnimation = 28 + NativeHitDirection(actor.yaw, -x, -y);
    uint16_t flags = 0;
    if ((!environment || !environment->animationAssociationFlags ||
        !environment->animationAssociationFlags(0, fall.fallAnimation, flags)) &&
        runtime.reactionBindings.associationFlags)
        runtime.reactionBindings.associationFlags(fall.fallAnimation, 0, flags);
    fall.getUpAnimation = VcsPedGetUpAnimation(flags);
    fall.fallDuration = duration(fall.fallAnimation, .8f);
    fall.getUpDuration = duration(fall.getUpAnimation, 1.0f);
    fall.velocity = {x * speed, y * speed, lift};

    auto& reaction = ped.bulletReaction;
    if (!reaction.entitySeedInitialized) {
        reaction.entitySeed = environment ? uint8_t(environment->nextNativeRandom()) : uint8_t(index);
        reaction.entitySeedInitialized = true;
    }
    fall.getUpAfter = VcsPedGetUpDeadline(now, fall.fallDuration, reaction.entitySeed,
        environment ? environment->nativeFrameCounter : 0, downTime);
    reaction.fall = fall;
    reaction.knockdown = true;
    reaction.vehicleImpact = reaction.winterSlip = reaction.dying = reaction.recoveryBlocked = false;
    reaction.sourceVehicleIdentity = 0;
    reaction.animation = fall.fallAnimation;
    reaction.startedAt = runtime.elapsed;
    reaction.duration = fall.fallDuration;

    InterruptAmbientRoutine(runtime, index);
    if(ped.health>0)ped.state = ePedState::Idle;
    ped.clearGunThreat();
    ped.clearFlee();
    ped.melee = {};
    ped.ranged = {};
    ped.contact.clear();
    ped.combatSpeed = ped.fireFlash = 0;
    ped.zombie.sprinting = false;
    ped.zombie.charge = {};
    ped.zombie.slash = {};
    ped.ragdoll.impact = {};
}

enum class eRiderStrike { Kick, HeavyPunch, Throw };

inline bool RiderLaunch(CGame& runtime,size_t index,
    const CTrafficActor& actor,CVector origin,eRiderStrike strike) {
    if(!runtime.riderVicActive()||index>=runtime.pedestrians.size()||actor.vehicle||actor.water)return false;
    auto& ped=runtime.pedestrians[index];
    if(ped.scriptHandle>=0||ped.zombie.tyrant||ped.water.active||ped.serviceVehicleIdentity||
        ped.infectedEncounter.active()||ped.infectedTurn.scheduled()||ped.ragdoll.held||
        ped.baxter.active()||ped.psychicControlled||!std::isfinite(actor.yaw))return false;
    const float dx=actor.position.x-origin.x,dy=actor.position.y-origin.y;
    const float distance=std::hypot(dx,dy);
    if(!std::isfinite(distance)||distance<.001f)return false;
    const float x=dx/distance,y=dy/distance;
    const float speed=strike==eRiderStrike::Throw?10.f:strike==eRiderStrike::HeavyPunch?8.f:6.f;
    const float lift=strike==eRiderStrike::Throw?4.8f:3.6f;
    if(runtime.ragdollEnabled&&!ped.ragdoll.failed) {
        auto& impact=ped.ragdoll.impact;
        impact={};
        impact.direction={x,y,0};
        impact.impulse={speed*x,speed*y,lift};
        impact.launch=impact.melee=impact.pending=true;
        ped.bulletReaction={};
    } else {
        RiderFall(runtime,index,actor,x,y,speed,lift,1200);
        ped.bulletReaction.dying=ped.health<=0;
    }
    return true;
}

inline size_t RiderLandingKnockback(CGame& runtime,
    const CWorld& world, const std::vector<CTrafficActor>& pedestrians,
    const std::vector<CTrafficActor>& cars, CVector origin, float strength) {
    if (!runtime.riderVicActive() ||
        !std::isfinite(strength) || strength <= 0 || !std::isfinite(runtime.elapsed)) return 0;

    strength = std::min(1.0f, strength);
    const float radius = 3.0f + 4.0f * strength;
    const CVector start{origin.x, origin.y, origin.z + .35f};
    size_t affected = 0;
    for (size_t index = 0; index < pedestrians.size() && index < runtime.pedestrians.size(); ++index) {
        const auto& actor = pedestrians[index];
        auto& ped = runtime.pedestrians[index];
        const float dx = actor.position.x - origin.x, dy = actor.position.y - origin.y;
        const float dz = actor.position.z - origin.z;
        const float distanceSquared = dx * dx + dy * dy + dz * dz;
        if (!(distanceSquared < radius * radius) || std::fabs(dz) > 2.0f) continue;
        if (actor.vehicle || actor.water || !std::isfinite(actor.yaw) || ped.scriptHandle >= 0 ||
            ped.emergencyScriptOwned || ped.turfWarActorId || ped.serviceVehicleIdentity || ped.baxter.driving ||
            ped.health <= 0 || ped.state == ePedState::Dead || ped.populationFadeOut ||
            !ped.renderAlpha || ped.water.active || ped.psychicControlled || ped.ragdoll.active ||
            (ped.ragdoll.requested && !ped.ragdoll.failed) || ped.bulletReaction.knockdown ||
            ped.infectedEncounter.active() || ped.infectedTurn.active() || ped.zombie.leap.active() ||
            PlayerReactionHoldsTarget(runtime.playerReaction, eReactionTargetKind::Ambient,
                int32_t(index), ped.stats.modelId)) continue;

        const CVector end{actor.position.x, actor.position.y, actor.position.z + .88f};
        // # Buildings, vehicles, objects and dummies block the wave. Other pedestrians do not.
        if (ScriptLineOfSightHit(runtime, world, cars, pedestrians, start, end, 1u | 2u | 8u | 16u)) continue;
        const float length = std::hypot(dx, dy);
        const float yaw = actor.yaw * .01745329252f;
        const float x = length > .0001f ? dx / length : -std::cos(yaw);
        const float y = length > .0001f ? dy / length : -std::sin(yaw);
        const float proximity = 1.0f - std::sqrt(distanceSquared) / radius;
        const float impulse = (.35f + .65f * strength) * proximity;
        const float speed = 2.5f + 9.0f * impulse;

        RiderFall(runtime,index,actor,x,y,speed,2.8f+3.7f*impulse,800+int32_t(700*impulse));
        ++affected;
    }
    return affected;
}
