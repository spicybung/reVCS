// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PedMotionRuntime.h"
#include "src/control/RunningScript.h"
#include "PedMovement.h"
#include "src/core/Game.h"
#include "src/weapons/Weapon.h"
#include "PedMotion.h"
#include "src/vehicles/CarjackRecovery.h"
#include "src/vehicles/JetskiKnockoff.h"
#include "src/vehicles/VehicleOccupants.h"
#include "src/vehicles/BikeRelease.h"
#include "src/vehicles/VehicleDriverAim.h"
#include "src/vehicles/VehicleVictimRecovery.h"
#include <algorithm>
#include <cmath>

unsigned EjectVcsMissionBikeRiders(CGame& runtime,
    const CTrafficActor& actor, CVehicle& vehicle,
    const CBikeFallDecision& decision, bool forced) {
    if (!runtime.missionEnvironment || !decision.eject ||
        !vehicle.nativeDefinition.twoWheels() ||
        !VcsBikeFallAnimation(decision.animation)) return 0;
    auto& environment = *runtime.missionEnvironment;
    if (!environment.animationDuration || !environment.animationAssociationFlags ||
        !environment.characterOriginOffset) return 0;
    uint16_t fallFlags = 0, getUpFlags = 0;
    if (!environment.animationAssociationFlags(0, decision.animation, fallFlags) ||
        (fallFlags & 2u) != 0) return 0;
    const int32_t getUpAnimation = VcsPedGetUpAnimation(fallFlags);
    if (!environment.animationAssociationFlags(0, getUpAnimation, getUpFlags) ||
        (getUpFlags & 2u) != 0) return 0;
    const float fallDuration = environment.animationDuration(0, decision.animation);
    const float getUpDuration = environment.animationDuration(0, getUpAnimation);
    if (!std::isfinite(fallDuration) || fallDuration <= 0 ||
        !std::isfinite(getUpDuration) || getUpDuration <= 0) return 0;
    const auto& definition = vehicle.nativeDefinition;
    if (!definition.hasNativeDummies) return 0;
    // # Traffic riders live on the seat until they need an independent body.
    if (definition.motorcycle() && vehicle.hasDriver && !vehicle.missionDriver &&
        !vehicle.serviceCrewIdentity && !decision.nativeWaterFall) {
        const auto found = std::find_if(runtime.vehicles.begin(), runtime.vehicles.end(),
            [&](const auto& candidate) { return &candidate == &vehicle; });
        const size_t slot = size_t(found - runtime.vehicles.begin());
        if (AmbientDriverEligible(runtime, slot) && !VehicleCarjackSample(runtime, slot).active)
            PromoteCarjackDriver(runtime, slot, actor,
                {actor.position.x, actor.position.y, actor.position.z});
    }
    if (vehicle.scriptHandle < 0) return 0;
    const auto scripted = environment.missionVehicles.find(vehicle.scriptHandle);
    if (scripted == environment.missionVehicles.end() || scripted->second.deleted) return 0;
    constexpr float radians = 0.01745329251994329577f;
    const float angle = actor.yaw * radians, cosine = std::cos(angle), sine = std::sin(angle);
    const std::array<float,3> inherited{
        cosine * vehicle.speed - sine * vehicle.lateralSpeed,
        sine * vehicle.speed + cosine * vehicle.lateralSpeed, vehicle.verticalSpeed};
    unsigned count = 0;
    for (auto& entry : environment.missionCharacters) {
        const int32_t handle = entry.first;
        auto& character = entry.second;
        if(decision.nativeWaterFall&&vehicle.watertight&&character.type!=0)continue;
        if (character.vehicle != vehicle.scriptHandle || character.attached ||
            character.removeFromWorld || character.networkControlled ||
            environment.vcsPedFalls.count(handle)) continue;
        const int32_t oldSeat = character.passengerSeat;
        const bool driver = scripted->second.driver == handle;
        if ((oldSeat < 0) != driver) continue;
        const auto transition = environment.characterVehicleTasks.find(handle);
        if (transition != environment.characterVehicleTasks.end() && transition->second.animating) continue;
        const auto seat = VehicleOccupantFrame(definition,
            {actor.position.x, actor.position.y, actor.position.z}, actor.yaw, definition.previewMinimumZ,
            vehicle.suspension, vehicle.bodyRoll - vehicle.roadRoll, vehicle.bodyPitch + vehicle.roadPitch,
            driver ? 0u : unsigned(oldSeat + 1), actor.water, vehicle.craneCarried ? &vehicle.craneFrame : nullptr,
            0, vehicle.bikeVisualLean);
        float originOffset = 0;
        if (!environment.characterOriginOffset(handle, originOffset) || !std::isfinite(originOffset) ||
            !std::all_of(seat.begin(), seat.end(), [](float value) { return std::isfinite(value); })) continue;
        CVector feet{seat[12], seat[13], seat[14] - originOffset};
        if (!decision.nativeWaterFall && environment.objectWorld)
            RaiseBikeRiderAboveGround(*environment.objectWorld, actor.position, feet);
        CVcsPedFallState fall;
        fall.sourceVehicle = vehicle.scriptHandle;
        fall.fallAnimation = decision.animation;
        fall.getUpAnimation = getUpAnimation;
        fall.fallDuration = fallDuration;
        fall.getUpDuration = getUpDuration;
        fall.time = decision.animation == 121 ? std::min(.4f, fallDuration) : 0;
        if (!character.nativePedRandomSeedInitialized) {
            character.nativePedRandomSeed = uint8_t(environment.nextNativeRandom());
            character.nativePedRandomSeedInitialized = true;
        }
        fall.getUpAfter = VcsPedGetUpDeadline(environment.gameMilliseconds,
            fallDuration, character.nativePedRandomSeed, environment.nativeFrameCounter);
        std::array<float,3> nativeVelocity{};
        for(size_t axis=0;axis<3;++axis)nativeVelocity[axis]=inherited[axis]/NativePhysicsRate;
        if(vehicle.nativeDefinition.hasNativeSuspension&&vehicle.grounded)
            nativeVelocity[2]=vehicle.suspensionVelocity/NativePhysicsRate;
        const float random=decision.nativeWaterFall?0.0f:float(environment.nextNativeRandom())/2147483648.0f;
        if(!BikeRiderVelocity(true,decision,NativePedMass,nativeVelocity,random,fall.velocity)) {
            runtime.vehiclePhysicsError="Invalid native VCS bike rider fall force.";
            continue;
        }
        for(float& velocity:fall.velocity)velocity*=NativePhysicsRate;
        if (!ValidVcsPedFall(fall)) continue;
        character.x = feet.x; character.y = feet.y; character.z = feet.z;
        character.heading = actor.yaw - 90.0f + (seat[10]<0?180.0f:0.0f);
        character.vehicle = -1; character.passengerSeat = -1;
        character.animationId = -1;
        character.walkingToTarget = false;
        character.movementSpeed = 0;
        character.seekRoute.clear(); character.seekRouteCursor = 0;
        environment.characterVehicleTasks.erase(handle);
        environment.scriptedCharacterAnimations.erase(handle);
        environment.characterWanderTasks.erase(handle);
        environment.characterTargets.erase(handle);
        ClearCrouch(character.crouch, environment.gameMilliseconds);
        if (driver) {
            scripted->second.driver = -1;
            scripted->second.scriptStatus = 4;
            vehicle.driverAim = {};
            vehicle.vcsTrafficRail.active = false;
            vehicle.hasDriver = false; vehicle.missionDriver = false; vehicle.parked = false;
        }
        const auto objective = VcsEjectionObjective(false, forced,
            character.leader >= 0, character.dontReenterAfterEjection, driver);
        if (objective != eVcsEjectionObjective::Preserve) {
            character.objective = objective == eVcsEjectionObjective::EnterDriver ? 0x00EA :
                objective == eVcsEjectionObjective::EnterPassenger ? 0x00E9 : 0;
            character.objectiveTarget = objective == eVcsEjectionObjective::None ? -1 : vehicle.scriptHandle;
            character.objectiveCompleted = false;
            if (objective == eVcsEjectionObjective::EnterPassenger) character.passengerSeat = oldSeat;
        }
        auto& combat = runtime.missionCombat[handle];
        combat.contact.clear(); combat.melee = {}; combat.crouchPose = {};
        combat.verticalSpeed = fall.velocity[2]; combat.grounded = false;
        combat.gravityPositionValid = false; combat.airborneTime = combat.landingTime = 0;
        environment.vcsPedFalls.emplace(handle, fall);
        if (decision.damage > 0) {
            CMissionCharacterDamage damage;
            damage.handle = handle; damage.model = character.model; damage.amount = decision.damage;
            damage.kind = 8; damage.weapon = 42; damage.hitDirection = decision.direction;
            damage.sourceKind = uint8_t(CScriptWorld::DamageSourceKind::Vehicle);
            damage.sourceHandle = vehicle.scriptHandle;
            ApplyMissionCharacterDamage(runtime, damage, false);
        }
        ++count;
    }
    return count;
}

void AdvanceVcsMissionPedFalls(CGame& runtime,
    const CWorld& world, float seconds) {
    if (!runtime.missionEnvironment || !std::isfinite(seconds) || seconds <= 0) return;
    auto& environment = *runtime.missionEnvironment;
    if (environment.cutscene.playing) return;
    for (auto entry = environment.vcsPedFalls.begin(); entry != environment.vcsPedFalls.end();) {
        float step=std::min(seconds,.1f);
        const auto found = environment.missionCharacters.find(entry->first);
        if (found == environment.missionCharacters.end() || found->second.removeFromWorld ||
            found->second.vehicle >= 0 || found->second.attached) {
            entry = environment.vcsPedFalls.erase(entry); continue;
        }
        auto& character = found->second;
        auto& fall = entry->second;
        if(!VehicleFallSupported(fall,world.paths.vcs)) {
            entry=environment.vcsPedFalls.erase(entry);continue;
        }
        auto& combat = runtime.missionCombat[entry->first];
        if (character.networkControlled||character.psychicControlled) { ++entry; continue; }
        if (combat.water.active) {
            entry = environment.vcsPedFalls.erase(entry); continue;
        }
        const bool alive = character.alive && character.health > 0;
        if (!alive && fall.recovering) {
            character.movementSpeed = 0;
            character.walkingToTarget = false;
            entry = environment.vcsPedFalls.erase(entry);
            continue;
        }
        if (character.positionFrozen) { ++entry; continue; }
        if(CarjackedAnimation(fall,world.paths.vcs)&&!alive) {
            character.movementSpeed=0;
            entry=environment.vcsPedFalls.erase(entry);continue;
        }
        if(CarjackedContinuation(fall,world.paths.vcs)) {
            const float remaining=fall.fallDuration-fall.time;
            fall.time=std::min(fall.fallDuration,fall.time+step);
            character.movementSpeed=0;
            if(fall.time<fall.fallDuration) {++entry;continue;}
            fall.recovering=true;fall.time=0;fall.velocity={};fall.grounded=true;
            step=std::max(0.0f,step-remaining);
            if(step<=0) {++entry;continue;}
        }
        if (VcsPedCanGetUp(fall, environment.gameMilliseconds, alive)) {
            fall.recovering = true; fall.time = 0; fall.velocity = {};
        }
        const float previousTime = fall.time;
        fall.time = std::min(fall.duration(), fall.time + step);
        const CVector before{character.x, character.y, character.z};
        const auto motion = PedFallMotion(fall.velocity, fall.grounded, runtime.gravity, step);
        fall.velocity = motion.velocity;
        CVector desired{before.x + fall.velocity[0] * step,
            before.y + fall.velocity[1] * step, before.z};
        if (fall.grounded) {
            const auto root = runtime.reactionBindings.rootDelta ?
                runtime.reactionBindings.rootDelta(fall.animation(), 0, previousTime, fall.time) :
                CVector{};
            desired.x = before.x; desired.y = before.y;
            if (std::isfinite(root.x) && std::isfinite(root.y)) {
                constexpr float radians = 0.01745329251994329577f;
                const float angle = (character.heading + 90.0f) * radians;
                desired.x += std::cos(angle) * root.x + std::sin(angle) * root.y;
                desired.y += std::sin(angle) * root.x - std::cos(angle) * root.y;
            }
            fall.velocity[0] = (desired.x - before.x) / step;
            fall.velocity[1] = (desired.y - before.y) / step;
        }
        const CPedVerticalStep vertical{motion.displacement[2], motion.velocity[2]};
        desired.z += vertical.displacement;
        uint8_t material = 0;
        const CVector top{desired.x, desired.y, before.z + .08f};
        const CVector bottom{desired.x, desired.y,
            std::min(before.z - 3.0f, desired.z - .15f)};
        const float fraction = TraceNativeGround(world, top, bottom, material);
        bool hasFloor = fraction < 1;
        float floor = top.z + (bottom.z - top.z) * fraction;
        int32_t ignoredVehicle = -1;
        if (fall.sourceVehicle >= 0) {
            const auto source = environment.missionVehicles.find(fall.sourceVehicle);
            if (source == environment.missionVehicles.end() || source->second.deleted) fall.sourceVehicle = -1;
            else ignoredVehicle = source->second.spawnedSlot;
        }
        for (size_t index = 0; index < runtime.movementCars.size(); ++index) {
            const auto& car = runtime.movementCars[index];
            if (int32_t(index) == ignoredVehicle || !car.collisionEnabled) continue;
            const float roof = car.position.z + car.height;
            if (before.z < roof - .15f || roof < bottom.z || roof > top.z) continue;
            constexpr float radians = 0.01745329251994329577f;
            const float cosine = std::cos(car.yaw * radians), sine = std::sin(car.yaw * radians);
            const float dx = desired.x - car.position.x, dy = desired.y - car.position.y;
            if (std::fabs(dx * cosine + dy * sine) > car.halfLength ||
                std::fabs(-dx * sine + dy * cosine) > car.halfWidth) continue;
            if (!hasFloor || roof > floor) { floor = roof; hasFloor = true; }
        }
        const bool landing = hasFloor && vertical.velocity <= 0 && desired.z <= floor + .005f;
        if (landing) desired.z = floor;
        const auto moved = MoveGameCharacter(world, runtime, before, desired,
            INT32_MAX, false, false, false, ignoredVehicle);
        if (moved.clear) {
            character.x = moved.position.x; character.y = moved.position.y; character.z = moved.position.z;
        }
        fall.grounded = landing && std::fabs(character.z - floor) < .05f;
        fall.velocity[2] = fall.grounded ? 0 : vertical.velocity;
        if (moved.blocked && desired.z > before.z &&
            (!moved.clear || character.z < desired.z - .001f))
            fall.velocity[2] = std::min(0.0f, fall.velocity[2]);
        const float travelled = std::hypot(character.x - before.x, character.y - before.y);
        if (moved.blocked && travelled < .15f * std::hypot(desired.x - before.x, desired.y - before.y))
            fall.velocity[0] = fall.velocity[1] = 0;
        character.movementSpeed = travelled / step;
        combat.verticalSpeed = fall.velocity[2]; combat.grounded = fall.grounded;
        combat.gravityPosition = {character.x, character.y, character.z};
        combat.gravityPositionValid = true;
        if (fall.grounded) combat.airborneTime = 0;
        else combat.airborneTime += step;
        combat.landingTime = 0;
        if ((fall.recovering && fall.time >= fall.getUpDuration) ||
            (!alive && fall.grounded && fall.time >= fall.fallDuration)) {
            character.movementSpeed = 0;
            entry = environment.vcsPedFalls.erase(entry);
        } else ++entry;
    }
}
