// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/debug/FrameTrace.h"
#include "RagdollImpact.h"
#include "src/vehicles/VehicleDestruction.h"
#include "Weapon.h"
#include "RiderLanding.h"
#include "src/core/Blimp.h"
#include "src/renderer/effects/BloodEffects.h"
#include "src/audio/CharacterSoundEvents.h"
#include "WeaponVisuals.h"
#include "src/core/WaterImpact.h"
#include "src/control/MissionBehavior.h"
#include "src/peds/GangResponse.h"
#include "src/peds/AmbientRoutines.h"
#include "src/peds/SAShotAccuracy.h"
#include "src/control/Wanted.h"
#include "src/animation/NpcRangedAnimation.h"
#include "src/peds/PedNavigation.h"
#include "src/control/PoliceDispatch.h"
#include "src/control/LawCombat.h"
#include "src/control/LawNavigation.h"
#include "src/vehicles/VehicleEntry.h"
#include "src/vehicles/VehicleDriverAim.h"
#include "src/vehicles/VehicleVictimRecovery.h"
#include "src/vehicles/HelicopterDoor.h"
#include "src/control/PoliceAssailant.h"
#include "src/core/NativeRandom.h"
#include "src/control/RunningScript.h"
#include "src/vehicles/VehicleAccess.h"
#include "src/control/ScriptObject.h"

#include "src/vehicles/VehicleSystems.h"
#include "src/core/Camera.h"
#include "src/control/ScriptGame.h"
#include "src/control/ArmyTolerance.h"
#include "src/animation/WeaponAnimationPolicy.h"
#include "src/core/Pad.h"
#include "WaterCannonMath.h"
#include "src/peds/SwimmingRuntime.h"
#include "src/peds/PedWaterMotion.h"
#include "src/control/FiretruckCannon.h"
#include "src/control/PoliceHeliWeapon.h"
#include "Projectile.h"
#include "ProjectileOwner.h"
#include "src/world/WaterDepth.h"
#include "src/peds/PedDamageContact.h"
#include "src/vehicles/SeatedShooter.h"
#include "src/core/NPCAim.h"
#include "src/core/SoldierSwimAim.h"
#include "src/vehicles/VehicleDamage.h"
#include "src/core/ParticleEmitter.h"
#include "src/core/NativeParticle.h"
#include "src/core/NativeShellEffect.h"
#include "src/control/Beastie.h"
#include "src/core/NativeShellEjection.h"
#include "src/effects/ParticleObjects.h"
#include "src/vehicles/HunterCannon.h"
#include "src/vehicles/HunterRockets.h"
#include "src/vehicles/VehicleSeamine.h"
#include "src/control/ExtendedGangCombat.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <cctype>

static void UpdateKillFrenzyGrant(CGame& runtime);
static void RegisterKillFrenzyDeath(CGame& runtime, int32_t model, int32_t nativeWeapon, bool headshot,
                                    bool vehicle = false);

static bool ParticleVerticalHit(const CGame& runtime, const CWorld* world, const CVector& from, float toZ,
                                bool includeVehicles, float& height) {
    const CVector to{from.x, from.y, toZ};
    float nearest = 1.0f;
    if (world) {
        uint8_t surface = 0;
        const float fraction = TraceNativeGround(*world, from, to, surface);
        if (std::isfinite(fraction) && fraction >= 0 && fraction < nearest)
            nearest = fraction;
    }
    const auto* environment = runtime.missionEnvironment;
    if (includeVehicles)
        for (size_t index = 0; index < runtime.vehicles.size(); ++index) {
            const auto& vehicle = runtime.vehicles[index];
            if (!vehicle.collisionEnabled || !vehicle.nativeDefinition.collision)
                continue;
            std::array<float, 16> matrix{};
            if (index < runtime.vehicleWorldMatrices.size())
                matrix = runtime.vehicleWorldMatrices[index];
            else if (!environment || !environment->vehicleWorldMatrix ||
                     !environment->vehicleWorldMatrix(vehicle.scriptHandle, matrix))
                continue;
            CVector normal{};
            TraceCollisionModel(*vehicle.nativeDefinition.collision, matrix, from, to, nearest, normal);
        }
    if (nearest < 1) {
        height = from.z + (toZ - from.z) * nearest;
        return true;
    }
    if (environment && environment->groundHeightAt &&
        environment->groundHeightAt({from.x, from.y, from.z}, height) && std::isfinite(height))
        return height <= from.z && height >= toZ;
    return false;
}

bool CreateScriptParticles(CGame& runtime, const std::vector<uint8_t>& game,
                           const std::vector<CScriptWorld::ScriptParticle>& requests, std::string& error) {
    std::vector<CNativeParticleDescriptor> descriptors;
    descriptors.reserve(requests.size());
    for (const auto& request : requests) {
        CNativeParticleDescriptor descriptor;
        if (!ReadNativeParticleDescriptor(game, request.type, descriptor)) {
            error = "Particle type has no supported native GAME.DTZ descriptor.";
            return false;
        }
        if (!std::isfinite(request.size) || request.size < 0 || request.size > 10000 ||
            !std::all_of(request.position.begin(), request.position.end(),
                         [](float value) { return std::isfinite(value); }) ||
            !std::all_of(request.velocity.begin(), request.velocity.end(),
                         [](float value) { return std::isfinite(value) && std::abs(value) <= 100000; })) {
            error = "Particle parameters exceed the finite host render domain.";
            return false;
        }
        descriptors.push_back(descriptor);
    }
    std::array<float, 3> camera{}, cameraTarget{};
    const bool cameraKnown =
        runtime.missionEnvironment && runtime.missionEnvironment->activeCameraVectors &&
        runtime.missionEnvironment->activeCameraVectors(camera, cameraTarget) &&
        std::all_of(camera.begin(), camera.end(), [](float value) { return std::isfinite(value); });
    const auto random = [&]() {
        return runtime.missionEnvironment ? runtime.missionEnvironment->nextNativeRandom()
                                          : VcsNativeRandom(runtime.particleRandomState);
    };
    for (size_t index = 0; index < requests.size() && runtime.particles.size() < 2048; ++index) {
        const auto& request = requests[index];
        const auto& descriptor = descriptors[index];
        if (cameraKnown && descriptor.createRangeSquared > 0) {
            double distanceSquared = 0;
            for (unsigned axis = 0; axis < 3; ++axis) {
                const double delta = double(request.position[axis]) - camera[axis];
                distanceSquared += delta * delta;
            }
            if (distanceSquared > descriptor.createRangeSquared)
                continue;
        }
        CParticle particle;
        particle.position = {request.position[0], request.position[1], request.position[2]};
        // # Native velocity, expansion and gravity use the 50Hz simulation step.
        particle.velocity = {request.velocity[0] * 50, request.velocity[1] * 50, request.velocity[2] * 50};
        particle.kind = descriptor.kind;
        particle.nativeType = request.type;
        particle.nativePhysics = true;
        particle.nativeVcs = runtime.crime.vcs;
        particle.nativeFirstFrame = descriptor.firstFrame;
        particle.size = descriptor.size;
        particle.remaining = particle.lifetime =
            float(request.lifetimeMilliseconds ? request.lifetimeMilliseconds : descriptor.lifetime) * .001f;
        particle.nativeColor = request.color[3] ? request.color : descriptor.color;
        particle.pumpkinFlame = request.pumpkinFlame && particle.kind == eParticleKind::Flame;
        particle.nativeExpansion = descriptor.expansion;
        particle.nativeGravity = descriptor.gravity;
        particle.nativeWindFactor = descriptor.windFactor;
        particle.nativeFriction = descriptor.friction;
        particle.nativeFrame = descriptor.firstFrame;
        particle.nativeLastFrame = descriptor.lastFrame;
        particle.nativeFrameThreshold = descriptor.frameThreshold;
        particle.nativeFrameLoop = descriptor.frameLoop;
        InitializeNativeParticlePresentation(particle, descriptor, request.color[3] == 0);
        if (request.rotationSpeed)
            particle.nativePresentation.rotationStep = request.rotationSpeed;
        particle.nativePresentation.rotation = request.rotation;
        if (request.initialFrame)
            particle.nativeFrame = request.initialFrame;
        RandomizeNativeParticle(
            particle, descriptor, request.color[3] == 0,
            request.lifetimeMilliseconds ? request.lifetimeMilliseconds : descriptor.lifetime, random);
        const uint32_t flags = particle.nativePresentation.flags;
        auto* environment = runtime.missionEnvironment;
        const auto ground = [&](const CVector& point, float& height) {
            return ParticleVerticalHit(runtime, environment ? environment->objectWorld : nullptr,
                                       {point.x, point.y, point.z + .5f}, -100.0f, true, height);
        };
        const bool canQueryGround = environment && (environment->objectWorld || environment->groundHeightAt);
        if ((flags & 1u) && canQueryGround) {
            if (!ground(particle.position, particle.nativeGroundZ) ||
                particle.nativeGroundZ >= particle.position.z)
                continue;
            particle.nativeGroundValid = true;
        }
        if (flags & 0x1000u) {
            if ((flags & 0x2000u) && canQueryGround) {
                if (!ParticleVerticalHit(runtime, environment->objectWorld,
                                         {request.position[0], request.position[1], request.position[2]},
                                         -1000.0f, false, runtime.particleBumpGroundZ))
                    continue;
                runtime.particleBumpGroundValid = true;
            }
            particle.nativeGroundZ = runtime.particleBumpGroundZ;
            particle.nativeGroundValid = runtime.particleBumpGroundValid;
        }
        InitializeNativeParticleType(particle, descriptor, request.size, random);
        if (particle.nativeVcs && request.type >= 75 && request.type <= 77) {
            particle.swimmingParticle = true;
            particle.waterSurface = request.type != 75;
            particle.waterAnchoredSplash = request.type == 75 && particle.velocity.x == 0 &&
                                           particle.velocity.y == 0 && particle.velocity.z == 0;
            particle.waterHeading = std::atan2(particle.velocity.y, particle.velocity.x);
            if (particle.waterSurface || particle.waterAnchoredSplash)
                particle.nativeGravity = 0;
        }
        runtime.particles.push_back(particle);
    }
    return true;
}

static int ScriptEmitterParticle(uint16_t subtype, bool vcs) {
    switch (subtype) {
    case 0:
    case 2:
    case 4:
        return 30;
    case 1:
    case 3:
        return 31;
    case 6:
        return 88;
    case 8:
        return 44;
    case 12:
        return 20;
    case 13:
        return 21;
    case 17:
        return 58;
    case 18:
        return 40;
    default:
        return AdditionalParticleObjectPrimary(subtype);
    }
}

bool ScriptEmitterAvailable(const std::vector<uint8_t>& game, uint16_t subtype, bool vcs) {
    CNativeParticleDescriptor descriptor;
    if (!ReadNativeParticleDescriptor(game, ScriptEmitterParticle(subtype, vcs), descriptor))
        return false;
    if (subtype == 7 || subtype == 8)
        return ReadNativeParticleDescriptor(game, 66, descriptor);
    if (subtype == 9)
        return ReadNativeParticleDescriptor(game, 38, descriptor);
    if (subtype == 5)
        return ReadNativeParticleDescriptor(game, 44, descriptor);
    if (subtype == 10 || subtype == 11)
        return ReadNativeParticleDescriptor(game, 57, descriptor);
    if (subtype == 19)
        return ReadNativeParticleDescriptor(game, 58, descriptor);
    return subtype != 18 || ReadNativeParticleDescriptor(game, 58, descriptor);
}

void UpdateScriptParticleEmitters(CGame& runtime) {
    if (!runtime.missionEnvironment)
        return;
    auto& world = *runtime.missionEnvironment;
    if (!world.createScriptParticles)
        return;
    std::array<float, 3> camera{}, target{};
    const bool cameraKnown = world.activeCameraVectors && world.activeCameraVectors(camera, target);
    const auto random = [&]() { return float(world.nextNativeRandom()) / 2147483648.0f; };
    auto& emitters = world.scriptParticleEmitters;
    const unsigned farSlice = runtime.particleEmitterFrame++ & 31u;
    std::vector<size_t> closeList, farList;
    std::vector<bool> removed(emitters.size(), false);
    for (size_t index = 0; index < emitters.size(); ++index) {
        auto& emitter = emitters[index];
        if (!emitter.nativeListOrder)
            emitter.nativeListOrder = ++runtime.particleEmitterListOrder;
        if (!emitter.farList)
            closeList.push_back(index);
    }
    const auto newestFirst = [&](size_t first, size_t second) {
        return emitters[first].nativeListOrder > emitters[second].nativeListOrder;
    };
    std::sort(closeList.begin(), closeList.end(), newestFirst);
    const auto updateClose = [&](auto& emitter) {
        const int subtype = emitter.particle.type;
        const bool expired = ParticleObjectExpired(emitter.finite, emitter.deadline, world.gameMilliseconds);
        const bool additional = ParticleObjectAdditional(subtype);
        const unsigned period = additional ? AdditionalParticleObjectPeriod(subtype)
                                : subtype == 0 || subtype == 2 || subtype == 4 ? 3u
                                : subtype == 6                                 ? 2u
                                                                               : 1u;
        const unsigned skipDivisor = additional      ? AdditionalParticleObjectSkipDivisor(subtype)
                                     : subtype <= 6  ? 8u
                                     : subtype == 17 ? 2u
                                                     : 0u;
        if (++emitter.frameCounter < period)
            return expired;
        emitter.frameCounter = 0;
        // # Retail emits on nonzero remainder; this is not a one-in-N chance.
        if (skipDivisor && (uint16_t(world.nextNativeRandom()) % skipDivisor) == 0)
            return expired;
        if (subtype == 19) {
            AdvanceRocketParticleObject(runtime, emitter, [&](const auto& particle, std::string& error) {
                return world.createScriptParticles({particle}, error);
            });
            return expired;
        }
        if (additional) {
            const bool vcsPs2 = world.objectWorld && !world.objectWorld->nativePsp;
            bool created = true;
            const auto emit = [&](auto request) {
                std::string error;
                if (emitter.particle.pumpkinFlame) {
                    request.pumpkinFlame = request.type == 13;
                    if (request.pumpkinFlame)
                        request.color = emitter.particle.color;
                }
                if (!world.createScriptParticles({request}, error))
                    created = false;
            };
            const auto particles = AdditionalParticleObjectEmit(emitter.particle, cameraKnown, camera, random,
                                                                vcsPs2, runtime.crime.vcs, emit,
                                                                [&]() { return world.nextNativeRandom(); });
            if (created && !particles.empty())
                emitter.burstStarted = true;
            return expired || (subtype == 20 && created && !particles.empty());
        }
        if (subtype == 8) {
            bool created = true;
            VcsParticleSubtype8(emitter.particle, random, [&](const auto& request) {
                std::string error;
                if (!world.createScriptParticles({request}, error))
                    created = false;
            });
            if (created)
                emitter.burstStarted = true;
            return expired;
        }
        auto particle = emitter.particle;
        particle.type = ScriptEmitterParticle(uint16_t(subtype), runtime.crime.vcs);
        if (particle.type < 0)
            return true;
        if (subtype == 4)
            particle.color = {16, 16, 16, 255};
        if (subtype == 12 || subtype == 13)
            particle.velocity = {};
        if (subtype == 17)
            for (float& value : particle.velocity)
                if (value != 0)
                    value += (random() * 2 - 1) * .02f;
        if (subtype == 18) {
            if (!emitter.burstStarted) {
                particle.size *= 1.2f;
                for (float& value : particle.velocity)
                    value *= 1.2f;
                particle.color = {};
            } else {
                particle.type = 58;
                {
                    particle.size *= .2f;
                    particle.color = {80, 80, 80, 255};
                }
                for (float& value : particle.velocity)
                    value *= 1 + (random() * 2 - 1) * .35f;
            }
        }
        const unsigned count = subtype == 6 ? 2u : 1u;
        std::string error;
        const size_t before = runtime.particles.size();
        if (world.createScriptParticles(std::vector<CScriptWorld::ScriptParticle>(count, particle), error) &&
            (subtype != 18 || runtime.particles.size() > before))
            emitter.burstStarted = true;
        return expired;
    };
    for (size_t index : closeList) {
        auto& emitter = emitters[index];
        if (ParticleObjectFar(cameraKnown, emitter.particle.position, camera)) {
            if (emitter.removeOnDistance)
                removed[index] = true;
            else {
                emitter.farList = true;
                emitter.nativeListOrder = ++runtime.particleEmitterListOrder;
            }
        } else
            removed[index] = updateClose(emitter);
    }
    for (size_t index = 0; index < emitters.size(); ++index)
        if (!removed[index] && emitters[index].farList)
            farList.push_back(index);
    std::sort(farList.begin(), farList.end(), newestFirst);
    for (size_t ordinal = farSlice; ordinal < farList.size(); ordinal += 32) {
        const size_t index = farList[ordinal];
        auto& emitter = emitters[index];
        if (ParticleObjectExpired(emitter.finite, emitter.deadline, world.gameMilliseconds)) {
            removed[index] = true;
            continue;
        }
        if (cameraKnown) {
            const float x = emitter.particle.position[0] - camera[0];
            const float y = emitter.particle.position[1] - camera[1];
            if (x * x + y * y < 10000.0f) {
                emitter.farList = false;
                emitter.nativeListOrder = ++runtime.particleEmitterListOrder;
            }
        }
    }
    size_t index = 0;
    emitters.erase(
        std::remove_if(emitters.begin(), emitters.end(), [&](const auto&) { return removed[index++]; }),
        emitters.end());
}

void ResetDollarParticles(CGame& runtime) {
    runtime.particles.erase(
        std::remove_if(runtime.particles.begin(), runtime.particles.end(),
                       [](const auto& particle) { return particle.kind == eParticleKind::Dollar; }),
        runtime.particles.end());
}

bool CreateDollarParticles(CGame& runtime, uint8_t count, const CScriptWorld::ScriptParticle& request,
                           std::string& error) {
    if (!runtime.missionEnvironment || !runtime.missionEnvironment->dollarParticleEnabled) {
        error = "Dollar particle manager is disabled.";
        return false;
    }
    // # Retail uses a signed-byte loop counter with an unsigned-byte count; values128..255 never terminate and are outside the supported domain.
    if (count > 127 || !std::isfinite(request.size) || std::abs(request.size) > 10000 ||
        !std::all_of(request.position.begin(), request.position.end(),
                     [](float value) { return std::isfinite(value); }) ||
        !std::all_of(request.velocity.begin(), request.velocity.end(),
                     [](float value) { return std::isfinite(value) && std::abs(value) <= 100000; })) {
        error = "Dollar emission parameters exceed the finite native/host domain.";
        return false;
    }
    auto& world = *runtime.missionEnvironment;
    const auto random = [&]() { return float(world.nextNativeRandom()) / 2147483648.0f; };
    const float magnitude =
        std::hypot(request.velocity[0], std::hypot(request.velocity[1], request.velocity[2]));
    const std::array<float, 3> direction =
        magnitude > 0 ? std::array<float, 3>{request.velocity[0] / magnitude, request.velocity[1] / magnitude,
                                             request.velocity[2] / magnitude}
                      : std::array<float, 3>{1, 0, 0};
    const std::array<float, 3> right{direction[1], -direction[0], 0};
    for (unsigned index = 0; index < count; ++index) {
        size_t dollars = 0;
        auto oldest = runtime.particles.end();
        for (auto item = runtime.particles.begin(); item != runtime.particles.end(); ++item)
            if (item->kind == eParticleKind::Dollar) {
                ++dollars;
                if (oldest == runtime.particles.end())
                    oldest = item;
            }
        if (dollars >= 50 && oldest != runtime.particles.end())
            runtime.particles.erase(oldest);
        if (runtime.particles.size() >= 2048)
            continue;
        const float spread = request.size != 0 ? (random() - .5f) * request.size : 0;
        const float vertical = 4 * magnitude;
        CParticle particle;
        particle.position = {request.position[0] + right[0] * spread, request.position[1] + right[1] * spread,
                             request.position[2]};
        particle.velocity = {request.velocity[0] * .9090909f - right[0] * .4f,
                             request.velocity[1] * .9090909f - right[1] * .4f,
                             vertical * .9090909f + (random() * 2 - 1) * vertical / 3};
        particle.kind = eParticleKind::Dollar;
        particle.remaining = particle.lifetime = 4;
        particle.size = .12f;
        runtime.particles.push_back(particle);
    }
    return true;
}

bool MissionVehicleAimPoint(const CGame& runtime, int32_t handle, CVector& point) {
    if (!runtime.missionEnvironment)
        return false;
    const auto& world = *runtime.missionEnvironment;
    const auto found = world.missionCharacters.find(handle);
    if (found == world.missionCharacters.end())
        return false;
    const auto& character = found->second;
    if (!character.alive || character.health <= 0 || !character.threatVisible)
        return false;
    const bool vcs = runtime.crime.vcs;
    if (world.vcsCharacterExitingVehicle(handle))
        return false;
    int32_t target = -1;
    if (character.objective == (0x00EC))
        target = character.objectiveTarget;
    else {
        const bool ownsTarget = (character.objective == 0x00E4 || character.objective == 0x00E5 ||
                                       character.objective == 0x00EB || character.objective == 0x00F4);
        if (!ownsTarget && character.behavior.forcedThreatIsVehicle)
            target = character.behavior.forcedThreat;
    }
    const auto vehicle = world.missionVehicles.find(target);
    if (vehicle == world.missionVehicles.end() || vehicle->second.deleted || !vehicle->second.alive)
        return false;
    const auto& state = vehicle->second;
    if (!std::isfinite(state.x) || !std::isfinite(state.y) || !std::isfinite(state.z))
        return false;
    point = {state.x, state.y, state.z + .5f};
    return std::isfinite(point.z);
}

int32_t CrouchWeaponAnimation(const CGame& runtime, int32_t handle) {
    if (!runtime.missionEnvironment)
        return 155;
    const auto& world = *runtime.missionEnvironment;
    const CCrouchWeaponPose* pose = nullptr;
    const CCrouchState* crouch = nullptr;
    int32_t selected = -1;
    if (handle == 0) {
        if (runtime.health <= 0 || world.health <= 0 || world.inVehicle ||
            world.activeVcsCharacterAttachment(0))
            return 155;
        pose = &runtime.playerCrouchPose;
        crouch = &world.playerCrouch;
        if (runtime.equippedWeapon < runtime.weapons.size())
            selected = runtime.weapons[runtime.equippedWeapon].nativeId;
    } else {
        const auto character = world.missionCharacters.find(handle);
        const auto combat = runtime.missionCombat.find(handle);
        if (character == world.missionCharacters.end() || combat == runtime.missionCombat.end() ||
            !character->second.alive || character->second.health <= 0 ||
            (character->second.vehicle >= 0 && !character->second.attached))
            return 155;
        pose = &combat->second.crouchPose;
        crouch = &character->second.crouch;
        selected = character->second.currentWeapon;
        if (combat->second.nativeWeapon != selected)
            return 155;
    }
    if (!crouch->active || pose->nativeWeapon != selected || !pose->active())
        return 155;
    const auto weapon = std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                                     [&](const auto& definition) { return definition.nativeId == selected; });
    if (weapon == runtime.weapons.end())
        return 155;
    if (pose->animation == 215 && !(weapon->nativeFlags & 0x20000u))
        return 155;
    if (pose->animation == 217 && (!(weapon->nativeFlags & 0x8000u) || !crouch->requested))
        return 155;
    return pose->animation;
}

float CrouchWeaponPoseWeight(const CCrouchWeaponPose& pose, uint32_t now) {
    if (!pose.active())
        return 0;
    if (pose.blendStartedAt)
        return std::clamp(1.0f - float(now - pose.blendStartedAt) * .004f, 0.0f, 1.0f);
    return std::clamp(float(now - pose.startedAt) * .008f, 0.0f, 1.0f);
}

static CCrouchState* LiveCrouch(CGame& runtime, int32_t handle) {
    if (!runtime.missionEnvironment)
        return nullptr;
    auto& world = *runtime.missionEnvironment;
    if (handle == 0)
        return &world.playerCrouch;
    const auto character = world.missionCharacters.find(handle);
    return character == world.missionCharacters.end() ? nullptr : &character->second.crouch;
}

void AdvanceCrouchWeaponPose(CGame& runtime, int32_t handle, CCrouchWeaponPose& pose,
                             const CWeaponDefinition& weapon, bool firing) {
    if (!pose.active() || !runtime.missionEnvironment)
        return;
    auto& world = *runtime.missionEnvironment;
    auto* crouch = LiveCrouch(runtime, handle);
    if (!crouch || CrouchWeaponAnimation(runtime, handle) != pose.animation) {
        pose = {};
        return;
    }
    const uint32_t now = world.gameMilliseconds;
    const float elapsed = float(now - pose.startedAt) * .001f + pose.offset;
    bool deleted = false;
    if (pose.animation == 217)
        deleted = elapsed >= pose.duration;
    else if (!pose.firstShotPending && !firing && elapsed >= weapon.crouchLoopEnd) {
        if (!pose.blendStartedAt)
            pose.blendStartedAt = now;
        deleted = CrouchWeaponPoseWeight(pose, now) <= 0;
    }
    if (!deleted)
        return;
    const bool restore =
        crouch->active && (pose.animation == 215 ? (weapon.nativeFlags & 0x20000u) != 0
                                                 : crouch->requested && (weapon.nativeFlags & 0x8000u) != 0);
    if (restore) {
        const float duration = world.animationDuration ? world.animationDuration(0, 155) : 0;
        if (std::isfinite(duration) && duration > 0 && duration < 60) {
            crouch->startedAt = now - uint32_t(std::ceil(duration * 1000));
            crouch->poseAnimation = 155;
            crouch->poseFade = {0, 8.0f, now, true};
        }
    }
    pose = {};
}

bool BeginCrouchReload(CGame& runtime, int32_t handle, CCrouchWeaponPose& pose,
                       const CWeaponDefinition& weapon) {
    auto* crouch = LiveCrouch(runtime, handle);
    if (!crouch || !crouch->active)
        return true;
    // # Native weapon 30 reload keeps its existing association and ammo timer.
    if (weapon.nativeId == 30)
        return true;
    if (!(weapon.nativeFlags & 0x8000u) || !crouch->requested || !runtime.missionEnvironment)
        return false;
    const auto& world = *runtime.missionEnvironment;
    const float duration = world.animationDuration ? world.animationDuration(weapon.animationGroup, 217) : 0;
    if (!std::isfinite(duration) || duration <= 0 || duration >= 60)
        return false;
    if (pose.animation == 217)
        return false;
    pose = {};
    pose.nativeWeapon = weapon.nativeId;
    pose.animation = 217;
    pose.startedAt = world.gameMilliseconds;
    pose.duration = duration;
    crouch->poseFade = {};
    return true;
}

int PrepareCrouchShot(CGame& runtime, int32_t handle, CCrouchWeaponPose& pose,
                      const CWeaponDefinition& weapon) {
    auto* crouch = LiveCrouch(runtime, handle);
    if (!crouch || !crouch->active)
        return 1;
    if (!(weapon.nativeFlags & 0x20000u) || !runtime.missionEnvironment || pose.animation == 217)
        return -1;
    const auto& world = *runtime.missionEnvironment;
    const float duration = world.animationDuration ? world.animationDuration(weapon.animationGroup, 215) : 0;
    if (!std::isfinite(duration) || duration <= 0 || duration >= 60 || !std::isfinite(weapon.crouchLoopStart) ||
        !std::isfinite(weapon.crouchLoopEnd) || !std::isfinite(weapon.crouchFireTime) ||
        weapon.crouchLoopStart < 0 || weapon.crouchLoopEnd <= weapon.crouchLoopStart ||
        weapon.crouchLoopEnd > duration || weapon.crouchFireTime < weapon.crouchLoopStart ||
        weapon.crouchFireTime > weapon.crouchLoopEnd)
        return -1;
    const uint32_t now = world.gameMilliseconds;
    if (pose.animation != 215 || pose.nativeWeapon != weapon.nativeId || pose.blendStartedAt) {
        pose = {};
        pose.nativeWeapon = weapon.nativeId;
        pose.animation = 215;
        pose.startedAt = now;
        pose.duration = duration;
        pose.firstShotPending = true;
        crouch->poseFade = {};
    } else if (!pose.firstShotPending) {
        const float elapsed = float(now - pose.startedAt) * .001f + pose.offset;
        if (elapsed < weapon.crouchLoopEnd)
            return 0;
        const float period = weapon.crouchLoopEnd - weapon.crouchLoopStart;
        pose.offset = weapon.crouchLoopStart + std::fmod(elapsed - weapon.crouchLoopStart, period);
        pose.startedAt = now;
        pose.firstShotPending = true;
    }
    const float elapsed = float(now - pose.startedAt) * .001f + pose.offset;
    if (elapsed < weapon.crouchFireTime)
        return 0;
    if (handle == 0 && !runtime.playerMuzzleValid)
        return 0;
    if (handle != 0) {
        const auto combat = runtime.missionCombat.find(handle);
        if (combat == runtime.missionCombat.end() || !combat->second.anchorsValid)
            return 0;
    }
    pose.firstShotPending = false;
    pose.hasFired = true;
    return 1;
}

void DropMissionCharacterPossessions(CGame& runtime, int32_t handle) {
    if (!runtime.missionEnvironment)
        return;
    auto& world = *runtime.missionEnvironment;
    const auto found = world.missionCharacters.find(handle);
    if (found == world.missionCharacters.end())
        return;
    auto& character = found->second;
    if (character.health > 0 && character.alive)
        return;
    if (!character.weaponDropped) {
        character.weaponDropped = true;
        if (character.behavior.dropsWeapons) {
            const auto dropInventory = [&](const auto& inventory) {
                for (const auto& item : inventory) {
                    if (!item.second.owned || item.second.ammunition <= 0 || item.first == 0)
                        continue;
                    const auto definition =
                        std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                                     [&](const auto& weapon) { return weapon.nativeId == item.first; });
                    if (definition == runtime.weapons.end() || runtime.pickups.size() >= 64)
                        continue;
                    runtime.pickups.push_back({{character.x, character.y, character.z},
                                               size_t(definition - runtime.weapons.begin()),
                                               item.second.ammunition,
                                               0});
                }
            };
            dropInventory(character.weapons);
        }
    }
    if (character.moneyDropped)
        return;
    character.moneyDropped = true;
    const int model = character.model;
    if ((model >= 8 && model <= 13) || model == 119 || model == 97 || model == 98 || character.vehicle >= 0 ||
        (character.creationSource == 2 && !character.walletForced) || character.walletMoney < 10)
        return;
    const auto random = [&]() { return world.nextNativeRandom(); };
    const int count = std::min(int(character.walletMoney) / 30 + 1, 4);
    const int amount = int(character.walletMoney) / count;
    float x = character.x, y = character.y, z = character.z;
    for (int index = 0; index < count; ++index) {
        x += std::sin(float(random() & 255u) * .024543693f) * 1.5f;
        y += std::cos(float(random() & 255u) * .024543693f) * 1.5f;
        float ground = 0;
        if (!world.groundHeightAt || !world.groundHeightAt({x, y, z + 1}, ground))
            continue;
        z = ground + .5f;
        const int value = amount + int(random() & 3u);
        if (world.pickups.size() >= 4096 || world.nextPickupHandle == INT32_MAX)
            continue;
        CScriptWorld::Pickup pickup;
        pickup.handle = world.nextPickupHandle++;
        pickup.type = 8;
        pickup.model = world.modelIdByName ? world.modelIdByName("money") : 0;
        pickup.modelNameOverride = "money";
        pickup.ammunition = value;
        pickup.x = x;
        pickup.y = y;
        pickup.z = z;
        pickup.area = world.area;
        pickup.expiresAt = world.gameMilliseconds + 22000;
        world.pickups.push_back(std::move(pickup));
    }
    character.walletMoney = 0;
}

CVehicleFireSource MakeVehicleFireSource(CGame& runtime, CScriptWorld::DamageSource source) {
    CVehicleFireSource captured;
    captured.captured = true;
    auto* world = runtime.missionEnvironment;
    const int player = 0;
    if (source.kind == CScriptWorld::DamageSourceKind::Character && source.handle == player) {
        captured.kind = uint8_t(source.kind);
        captured.handle = source.handle;
    } else if (runtime.coopConnected && source.kind == CScriptWorld::DamageSourceKind::Character &&
               source.handle == -2) {
        captured.kind = uint8_t(source.kind);
        captured.handle = source.handle;
        captured.identity = runtime.coopRemoteLife;
    } else if (world && source.kind == CScriptWorld::DamageSourceKind::Character) {
        const auto found = world->missionCharacters.find(source.handle);
        if (found != world->missionCharacters.end()) {
            if (!found->second.speechIdentity)
                found->second.speechIdentity = NewCharacterSpeechIdentity();
            captured.kind = uint8_t(source.kind);
            captured.handle = source.handle;
            captured.identity = found->second.speechIdentity;
        }
    } else if (world && source.kind == CScriptWorld::DamageSourceKind::Vehicle) {
        const auto found = world->missionVehicles.find(source.handle);
        if (found != world->missionVehicles.end() && !found->second.deleted && found->second.spawnedSlot >= 0 &&
            size_t(found->second.spawnedSlot) < runtime.vehicles.size()) {
            auto& attacker = runtime.vehicles[size_t(found->second.spawnedSlot)];
            if (attacker.scriptHandle == source.handle) {
                if (!attacker.psychicIdentity) {
                    if (!runtime.nextPsychicIdentity)
                        ++runtime.nextPsychicIdentity;
                    attacker.psychicIdentity = runtime.nextPsychicIdentity++;
                }
                captured.kind = uint8_t(source.kind);
                captured.handle = source.handle;
                captured.identity = attacker.psychicIdentity;
            }
        }
    } else if (world && source.kind == CScriptWorld::DamageSourceKind::Object) {
        const auto found = std::find_if(world->objects.begin(), world->objects.end(),
                                        [&](const auto& object) { return object.handle == source.handle; });
        if (found != world->objects.end()) {
            if (!found->psychicIdentity) {
                if (!runtime.nextPsychicIdentity)
                    ++runtime.nextPsychicIdentity;
                found->psychicIdentity = runtime.nextPsychicIdentity++;
            }
            captured.kind = uint8_t(source.kind);
            captured.handle = source.handle;
            captured.identity = found->psychicIdentity;
        }
    }
    return captured;
}

void CaptureVehicleFireSource(CGame& runtime, size_t slot, CScriptWorld::DamageSource source,
                              bool physicalCollision, float previousHealth) {
    if (slot >= runtime.vehicles.size())
        return;
    auto& vehicle = runtime.vehicles[slot];
    if (vehicle.fireSource.captured || !std::isfinite(vehicle.health) || vehicle.health >= 250.0f)
        return;
    if (!physicalCollision && (previousHealth < 250.0f || vehicle.health <= 0))
        return;
    // # The common weapon-damage handler records the ignition source for an automobile; the bike source is recorded by its separate collision path.
    if (vehicle.nativeDefinition.motorcycle() && !physicalCollision)
        source = {};
    vehicle.fireSource = MakeVehicleFireSource(runtime, source);
}

void ArmVehicleLethalExplosion(CGame& runtime, size_t slot, CScriptWorld::DamageSource source, bool delayed) {
    if (slot >= runtime.vehicles.size())
        return;
    auto& vehicle = runtime.vehicles[slot];
    if (vehicle.wrecked || vehicle.charred || vehicle.delayedExplosionTime >= 0)
        return;
    vehicle.delayedExplosionTime =
        delayed ? 1.0f + float(VcsNativeRandom(runtime.combatRandom) & 0x7ffu) * .001f : 0.0f;
    vehicle.delayedExplosionSource = MakeVehicleFireSource(runtime, source);
}

CScriptWorld::DamageSource ResolveVehicleFireSource(const CGame& runtime, const CVehicleFireSource& captured) {
    using Kind = CScriptWorld::DamageSourceKind;
    if (!captured.captured)
        return {};
    const auto kind = Kind(captured.kind);
    const auto* world = runtime.missionEnvironment;
    if (kind == Kind::Character && captured.handle == (0))
        return {kind, captured.handle};
    if (kind == Kind::Character && captured.handle == -2) {
        if (runtime.coopConnected && captured.identity == runtime.coopRemoteLife)
            return {kind, captured.handle};
        return {};
    }
    if (!world || !captured.identity)
        return {};
    if (kind == Kind::Character) {
        const auto found = world->missionCharacters.find(captured.handle);
        if (found != world->missionCharacters.end() && found->second.speechIdentity == captured.identity)
            return {kind, captured.handle};
    } else if (kind == Kind::Vehicle) {
        const auto found = world->missionVehicles.find(captured.handle);
        if (found != world->missionVehicles.end() && !found->second.deleted && found->second.spawnedSlot >= 0 &&
            size_t(found->second.spawnedSlot) < runtime.vehicles.size()) {
            const auto& vehicle = runtime.vehicles[size_t(found->second.spawnedSlot)];
            if (vehicle.scriptHandle == captured.handle && vehicle.psychicIdentity == captured.identity)
                return {kind, captured.handle};
        }
    } else if (kind == Kind::Object) {
        const auto found = std::find_if(world->objects.begin(), world->objects.end(),
                                        [&](const auto& object) { return object.handle == captured.handle; });
        if (found != world->objects.end() && found->psychicIdentity == captured.identity)
            return {kind, captured.handle};
    }
    return {};
}

namespace {

void recordVcsPedestrianKill(CGame& runtime, int type, bool headshot) {
    ++runtime.statistics["KillsSinceLastCheckpoint"];
    if (headshot)
        ++runtime.statistics["HeadsPopped"];
    if (type >= 0 && type < 23)
        ++runtime.statistics["PedTypeKills[" + std::to_string(type) + "]"];
}

constexpr float radians = 0.01745329251994329577f;
float separation(const CVector& a, const CVector& b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}
CVector chest(CVector point) {
    point.z += 1.1f;
    return point;
}
CVector ambientChest(const CPed& ped, CVector root) {

    root.z += 1.1f;
    return root;
}
float ambientHealthFraction(const CPed& ped) {
    return ped.health / ((100.f));
}
float randomUnit(CGame& runtime);
bool vcsMissionResidentSeated(const CScriptWorld& world, const CScriptWorld::Character& character) {
    if (character.vehicle < 0 || character.attached)
        return false;
    const auto vehicle = world.missionVehicles.find(character.vehicle);
    return vehicle != world.missionVehicles.end() && !vehicle->second.deleted;
}
bool vcsPlayerPrimaryBulletCollision(const CGame& runtime, bool includeExposedOccupants) {
    if (!runtime.missionEnvironment)
        return true;
    const auto& world = *runtime.missionEnvironment;
    if (!world.inVehicle)
        return world.playerCollisionEnabled;
    const int slot = runtime.occupiedVehicle;
    if (slot < 0 || size_t(slot) >= runtime.vehicles.size())
        return false;
    const auto& definition = runtime.vehicles[size_t(slot)].nativeDefinition;
    return definition.domain != eVehicleDomain::Unknown &&
           VcsPedPrimaryBulletCollision(false, true, includeExposedOccupants, definition.nativeType,
                                        int32_t(definition.modelId));
}
bool vcsMissionPrimaryBulletCollision(const CGame& runtime, const CScriptWorld::Character& character,
                                      bool includeExposedOccupants) {
    if (character.vehicle < 0 || character.attached)
        return character.collisionEnabled;
    if (!runtime.missionEnvironment || !vcsMissionResidentSeated(*runtime.missionEnvironment, character))
        return false;
    const auto& vehicle = runtime.missionEnvironment->missionVehicles.at(character.vehicle);
    if (vehicle.spawnedSlot < 0 || size_t(vehicle.spawnedSlot) >= runtime.vehicles.size())
        return false;
    const auto& physical = runtime.vehicles[size_t(vehicle.spawnedSlot)];
    const auto& definition = physical.nativeDefinition;
    return physical.scriptHandle == character.vehicle && definition.domain != eVehicleDomain::Unknown &&
           VcsPedPrimaryBulletCollision(false, true, includeExposedOccupants, definition.nativeType,
                                        int32_t(definition.modelId));
}
void hurtMissionCharacter(CGame& runtime, int32_t handle, float damage, bool playerAttack, uint8_t damageKind,
                          int32_t nativeWeapon = -1, CScriptWorld::DamageSource source = {},
                          bool headHit = false, bool critical = false, bool approved = false,
                          bool creditLocalPlayer = true, uint8_t hitPiece = 0, uint8_t hitDirection = 0,
                          const CVector* attackOrigin = nullptr, const CVector* contact = nullptr) {
    if (!runtime.missionEnvironment || !std::isfinite(damage) || damage <= 0)
        return;
    const auto found = runtime.missionEnvironment->missionCharacters.find(handle);
    if (found == runtime.missionEnvironment->missionCharacters.end())
        return;
    auto& character = found->second;
    if (!approved && runtime.routeMissionCharacterDamage) {
        CMissionCharacterDamage request{
            handle,       character.model,      damage,        playerAttack, damageKind,
            nativeWeapon, uint8_t(source.kind), source.handle, headHit,      critical};
        request.hitPiece = headHit ? 6 : hitPiece;
        request.hitDirection = hitDirection;
        if (runtime.routeMissionCharacterDamage(request))
            return;
    }
    // # CPlayerInfo::havoc: InflictDamage adds one before proof checks for player damage greater than three; a player-attributed death adds ten.
    if (creditLocalPlayer && playerAttack && damage > 3 &&
        source.kind != CScriptWorld::DamageSourceKind::Vehicle)
        ++runtime.missionEnvironment->playerHavoc;
    if (!character.alive || character.health <= 0 ||
        (character.damageProofs & NativePedDamageProof(runtime.crime.vcs, nativeWeapon, damageKind)) ||
        (character.onlyDamagedByPlayer && !playerAttack &&
         nativeWeapon != NativeDrowningWeapon(runtime.crime.vcs) &&
         nativeWeapon != NativeExplosionWeapon(runtime.crime.vcs)))
        return;
    {
        const bool seated = character.vehicle >= 0 && !character.attached;
        if (!VcsPedDamageContactAllowed(character.collisionEnabled && !seated,
                                        vcsMissionResidentSeated(*runtime.missionEnvironment, character),
                                        character.drownsInWater, nativeWeapon))
            return;
    }
    if ((source.kind == CScriptWorld::DamageSourceKind::Character) && source.handle > 0) {
        const auto attacker = runtime.missionEnvironment->missionCharacters.find(source.handle);
        if (attacker != runtime.missionEnvironment->missionCharacters.end() &&
            !MissionPedGangDamageAllowed(runtime.crime.vcs, character.gangDamageMask, attacker->second.type))
            return;
    }
    if (damageKind == 1)
        damage = MissionPedInstantHitDamage(character, nativeWeapon, damage);
    if ((damageKind == 16) && source.kind == CScriptWorld::DamageSourceKind::Character &&
        source.handle > 0) {
        const auto attacker = runtime.missionEnvironment->missionCharacters.find(source.handle);
        if (attacker != runtime.missionEnvironment->missionCharacters.end() && attacker->second.pedStat >= 0)
            damage *= attacker->second.behavior.statAttackStrength;
    }
    float weakness = character.pedStat >= 0 ? character.behavior.statDefendWeakness : 1.0f;
    const uint8_t piece = headHit ? 6 : hitPiece;
    const bool enabled = character.criticalHits;
    critical = critical && enabled && damageKind == 1;
    if (damageKind == 1 && enabled && !critical) {
        if (NativePedCriticalNeedsRandom(runtime.crime.vcs, nativeWeapon))
            randomUnit(runtime);
        critical = NativePedCriticalRoll(runtime.crime.vcs, nativeWeapon, enabled, false, runtime.combatRandom);
    }
    const auto result = ApplyNativePedDamage(character.health, character.armour, damage, false, weakness,
                                             NativeDamageBypassesArmour(runtime.crime.vcs, nativeWeapon),
                                             critical && piece >= 2 && piece <= 6);
    if (!result.accepted)
        return;
    auto& dismemberment = runtime.missionCombat[handle].dismemberment;
    const uint8_t removed = VcsDismemberment::damageMask(
        runtime.extendedAndSaFeatures, runtime.crime.vcs, false, !enabled,
        character.vehicle >= 0 || character.attached, damageKind, nativeWeapon, piece, critical, result.fatal,
        runtime.dismembermentAttack, runtime.dismembermentRandom, dismemberment);
    CVector dismembermentSource = runtime.playerPosition;
    const CVector* dismembermentOrigin = playerAttack ? &dismembermentSource : nullptr;
    if (source.kind == CScriptWorld::DamageSourceKind::Character) {
        const auto attacker = runtime.missionEnvironment->missionCharacters.find(source.handle);
        if (attacker != runtime.missionEnvironment->missionCharacters.end()) {
            dismembermentSource = {attacker->second.x, attacker->second.y, attacker->second.z};
            dismembermentOrigin = &dismembermentSource;
        }
    }
    VcsDismemberment::record(dismemberment, removed, runtime.elapsed,
                                   {character.x, character.y, character.z}, dismembermentOrigin,
                                   runtime.advancedSaAnimations() && damageKind == 1);
    dismemberment.modelId = character.model;
    character.dismemberedParts = dismemberment.removedMask;
    if (removed)
        QueueDismembermentScream(runtime, int(runtime.pedestrians.size()) + handle,
                                          {character.x, character.y, character.z}, nativeWeapon, 0, removed);
    character.armour = result.armour;
    character.health = result.health;
    const bool meleeImpact =
        damageKind == 16 && result.applied > 0 && IsNativeMeleeWeapon(runtime.weapons, nativeWeapon);
    if (runtime.ragdollEnabled && !runtime.coopGuest && (damageKind == 1 || meleeImpact) &&
        character.vehicle < 0 && !character.attached && !character.positionFrozen &&
        !character.networkControlled &&
        !PlayerReactionHoldsTarget(runtime.playerReaction, eReactionTargetKind::Mission, handle,
                                   uint32_t(character.model)) &&
        !runtime.missionEnvironment->cutscene.playing && !runtime.missionCombat[handle].water.active) {
        const auto* origin =
            attackOrigin ? attackOrigin : (playerAttack && !creditLocalPlayer ? nullptr : dismembermentOrigin);
        QueueCombatImpact(runtime.missionCombat[handle].ragdoll, {character.x, character.y, character.z},
                          origin, character.heading + 90.f, hitDirection, piece, result.applied, meleeImpact,
                          result.fatal, contact);
    }
    if (meleeImpact) {
        CancelMelee(runtime.missionCombat[handle].melee);
    }
    if ((damageKind == 1 || meleeImpact) && MissionBulletReactionAllowed(runtime, handle)) {
        auto& combat = runtime.missionCombat[handle];
        CBulletImpact impact;
        impact.weapon = nativeWeapon;
        impact.canKnockDown = !meleeImpact && !combat.ragdoll.impact.pending && character.canBeShotInVehicle;
        impact.heading = character.heading + 90;
        impact.speed = character.movementSpeed;
        impact.verticalSpeed = combat.verticalSpeed;
        if (character.nativePedRandomSeedInitialized) {
            combat.bulletReaction.entitySeed = character.nativePedRandomSeed;
            combat.bulletReaction.entitySeedInitialized = true;
        }
        if (playerAttack || (source.kind == CScriptWorld::DamageSourceKind::Character &&
                             source.handle == (0)))
            impact.sourceDirection = {runtime.playerPosition.x - character.x,
                                      runtime.playerPosition.y - character.y, 0};
        else if (source.kind == CScriptWorld::DamageSourceKind::Character) {
            const auto attacker = runtime.missionEnvironment->missionCharacters.find(source.handle);
            if (attacker != runtime.missionEnvironment->missionCharacters.end())
                impact.sourceDirection = {attacker->second.x - character.x, attacker->second.y - character.y,
                                          0};
        } else if (source.kind == CScriptWorld::DamageSourceKind::Vehicle) {
            const auto attacker = runtime.missionEnvironment->missionVehicles.find(source.handle);
            if (attacker != runtime.missionEnvironment->missionVehicles.end())
                impact.sourceDirection = {attacker->second.x - character.x, attacker->second.y - character.y,
                                          0};
        }
        if (BeginBulletReaction(runtime, combat.bulletReaction, hitDirection, impact)) {
            combat.melee = {};
            combat.ranged = {};
            if (combat.bulletReaction.knockdown) {
                combat.contact.clear();
                combat.crouchPose = {};
                character.movementSpeed = 0;
                combat.grounded = false;
                combat.verticalSpeed = combat.bulletReaction.fall.velocity[2];
                combat.fall = {};
                combat.landingTime = 0;
            }
        }
    }
    character.lastWeaponDamage = nativeWeapon;
    if (source.kind == CScriptWorld::DamageSourceKind::None && playerAttack)
        source = {CScriptWorld::DamageSourceKind::Character, 0};
    character.lastDamageSource = source;
    if (playerAttack && !GangPlayerProtected(runtime, character.type))
        character.provokedByPlayer = true;
    if (character.health <= 0) {
        RetireBulletReaction(runtime.missionCombat[handle].bulletReaction);
        character.walkingToTarget = false;
        if (!character.deathRecorded) {
            character.deathStartedAt = runtime.missionEnvironment->gameMilliseconds;
            character.deathRecorded = true;
        }
        const auto death =
            NativeDeathAssociation(runtime.crime.vcs, damageKind, nativeWeapon, piece, hitDirection, critical);
        character.animationId = death.animation;
        character.animationGroup = 0;
        character.animationBlend = death.blendRate;
        character.animationStartedAt = character.deathStartedAt;
        character.animationLoop = false;
        runtime.missionEnvironment->scriptedCharacterAnimations.erase(handle);
        const auto car = runtime.missionEnvironment->missionVehicles.find(character.vehicle);
        const bool canExit = character.vehicle >= 0 && !character.attached &&
                             car != runtime.missionEnvironment->missionVehicles.end() && !car->second.deleted &&
                             (car->second.doorLock == 0 || car->second.doorLock == 1);
        if (canExit) {
            character.behavior.leavingVehicleToDie = true;
            character.behavior.dyingExitStartedAt = runtime.missionEnvironment->gameMilliseconds;
            character.objective = 0x00F1;
            character.objectiveTarget = character.vehicle;
        } else
            character.alive = false;
        if (creditLocalPlayer && playerAttack && !character.playerKillCounted) {
            runtime.recordCloseExecutionBlood({character.x, character.y, character.z}, damageKind, headHit,
                                              true);
            character.playerKillCounted = true;
            runtime.missionEnvironment->playerHavoc += 10u;
            ++runtime.modelsKilledByPlayer[character.model];
            CFortBaxterRetailResponse::recordSoldierDeath(runtime.fortBaxterKills,
                                                              runtime.fortBaxterPendingDeaths, character.model);
            runtime.statistics["PeopleKilledByPlayer"] += 1;
            {
                recordVcsPedestrianKill(runtime, character.isChrisCriminal ? 18 : character.type,
                                        damageKind == 1 && headHit);
            }
            RegisterKillFrenzyDeath(runtime, character.model, nativeWeapon, damageKind == 1 && headHit);
        } else if (creditLocalPlayer && !playerAttack) {
            using Kind = CScriptWorld::DamageSourceKind;
            // Only credit a known assailant; script removal and environmental death
            // have no other killer. The positive-health entry guard prevents re-credit.
            if ((source.kind == Kind::Character && source.handle > 0 && source.handle != handle) ||
                (source.kind == Kind::Vehicle && source.handle >= 0))
                ++runtime.statistics["PeopleKilledByOthers"];
        }
    }
    if (!removed && ((character.health <= 0) || nativeWeapon == NativeFallWeapon(true))) {
        CSoundEvent reaction(eSound::Damage);
        reaction.speaker = int(runtime.pedestrians.size()) + handle;
        reaction.position = {character.x, character.y, character.z};
        reaction.positioned = true;
        reaction.weapon = nativeWeapon;
        reaction.fatal = character.health <= 0;
        reaction.nativeSpeech = CharacterDamageSpeech(true, nativeWeapon, reaction.fatal);
        StampCharacterSoundEvent(runtime, reaction);
        runtime.soundEvents.push_back(reaction);
    }
    const bool bloodAllowed =
        character.bleeding && BloodDamageAllowed(runtime.crime.vcs, damageKind, nativeWeapon);
    if (character.health <= 0)
        runtime.missionCombat[handle].corpseBlood.suppressPool = !bloodAllowed;
    if (bloodAllowed && result.applied > result.absorbed) {
        const auto& combat = runtime.missionCombat[handle];
        MarkBloodRunover(runtime, {character.x, character.y, character.z}, nativeWeapon);
        const CVector impact = combat.anchorsValid
                                   ? (headHit ? combat.head : combat.torso)
                                   : CVector{character.x, character.y, character.z + (headHit ? 1.6f : 1.05f)};
        CVector origin = runtime.playerMuzzleValid ? runtime.playerMuzzle
                                                   : CVector{runtime.playerPosition.x, runtime.playerPosition.y,
                                                             runtime.playerPosition.z + 1.05f};
        const CVector* sourcePosition = playerAttack ? &origin : nullptr;
        if (source.kind == CScriptWorld::DamageSourceKind::Character && source.handle > 0) {
            const auto attacker = runtime.missionEnvironment->missionCharacters.find(source.handle);
            if (attacker != runtime.missionEnvironment->missionCharacters.end()) {
                origin = {attacker->second.x, attacker->second.y, attacker->second.z + 1.0f};
                sourcePosition = &origin;
            }
        }
        EmitBloodImpact(runtime, impact, result.applied - result.absorbed, sourcePosition, headHit);
    }
}
bool localPlayerVehicleAttacker(const CGame& runtime, CScriptWorld::DamageSource source) {
    using Kind = CScriptWorld::DamageSourceKind;
    if (source.kind == Kind::Character)
        return source.handle == (0);
    return source.kind == Kind::Vehicle && source.handle >= 0 && runtime.playerVehicleSeat < 0 &&
           runtime.occupiedVehicle >= 0 && size_t(runtime.occupiedVehicle) < runtime.vehicles.size() &&
           runtime.vehicles[size_t(runtime.occupiedVehicle)].scriptHandle == source.handle;
}

bool delayedVehicleWeaponExplosion(bool vcs, int32_t weapon) {
    // # CVehicle::InflictDamage, PS2 0x3E8628.
    switch (weapon) {
    case 12:
    case 15:
    case 17:
    case 18:
    case 32:
    case 44:
        return true;
    default:
        return false;
    }
}

float vehicleWeaponHealthLoss(const CScriptWorld* world, int32_t status, float damage) {
    // # Both games halve damage to STATUS_PLAYER once progress reaches 100%.
    return status == 0 && world && world->progressTotal > 0 && world->progressMade >= world->progressTotal
               ? damage * .5f
               : damage;
}

bool acceptsVehicleBlastImpulse(const CGame& runtime, const CVehicle& vehicle) {
    if (vehicle.positionFrozen || vehicle.craneCarried || vehicle.coopControlled || vehicle.coopSeatReserved ||
        vehicle.psychicControlled || VehiclePositionFrozen(runtime.missionEnvironment, vehicle.scriptHandle))
        return false;
    if (!runtime.missionEnvironment || vehicle.scriptHandle < 0)
        return true;
    const auto& ropes = runtime.missionEnvironment->vehicleRopes;
    return std::none_of(ropes.begin(), ropes.end(), [&](const auto& entry) {
        return entry.second.attachedVehicle == vehicle.scriptHandle;
    });
}

void applyVehicleBlastImpulse(CVehicle& vehicle, float forward, float lateral, float up) {
    if (forward == 0 && lateral == 0 && up == 0)
        return;
    vehicle.playerExitAnchor.reset();
    vehicle.nativeRest = {};
    vehicle.vcsTrafficRail.active = false;
    vehicle.speed += forward;
    vehicle.lateralSpeed += lateral;
    vehicle.suspensionVelocity = vehicle.verticalSpeed = vehicle.chassisVerticalSpeed() + up;
}

}

void revcsDamageVehicle(CGame& runtime, size_t slot, float damage, uint8_t damageKind,
                                    int32_t nativeWeapon, CScriptWorld::DamageSource source,
                                    const CVector* damagePoint, bool pedSource) {
    if (slot >= runtime.vehicles.size() || !std::isfinite(damage) || damage <= 0)
        return;
    auto& vehicle = runtime.vehicles[slot];
    const bool player = localPlayerVehicleAttacker(runtime, source);
    const bool remotePlayer = runtime.coopConnected &&
                              source.kind == CScriptWorld::DamageSourceKind::Character && source.handle == -2;
    if (player && runtime.coopConnected && !runtime.coopFriendlyFire && vehicle.coopControlled)
        return;
    if (vehicle.health <= 0 || !vehicle.canBeDamaged || (vehicle.damageProofs & damageKind))
        return;
    if (!VehicleDamageSourceAllowed(runtime, slot, player || remotePlayer))
        return;
    const int32_t status = LiveVehicleDamageStatus(runtime, slot);
    if (!VcsVehicleWeaponDamageAdmitted(nativeWeapon, status, vehicle.health))
        return;
    damage = vehicleWeaponHealthLoss(runtime.missionEnvironment, status, damage);
    if (damageKind == 8) {
        damage = CalcVehicleCollisionDamage(vehicle, damage, int(slot) == runtime.occupiedVehicle);
    }
    const auto& definition = vehicle.nativeDefinition;
    if ((pedSource || source.kind == CScriptWorld::DamageSourceKind::Character) &&
        (definition.nativeType == 0 || definition.motorcycle()) && vehicle.canBurstTyres &&
        VcsVehicleTyres::gunfireChance(runtime.crime.vcs, nativeWeapon, player)) {
        std::array<float, 16> frame{};
        const bool frameValid =
            slot < runtime.vehicleWorldMatrices.size()
                ? (frame = runtime.vehicleWorldMatrices[slot], true)
                : runtime.missionEnvironment && runtime.missionEnvironment->vehicleWorldMatrix &&
                      runtime.missionEnvironment->vehicleWorldMatrix(vehicle.scriptHandle, frame);
        if (frameValid && VcsVehicleTyres::gunfireBursts(runtime.crime.vcs, nativeWeapon, player,
                                                               VcsNativeRandom(runtime.combatRandom))) {
            CVector position{};
            // # Shotguns pass zero instead of the hit position.
            if (damagePoint && !(nativeWeapon >= 21 && nativeWeapon <= 23))
                position = *damagePoint;
            const float x = position.x - frame[12], y = position.y - frame[13];
            const size_t tyre = VcsVehicleTyres::nearest(
                definition.twoWheels(), frame[4] * x + frame[5] * y, frame[0] * x + frame[1] * y);
            BurstGameTyre(runtime, slot, tyre, false);
        }
    }
    const float previousHealth = vehicle.health;
    vehicle.health = std::max(0.0f, vehicle.health - damage);
    if (vehicle.health < previousHealth && (damageKind == 1 || damageKind == 16))
        ThreatenVcsDriver(runtime, slot, eVcsDriverThreat::Attack);
    CaptureVehicleFireSource(runtime, slot, source, false, previousHealth);
    if (previousHealth > 0 && vehicle.health <= 0)
        ArmVehicleLethalExplosion(runtime, slot, source,
                                  delayedVehicleWeaponExplosion(runtime.crime.vcs, nativeWeapon));
    if (player && vehicle.health <= 0)
        RegisterKillFrenzyDeath(runtime, int32_t(vehicle.nativeDefinition.modelId), nativeWeapon, false, true);
    if (runtime.missionEnvironment) {
        const auto found = runtime.missionEnvironment->missionVehicles.find(vehicle.scriptHandle);
        if (found != runtime.missionEnvironment->missionVehicles.end()) {
            found->second.health = vehicle.health;
            found->second.alive = vehicle.health > 0;
            found->second.lastWeaponDamage = nativeWeapon;
            found->second.lastDamageSource = source;
        }
    }
}
namespace {

int traceMissionVehicles(const CGame& runtime, const CVector& start, const CVector& end, float& nearest,
                         CVector& normal, int ignoredVehicle = -1, int secondIgnoredVehicle = -1,
                         int* tyreHit = nullptr) {
    int result = -1;
    if (tyreHit)
        *tyreHit = -1;
    for (size_t index = 0; index < runtime.vehicles.size(); ++index) {
        const auto& vehicle = runtime.vehicles[index];
        if (int(index) == ignoredVehicle || int(index) == secondIgnoredVehicle || !vehicle.collisionEnabled ||
            !vehicle.nativeDefinition.collision)
            continue;
        std::array<float, 16> matrix{};
        if (index < runtime.vehicleWorldMatrices.size())
            matrix = runtime.vehicleWorldMatrices[index];
        else if (!runtime.missionEnvironment || !runtime.missionEnvironment->vehicleWorldMatrix ||
                 !runtime.missionEnvironment->vehicleWorldMatrix(vehicle.scriptHandle, matrix))
            continue;
        const float beforeBody = nearest;
        const bool body =
            TraceCollisionModel(*vehicle.nativeDefinition.collision, matrix, start, end, nearest, normal);
        if (body) {
            result = int(index);
            if (tyreHit)
                *tyreHit = -1;
        }
        if (tyreHit) {
            const auto tyre = VcsVehicleTyres::trace(vehicle.nativeDefinition, vehicle.wheelPositions,
                                                           matrix, start, end, beforeBody);
            const float direction =
                (end.x - start.x) * matrix[0] + (end.y - start.y) * matrix[1] + (end.z - start.z) * matrix[2];
            const float side = (start.x + (end.x - start.x) * nearest - matrix[12]) * matrix[0] +
                               (start.y + (end.y - start.y) * nearest - matrix[13]) * matrix[1] +
                               (start.z + (end.z - start.z) * nearest - matrix[14]) * matrix[2];
            const bool sideEntry = body && ((direction < -.85f && side > 0) || (direction > .85f && side < 0));
            if (tyre.tyre >= 0 && (tyre.fraction < nearest || sideEntry)) {
                nearest = tyre.fraction;
                normal = tyre.normal;
                result = int(index);
                *tyreHit = tyre.tyre;
            }
        }
    }
    return result;
}
#include "src/vehicles/VehicleSeamineRuntime.h"

int32_t promoteShotDriver(CGame& runtime, size_t slot) {
    if (!runtime.missionEnvironment || !AmbientDriverEligible(runtime, slot))
        return -1;
    auto& vehicle = runtime.vehicles[slot];
    const auto aim = vehicle.driverAim;
    if (!aim.valid)
        return -1;
    CTrafficActor actor{};
    actor.position = aim.vehiclePosition;
    actor.yaw = aim.vehicleYaw;
    const int32_t handle = PromoteCarjackDriver(runtime, slot, actor, {aim.root.x, aim.root.y, aim.root.z});
    if (handle < 0)
        return -1;
    auto& world = *runtime.missionEnvironment;
    auto& state = world.missionVehicles.at(vehicle.scriptHandle);
    state.driver = handle;
    state.engineOn = vehicle.engineOn;
    state.doorLock = vehicle.doorLock;
    state.damageProofs = vehicle.damageProofs;
    state.collisionEnabled = vehicle.collisionEnabled;
    state.visible = vehicle.visible;
    state.clumpVisible = vehicle.clumpVisible;
    state.autoPilotMission = vehicle.autoPilotMission;
    state.aiActive = vehicle.aiActive;
    state.aiMission = vehicle.aiMission;
    state.aiTargetVehicle = vehicle.aiTargetVehicle;
    state.aiMissionStartedAt = vehicle.aiMissionStartedAt;
    state.drivingStyle = vehicle.drivingStyle;
    state.fastLane = vehicle.fastLane;
    state.lanePolicySet = vehicle.lanePolicySet;
    state.convoy = vehicle.convoy;
    state.avoidLevelTransitions = vehicle.avoidLevelTransitions;
    state.straightLineDistance = vehicle.straightLineDistance;
    vehicle.hasDriver = false;
    vehicle.missionDriver = true;
    vehicle.driverAim = {};
    auto& character = world.missionCharacters.at(handle);
    character.canBeShotInVehicle = true;
    auto& pose = runtime.missionCombat[handle];
    pose.head = aim.head;
    pose.torso = aim.torso;
    pose.nativeRoot = aim.root;
    pose.anchorsValid = pose.nativeRootValid = true;
    if (runtime.targetedDriverIdentity == aim.identity) {
        runtime.targetedDriverIdentity = 0;
        world.playerTarget = {CScriptWorld::TargetKind::Character, handle};
    }
    return handle;
}

struct VehicleOccupantShot {
    int32_t character = -1;
    float fraction = 1;
    uint8_t piece = 0;
    int32_t ambient = -1;
    size_t driverSlot = SIZE_MAX;
};
VehicleOccupantShot traceVcsVehicleOccupantHead(const CGame& runtime, const CVector& start, const CVector& end,
                                                int vehicleSlot, int32_t ignoredCharacter,
                                                float maximumFraction = 1) {
    VehicleOccupantShot result;
    if (!runtime.missionEnvironment || vehicleSlot < 0 ||
        size_t(vehicleSlot) >= runtime.vehicles.size())
        return result;
    const auto& world = *runtime.missionEnvironment;
    const int32_t handle = runtime.vehicles[size_t(vehicleSlot)].scriptHandle;
    std::vector<std::pair<int32_t, int32_t>> occupants;
    if (ignoredCharacter != 0 && world.inVehicle && runtime.occupiedVehicle == vehicleSlot &&
        world.playerCanBeShotInVehicle && runtime.playerHeadValid)
        occupants.emplace_back(runtime.playerVehicleSeat, 0);
    const auto vehicle = world.missionVehicles.find(handle);
    if (vehicle != world.missionVehicles.end() && !vehicle->second.deleted) {
        for (const auto& entry : world.missionCharacters) {
            const auto& character = entry.second;
            if (entry.first == ignoredCharacter || character.vehicle != handle || character.attached ||
                character.removeFromWorld || !character.canBeShotInVehicle || !character.alive ||
                character.health <= 0 || !character.visible || !character.renderAlpha)
                continue;
            if (character.passengerSeat < 0 && vehicle->second.driver != entry.first)
                continue;
            const auto pose = runtime.missionCombat.find(entry.first);
            if (pose != runtime.missionCombat.end() && pose->second.anchorsValid)
                occupants.emplace_back(character.passengerSeat, entry.first);
        }
    }
    std::sort(occupants.begin(), occupants.end());
    float nearest = maximumFraction;
    for (const auto& occupant : occupants) {
        const auto head =
            occupant.second == 0 ? runtime.playerHead : runtime.missionCombat.at(occupant.second).head;
        if (!std::isfinite(head.x) || !std::isfinite(head.y) || !std::isfinite(head.z))
            continue;
        if (VcsVehicleHeadIntersection({start.x, start.y, start.z}, {end.x, end.y, end.z},
                                       {head.x, head.y, head.z}, nearest))
            result = {occupant.second, nearest, 6};
    }
    const uint64_t crew = runtime.vehicles[size_t(vehicleSlot)].serviceCrewIdentity;
    if (crew)
        for (size_t index = 0; index < runtime.pedestrians.size(); ++index) {
            const auto& passenger = runtime.pedestrians[index];
            if (passenger.serviceVehicleIdentity != crew || passenger.health <= 0 || !passenger.headValid ||
                !std::isfinite(passenger.head.x) || !std::isfinite(passenger.head.y) ||
                !std::isfinite(passenger.head.z))
                continue;
            if (VcsVehicleHeadIntersection({start.x, start.y, start.z}, {end.x, end.y, end.z},
                                           {passenger.head.x, passenger.head.y, passenger.head.z}, nearest))
                result = {-1, nearest, 6, int32_t(index)};
        }
    const auto driver = TraceAmbientDrivers(runtime, start, end, nearest, -1, vehicleSlot);
    if (driver.slot != SIZE_MAX)
        result = {-1, driver.fraction, driver.piece, -1, driver.slot};
    return result;
}
VehicleOccupantShot traceVehicleOccupantShot(const CGame& runtime, const CWorld& world,
                                             const std::vector<CTrafficActor>& pedestrians,
                                             const CVector& start, const CVector& end, int vehicleSlot,
                                             int32_t ignoredCharacter, int ignoredPedestrian) {
    VehicleOccupantShot result;
    if (!runtime.missionEnvironment || vehicleSlot < 0 ||
        size_t(vehicleSlot) >= runtime.vehicles.size())
        return result;
    const auto& mission = *runtime.missionEnvironment;
    const int32_t vehicle = runtime.vehicles[size_t(vehicleSlot)].scriptHandle;
    if (vehicle < 0)
        return result;
    float nearest = TraceNativeSegment(world, start, end);
    CVector normal{};
    for (const auto& object : mission.objects)
        TraceScriptObject(world, object, start, end, nearest, normal);
    traceMissionVehicles(runtime, start, end, nearest, normal, vehicleSlot);
    const auto sphere = [&](const CVector& center, float radius, int32_t candidate, uint8_t piece) {
        const float dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z;
        const float ox = start.x - center.x, oy = start.y - center.y, oz = start.z - center.z;
        const float a = dx * dx + dy * dy + dz * dz, b = ox * dx + oy * dy + oz * dz;
        const float c = ox * ox + oy * oy + oz * oz - radius * radius;
        const float discriminant = b * b - a * c;
        if (a < .000001f || discriminant < 0)
            return;
        const float fraction = c <= 0 ? 0.0f : (-b - std::sqrt(discriminant)) / a;
        if (fraction < 0 || fraction >= nearest)
            return;
        nearest = fraction;
        result = {candidate, fraction, piece};
    };
    for (size_t index = 0; index < pedestrians.size() && index < runtime.pedestrians.size(); ++index) {
        const auto& ped = runtime.pedestrians[index];
        if (int(index) == ignoredPedestrian || ped.health <= 0 || ped.scriptHandle >= 0)
            continue;
        sphere(chest(pedestrians[index].position), .4f, -1, 0);
        if (ped.headValid)
            sphere(ped.head, .18f, -1, 6);
    }
    if (ignoredCharacter != 0 && runtime.health > 0) {
        const bool seated = mission.inVehicle;
        const bool selected =
            seated && mission.occupiedMissionVehicle == vehicle && mission.playerTestShotInVehicle;
        if (selected || (!seated && mission.playerCollisionEnabled)) {
            sphere(runtime.playerTorsoValid ? runtime.playerTorso : chest(runtime.playerPosition), .4f,
                   selected ? 0 : -1, 0);
        }
    }
    for (const auto& entry : mission.missionCharacters) {
        const auto& character = entry.second;
        if (entry.first == ignoredCharacter || !character.alive || character.health <= 0 ||
            !character.visible || character.removeFromWorld)
            continue;
        const bool seated = character.vehicle >= 0 && !character.attached;
        const bool selected = seated && character.vehicle == vehicle && character.testShotInVehicle;
        if (!selected && (seated || !character.collisionEnabled))
            continue;
        std::vector<CScriptWorld::CharacterHitSphere> nativeSpheres;
        const bool native =
            selected && mission.characterHitSpheres && mission.characterHitSpheres(entry.first, nativeSpheres);
        if (native) {
            for (const auto& volume : nativeSpheres) {
                if (!std::isfinite(volume.radius) || volume.radius <= 0)
                    continue;
                if (VcsPedSphereIntersection({start.x, start.y, start.z}, {end.x, end.y, end.z}, volume.center,
                                             volume.radius, nearest))
                    result = {entry.first, nearest, volume.piece};
            }
        } else {
            const auto pose = runtime.missionCombat.find(entry.first);
            if (character.crouch.active && (pose == runtime.missionCombat.end() || !pose->second.anchorsValid))
                continue;
            const auto center = pose != runtime.missionCombat.end() && pose->second.anchorsValid
                                    ? pose->second.torso
                                    : chest({character.x, character.y, character.z});
            sphere(center, .4f, selected ? entry.first : -1, 0);
            if (pose != runtime.missionCombat.end() && pose->second.anchorsValid)
                sphere(pose->second.head, .18f, selected ? entry.first : -1, 6);
        }
    }
    return result;
}
bool visible(const CWorld& world, const CVector& a, const CVector& b) {
    return TraceNativeSegment(world, chest(a), chest(b)) >= 0.995f;
}

float randomUnit(CGame& runtime) {
    return NativeRandomUnit(runtime.combatRandom);
}
bool npcRangedAnimation(const CGame& runtime, const CPed& ped, const CWeaponDefinition& weapon,
                        CNpcRangedTiming& result) {
    if (!runtime.missionEnvironment || !runtime.missionEnvironment->weaponAnimationDuration)
        return false;
    return VcsNpcRangedAnimation(
        runtime.crime.vcs, ped.usesPoliceWeaponAnimation(runtime.crime.vcs, weapon.vcsPsp), weapon,
        runtime.missionEnvironment->weaponAnimationDuration, result, ped.extendedCrouch);
}
struct NpcRangedEvents {
    bool shot = false, reloadSound = false;
};
NpcRangedEvents stepNpcRangedAssociation(CRangedAttack& attack, const CNpcRangedTiming& timing,
                                         const CWeaponDefinition& weapon, size_t slot, int& magazine,
                                         int& ammunition, float& reloadTime, float dt, bool canAttack,
                                         bool infiniteAmmo, bool minigun) {
    NpcRangedEvents events;
    const auto beginReload = [&]() {
        attack.reloading = true;
        attack.reloadPending = false;
        attack.animationId = timing.reloadId;
        attack.time = 0;
        attack.blend = 0;
    };
    attack.cancelling = false;
    if (!attack.active) {
        if (!canAttack || ammunition <= 0)
            return events;
        attack.active = true;
        attack.weapon = slot;
        attack.animationId = timing.fireId;
        attack.time = 0;
        attack.blend = 0;
        if (magazine <= 0) {
            reloadTime = weapon.reloadSeconds;
            attack.reloadPending = true;
            if (timing.reloadDuration > 0)
                beginReload();
            else if (!minigun)
                attack.time = timing.loopEnd;
        }
        return events;
    }
    attack.blend = std::min(1.0f, attack.blend + 8.0f * dt);
    if (attack.reloading) {
        if (timing.reloadDuration <= 0) {
            attack = {};
            return events;
        }
        const float previous = attack.time;
        attack.time = std::min(timing.reloadDuration, previous + dt);
        events.reloadSound =
            attack.blend > .2f && previous < timing.reloadSoundTime && attack.time >= timing.reloadSoundTime;
        if (magazine <= 0 && reloadTime < 0 && attack.time >= timing.reloadDuration * .9f) {
            magazine = std::min(weapon.clipSize, ammunition);
            reloadTime = 0;
        }
        if (attack.time >= timing.reloadDuration && (magazine > 0 || ammunition <= 0)) {
            attack.reloading = false;
            attack.animationId = timing.fireId;
            attack.time = (weapon.nativeFlags & 0x800u) ? std::max(0.0f, timing.loopStart - .04f) : 0;
            attack.blend = 0;
            if (!canAttack || ammunition <= 0)
                attack = {};
        }
        return events;
    }
    if (attack.reloadPending && reloadTime < 0) {
        magazine = std::min(weapon.clipSize, ammunition);
        reloadTime = 0;
        attack.reloadPending = false;
        if (attack.time >= timing.loopEnd) {
            attack.time = timing.loopStart;
            return events;
        }
    }
    const float previous = attack.time;
    attack.time = std::min(timing.duration, previous + dt);
    if (canAttack && !attack.reloadPending && magazine > 0 && ammunition > 0 &&
        NpcFireMarkerCrossed(previous, attack.time, timing.fireTime)) {
        events.shot = true;
        --magazine;
        if (!infiniteAmmo)
            --ammunition;
        if (magazine == 0 && ammunition > 0) {
            attack.reloadPending = true;
            reloadTime = weapon.reloadSeconds;
        }
    }
    if (attack.time > timing.loopEnd || attack.time >= timing.duration) {
        if (ammunition <= 0)
            attack = {};
        else if (attack.reloadPending && timing.reloadDuration > 0)
            beginReload();
        // # The Minigun keeps its fire loop running while the refill timer is active.
        else
            attack.time = attack.reloadPending && !minigun ? timing.loopEnd : timing.loopStart;
    }
    return events;
}
void cancelNpcRangedAttack(CGame& runtime, CPed& ped, float seconds) {
    auto& attack = ped.ranged;
    if (!attack.active)
        return;
    if (ped.health <= 0 || ped.water.active || ped.weapon >= runtime.weapons.size() ||
        attack.weapon != ped.weapon) {
        attack = {};
        return;
    }
    const bool reload = attack.reloadPending || attack.reloading;
    if (reload && ped.reloading < 0 && ped.magazine <= 0) {
        ped.magazine = std::min(runtime.weapons[ped.weapon].clipSize, ped.ammunition);
        ped.reloading = 0;
    }
    attack.cancelling = true;
    attack.blend = std::max(0.0f, attack.blend - 8.0f * seconds);
    if (attack.blend == 0 && (!reload || ped.magazine > 0 || ped.ammunition <= 0))
        attack = {};
}
void sound(CGame& runtime, eSound type, CVector position, int weapon = -1, int speaker = -1,
           const CMeleeAttack* melee = nullptr, bool meleeHitSolid = false) {
    CSoundEvent event(type);
    event.position = position;
    event.weapon = weapon;
    event.positioned = true;
    event.speaker = speaker;
    if ((type == eSound::WeaponShot) && weapon >= 0 &&
        size_t(weapon) < runtime.weapons.size()) {
        const auto& gun = runtime.weapons[size_t(weapon)];
        if (gun.nativeId >= 19 && gun.nativeId <= 35 && (gun.fireType == 1 || gun.fireType == 2))
            for (size_t slot = 0; slot < runtime.movementCars.size(); ++slot)
                if (separation(runtime.movementCars[slot].position, position) < 30.f)
                    ThreatenVcsDriver(runtime, slot, eVcsDriverThreat::Gunshot);
    }
    if (melee && weapon >= 0 && size_t(weapon) < runtime.weapons.size()) {
        const auto& move = WeaponFightMove(runtime.weapons[size_t(weapon)], melee->sequence, melee->moving);
        const auto cue = type == eSound::MeleeSwing ? move.swingAudioEvent : move.contactAudioEvent;
        if (move.valid && cue)
            event.nativePedAudioEvent = cue;
        event.meleeHitSolid = meleeHitSolid;
    }
    StampCharacterSoundEvent(runtime, event);
    runtime.soundEvents.push_back(event);
}
void particle(CGame& runtime, eParticleKind kind, CVector position, CVector velocity, float size,
              float lifetime);
static bool protectedSoldier(const CGame& runtime, int32_t type, int32_t model) {
    return runtime.missionEnvironment && runtime.missionEnvironment->vcsWeatherPsp &&
           CFortBaxterRetailResponse::trackedModel(model) && GangPlayerProtected(runtime, type);
}

static bool exemptVictim(const CGame& runtime, const CPed& victim) {
    return victim.zombie.active ||
           protectedSoldier(runtime, victim.stats.pedType, int32_t(victim.stats.modelId));
}

enum class PedHitVoice { Normal, Suppressed };

void hurtPed(CGame& runtime, size_t index, float damage, const CVector& position, bool playerAttack,
             bool bleed = true, eCrime crime = eCrime::Assault,
             const CWeaponDefinition* attackerWeapon = nullptr, const CVector* source = nullptr,
             bool directPlayerSource = true, bool headHit = false, int32_t nativeWeapon = -1,
             uint8_t hitPiece = 0, uint8_t hitDirection = 0, uint8_t damageKind = 255, float heading = 0,
             float horizontalSpeed = -1, bool pedestrianAttack = false, const CVector* shotImpact = nullptr,
             PedHitVoice voice = PedHitVoice::Normal) {
    auto& ped = runtime.pedestrians[index];

    if (ped.scriptHandle >= 0 || ped.health <= 0 || damage <= 0)
        return;
    if (playerAttack && directPlayerSource && damage > 3 && runtime.missionEnvironment)
        ++runtime.missionEnvironment->playerHavoc;
    const bool wasHostile = ped.hostile;
    const bool protectedPlayer = GangPlayerProtected(runtime, ped.stats.pedType);
    const float weakness = ped.stats.valid ? ped.stats.defendWeakness : 1.0f;
    if (!std::isfinite(weakness) || weakness < 0)
        return;
    if (attackerWeapon)
        nativeWeapon = attackerWeapon->nativeId;
    if (damageKind == 255)
        damageKind = attackerWeapon             ? (attackerWeapon->fireType == 0 ? 16 : 1)
                     : crime == eCrime::Runover ? 8
                                                : 16;
    if ((voice == PedHitVoice::Normal) && (damageKind == 1 || damageKind == 16))
        RequestWeaponHitSpeech(runtime, int(index), position, nativeWeapon);
    const uint8_t piece = headHit ? 6 : hitPiece;
    bool critical = false;
    if (damageKind == 1) {
        if (NativePedCriticalNeedsRandom(runtime.crime.vcs, nativeWeapon))
            randomUnit(runtime);
        critical = NativePedCriticalRoll(runtime.crime.vcs, nativeWeapon, true, false, runtime.combatRandom);
    }
    const auto result = ApplyNativePedDamage(ped.health, ped.armour, damage, false, weakness,
                                             NativeDamageBypassesArmour(runtime.crime.vcs, nativeWeapon),
                                             critical && piece >= 2 && piece <= 6);
    if (!result.accepted)
        return;

    const bool playVictimVoice = voice == PedHitVoice::Normal;
    const uint8_t removed = VcsDismemberment::damageMask(
        runtime.extendedAndSaFeatures, runtime.crime.vcs, false, false, ped.serviceVehicleIdentity != 0,
        damageKind, nativeWeapon, piece, critical, result.fatal, runtime.dismembermentAttack,
        runtime.dismembermentRandom, ped.dismemberment);
    VcsDismemberment::record(ped.dismemberment, removed, runtime.elapsed, position, source,
                                   runtime.advancedSaAnimations() && damageKind == 1);
    ped.dismemberment.modelId = int32_t(ped.stats.modelId);
    if (removed)
        ped.dismemberment.infectedBlood = false;
    if (removed && playVictimVoice)
        QueueDismembermentScream(runtime, int(index), position, nativeWeapon, 0, removed);
    ped.armour = result.armour;
    ped.health = result.health;

    const bool meleeImpact =
        damageKind == 16 && result.applied > 0 && IsNativeMeleeWeapon(runtime.weapons, nativeWeapon);
    if (runtime.ragdollEnabled && !runtime.coopGuest && (damageKind == 1 || meleeImpact) &&
        !ped.serviceVehicleIdentity && !ped.water.active &&
        !PlayerReactionHoldsTarget(runtime.playerReaction, eReactionTargetKind::Ambient, int32_t(index),
                                   ped.stats.modelId) &&
        (!runtime.missionEnvironment || !runtime.missionEnvironment->cutscene.playing)) {
        QueueCombatImpact(ped.ragdoll, position, source, heading, hitDirection, piece, result.applied,
                          meleeImpact, result.fatal, shotImpact);
    }
    if (meleeImpact) {
        CancelMelee(ped.melee);
    }
    if ((damageKind == 1 || meleeImpact) && ped.health > 0 && !ped.water.active &&
        !ped.serviceVehicleIdentity &&
        (!runtime.missionEnvironment || !runtime.missionEnvironment->cutscene.playing) &&
        !PlayerReactionHoldsTarget(runtime.playerReaction, eReactionTargetKind::Ambient, int32_t(index),
                                   ped.stats.modelId)) {
        CBulletImpact impact;
        impact.weapon = nativeWeapon;
        impact.heading = heading;
        impact.canKnockDown = !meleeImpact && !ped.ragdoll.impact.pending;
        impact.speed = std::isfinite(horizontalSpeed) && horizontalSpeed >= 0 ? horizontalSpeed
                       : std::isfinite(ped.combatSpeed)                       ? std::max(0.0f, ped.combatSpeed)
                                                                              : 0.0f;
        impact.verticalSpeed = std::isfinite(ped.contact.velocity.z) ? ped.contact.velocity.z : 0.0f;
        if (source)
            impact.sourceDirection = {source->x - position.x, source->y - position.y, 0};
        if (BeginBulletReaction(runtime, ped.bulletReaction, hitDirection, impact)) {
            ped.melee = {};
            ped.ranged = {};
            ped.fireFlash = 0;
            if (ped.bulletReaction.knockdown) {
                ped.contact.clear();
                ped.clearGunThreat();
                ped.combatSpeed = 0;
            }
        }
    }
    if (playerAttack) {
        ped.playerDamaged = true;
        if (ped.fortBaxterSoldier && !protectedPlayer)
            ped.personallyProvoked = true;
    }
    if (playerAttack && ped.health <= 0 && !ped.playerKillCounted) {
        if (runtime.missionEnvironment)
            runtime.missionEnvironment->playerHavoc += 10u;
        ++runtime.modelsKilledByPlayer[int32_t(ped.stats.modelId)];
        CFortBaxterRetailResponse::recordSoldierDeath(
                runtime.fortBaxterKills, runtime.fortBaxterPendingDeaths, int32_t(ped.stats.modelId));
        runtime.statistics["PeopleKilledByPlayer"] += 1;
        recordVcsPedestrianKill(runtime, ped.stats.pedType, damageKind == 1 && headHit);
        ped.playerKillCounted = true;
        runtime.recordCloseExecutionBlood(position, damageKind, headHit, directPlayerSource, false);
        RegisterKillFrenzyDeath(runtime, int32_t(ped.stats.modelId),
                                attackerWeapon ? attackerWeapon->nativeId : nativeWeapon, headHit);
    } else if (!playerAttack && result.fatal && (pedestrianAttack || (damageKind == 8 && source))) {
        ++runtime.statistics["PeopleKilledByOthers"];
    }
    if (playerAttack && !exemptVictim(runtime, ped)) {
        const uint32_t sourceId = (ped.stats.modelId << 8) | uint32_t(index + 1);
        runtime.crime.report(crime, position, runtime.elapsed,
                             ped.isPolice(runtime.crime.vcs), sourceId);
    }
    if (playVictimVoice && !removed &&
        ((ped.health <= 0 || nativeWeapon == NativeFallWeapon(true)))) {
        CSoundEvent reaction(eSound::Damage);
        reaction.position = position;
        reaction.positioned = true;
        reaction.speaker = int(index);
        reaction.weapon = nativeWeapon;
        reaction.nativeSpeech = CharacterDamageSpeech(true, nativeWeapon, ped.health <= 0);
        StampCharacterSoundEvent(runtime, reaction);
        reaction.fatal = ped.health <= 0;
        runtime.soundEvents.push_back(reaction);
        ped.nextVoiceTime = runtime.elapsed + .5f;
    }

    const bool bloodAllowed = bleed && BloodDamageAllowed(runtime.crime.vcs, damageKind, nativeWeapon);
    if (ped.health <= 0)
        ped.corpseBlood.suppressPool = !bloodAllowed;
    if (bloodAllowed && result.applied > result.absorbed) {
        const CVector impact = headHit && ped.headValid ? ped.head
                               : !headHit && ped.torsoValid
                                   ? ped.torso
                                   : CVector{position.x, position.y, position.z + (headHit ? 1.6f : 1.05f)};
        MarkBloodRunover(runtime, position, nativeWeapon, false);
        const CVector playerOrigin =
            runtime.playerMuzzleValid
                ? runtime.playerMuzzle
                : CVector{runtime.playerPosition.x, runtime.playerPosition.y, runtime.playerPosition.z + 1.05f};
        EmitBloodImpact(runtime, impact, result.applied - result.absorbed,
                        source         ? source
                        : playerAttack ? &playerOrigin
                                       : nullptr,
                        headHit);
    }
    {
        const bool gang = AmbientGangIdentity(ped) >= 0 ||
                          (ped.stats.name.compare(0, 9, "STAT_GANG") == 0);
        const bool retaliates = ped.fortBaxterSoldier || !ped.stats.valid || ped.isPolice(runtime.crime.vcs) ||
                                gang || (ped.stats.temper > ped.stats.fear + 15 && ped.stats.fear < 45);
        const bool tolerated = protectedSoldier(runtime, ped.stats.pedType, int32_t(ped.stats.modelId));
        ped.hostile =
            ped.health > 0 && (tolerated ? ped.personallyProvoked
                                         : !protectedPlayer && (ped.hostile || (playerAttack && retaliates)));
        if (ped.health <= 0)
            ped.state = ePedState::Dead;
        else if (ped.hostile) {
            if (meleeImpact) {
                ped.clearFlee();
                ped.clearGunThreat();
                ped.contact.clear();
            }
            ped.state = ePedState::Combat;
        } else if (!tolerated)
            ped.startFlee(source ? *source : runtime.playerPosition, 4, playerAttack && !source);
    }

    if (!wasHostile && ped.hostile)
        ped.weaponCooldown = 0.45f;
    if (ped.health <= 0) {
        ped.hostile = false;
        ped.state = ePedState::Dead;
        ped.clearFlee();
        ped.clearGunThreat();
    }
    if (ped.state == ePedState::Dead) {
        RetireBulletReaction(ped.bulletReaction);
        ped.deathTime = 0;
        ped.death =
            NativeDeathAssociation(runtime.crime.vcs, damageKind, nativeWeapon, piece, hitDirection, critical);
        ped.weaponCooldown = 0;
        ped.reloading = 0;
    }
    if (!ped.hostile)
        ped.timer = 4;
    if (ped.health <= 0 && ped.weapon > 0 && runtime.pickups.size() < 64) {
        runtime.pickups.push_back({position, ped.weapon, std::max(1, ped.ammunition), 0});
        ped.weapon = 0;
    }
}

static void GangWitnessPlayerAttack(CGame& runtime, const std::vector<CTrafficActor>& actors,
                                    size_t attackedIndex) {
    if (runtime.health <= 0 || attackedIndex >= runtime.pedestrians.size() || attackedIndex >= actors.size() ||
        (runtime.missionEnvironment && runtime.missionEnvironment->cutscene.playing))
        return;
    const auto& victim = runtime.pedestrians[attackedIndex];
    if (!victim.stats.valid || victim.zombie.active || victim.scriptHandle >= 0 || victim.fortBaxterSoldier ||
        victim.turfWarActorId || victim.serviceVehicleIdentity)
        return;
    const int attackedGang = AmbientGangIdentity(victim);
    if (attackedGang < 0 || GangPlayerProtected(runtime, victim.stats.pedType))
        return;
    const auto& position = actors[attackedIndex].position;
    for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
        if (index == attackedIndex)
            continue;
        auto& witness = runtime.pedestrians[index];
        if (!AmbientGangAvailable(witness) || witness.isPolice(runtime.crime.vcs) ||
            (witness.fleeActive && !witness.fleeFromPlayer) ||
            PlayerReactionHoldsTarget(runtime.playerReaction, eReactionTargetKind::Ambient, int32_t(index),
                                      witness.stats.modelId) ||
            GangPlayerProtected(runtime, witness.stats.pedType))
            continue;
        const auto& other = actors[index].position;
        const float distance = std::hypot(other.x - position.x, other.y - position.y, other.z - position.z);
        if (!GangRespondsToAttack(AmbientGangIdentity(witness), attackedGang, witness.fortBaxterSoldier,
                                  witness.scriptHandle >= 0, distance))
            continue;
        if (!witness.hostile)
            witness.weaponCooldown = .45f;
        witness.hostile = true;
        witness.personallyProvoked = true;
        witness.clearFlee();
        witness.clearGunThreat();
        LeaveGangPatrol(witness);
        InterruptAmbientRoutine(runtime, index);
        witness.state = ePedState::Combat;
    }
}

void particle(CGame& runtime, eParticleKind kind, CVector position, CVector velocity, float size,
              float lifetime) {
    if (runtime.particles.size() >= 2048)
        return;
    const int32_t nativeType = RetailParticleType(kind);
    if (nativeType >= 0 && runtime.missionEnvironment && runtime.missionEnvironment->createScriptParticles) {
        CScriptWorld::ScriptParticle request;
        request.type = nativeType;
        request.position = {position.x, position.y, position.z};
        request.velocity = {velocity.x / 50.0f, velocity.y / 50.0f, velocity.z / 50.0f};
        // GUNFLASH comes from the native particle.cfg descriptor; do not
        // override its authored size or lifespan with a generic host particle.
        request.size = kind == eParticleKind::MuzzleFlash ? 0.0f : size;
        std::string error;
        const size_t before = runtime.particles.size();
        if (runtime.missionEnvironment->createScriptParticles({request}, error)) {
            if (runtime.particles.size() > before && lifetime > 0 && kind != eParticleKind::MuzzleFlash) {
                auto& created = runtime.particles.back();
                created.remaining = created.lifetime = lifetime;
            }
            return;
        }
    }
    runtime.particles.push_back({position, velocity, kind, lifetime, lifetime, size});
}
void muzzleFlash(CGame& runtime, const CVector& position, int32_t nativeWeapon, eMuzzleOwner owner,
                 int32_t handle = -1, bool riderShot = false) {
    bool valid = owner == eMuzzleOwner::Vehicle || owner == eMuzzleOwner::None;
    uint64_t identity = 0;
    if (owner == eMuzzleOwner::Player)
        valid = runtime.health > 0 && runtime.playerMuzzleValid;
    else if (owner == eMuzzleOwner::AmbientPed && handle >= 0 && size_t(handle) < runtime.pedestrians.size()) {
        const auto& ped = runtime.pedestrians[size_t(handle)];
        valid = ped.health > 0 && ped.weaponMuzzleValid;
        identity = ped.speechIdentity;
    } else if (owner == eMuzzleOwner::MissionPed) {
        const auto found = runtime.missionCombat.find(handle);
        valid = found != runtime.missionCombat.end() && found->second.muzzleValid;
        if (valid && runtime.missionEnvironment) {
            const auto character = runtime.missionEnvironment->missionCharacters.find(handle);
            valid = character != runtime.missionEnvironment->missionCharacters.end() &&
                    character->second.alive && character->second.health > 0 &&
                    !character->second.removeFromWorld;
            if (valid)
                identity = character->second.speechIdentity;
        } else
            valid = false;
    }
    if (!valid)
        return;
    const size_t first = runtime.particles.size();
    particle(runtime, eParticleKind::MuzzleFlash, position, {}, 0.12f, 0.06f);
    for (size_t index = first; index < runtime.particles.size(); ++index) {
        auto& flash = runtime.particles[index];
        if (flash.kind != eParticleKind::MuzzleFlash)
            continue;
        flash.muzzleOwner = owner;
        flash.muzzleHandle = handle;
        flash.muzzleWeapon = nativeWeapon;
        flash.muzzleIdentity = identity;
        flash.riderFire = riderShot;
    }
}

void EmitNativeGunShell(CGame& runtime, const CWeaponDefinition& weapon, const CVector& muzzle,
                        const CVector& target, uint32_t sequence, uint32_t owner) {
    if (!runtime.missionEnvironment || !runtime.missionEnvironment->createScriptParticles ||
        runtime.particles.size() >= 2048)
        return;
    const auto shell = VcsNativeShellEjection(runtime.crime.vcs, weapon.nativeId, weapon.fireType,
                                                    {muzzle.x, muzzle.y, muzzle.z},
                                                    {target.x, target.y, target.z}, sequence, owner);
    if (!shell.emitted)
        return;
    CScriptWorld::ScriptParticle request;
    request.type = 69;
    request.position = shell.position;
    request.velocity = shell.velocity;
    request.size = shell.size;
    std::string error;
    runtime.missionEnvironment->createScriptParticles({request}, error);
}

void weaponTrace(CGame& runtime, const CVector& from, const CVector& to, int32_t weapon, bool player = false) {
    float movement = std::fabs(runtime.movementSpeed);
    if (runtime.occupiedVehicle >= 0 && size_t(runtime.occupiedVehicle) < runtime.vehicles.size()) {
        const auto& vehicle = runtime.vehicles[size_t(runtime.occupiedVehicle)];
        movement = std::hypot(vehicle.speed, vehicle.lateralSpeed, vehicle.verticalSpeed);
    }
    int cameraMode = runtime.manualAimActive ? runtime.manualAimMode : 0;
    if (runtime.missionEnvironment && runtime.missionEnvironment->activeCameraMode)
        cameraMode = runtime.missionEnvironment->activeCameraMode();
    if (!VcsBulletTraceVisibleForShooter(player, cameraMode, movement / 50.0f))
        return;
    AddWeaponTrace(runtime.shotTraces, from, to, weapon, runtime.crime.vcs);
}

bool bulletWaterEffect(CGame& runtime, const CWorld& world, const CVector& start, const CVector& end,
                       float nearest) {
    if (runtime.visibleArea != 0 )
        return false;
    CVector waterImpact;
    if (!WaterSurfaceImpact(world, start, end, nearest, waterImpact))
        return false;
    EmitWaterImpact(runtime.particles, waterImpact, world.paths.vcs);
    return true;
}

// # Use the game's original world-hit sound route (SCM one-shot 12) and native spark descriptor. Character/vehicle hits are handled elsewhere.
void WeaponWorldImpact(CGame& runtime, const CVector& impact) {
    particle(runtime, eParticleKind::Spark, impact, {0.0f, 0.0f, 0.0f}, 0.045f, 0.12f);
    auto* environment = runtime.missionEnvironment;
    if (environment && environment->audioSubsystemEnabled && environment->scriptSounds.size() < 4096u)
        environment->scriptSounds.push_back({12, {impact.x, impact.y, impact.z}});
}
eProjectileKind vcsProjectileKind(int nativeId) {
    switch (nativeId) {
    case 14:
        return eProjectileKind::LandMine;
    case 15:
        return eProjectileKind::SeaMine;
    case 16:
        return eProjectileKind::TearGas;
    case 17:
        return eProjectileKind::Molotov;
    case 18:
        return eProjectileKind::Rocket;
    default:
        return eProjectileKind::Grenade;
    }
}
eProjectileKind projectileKind(const CWeaponDefinition& weapon) {
    std::string name;
    for (unsigned char character : weapon.name)
        if (std::isalnum(character))
            name.push_back(char(std::tolower(character)));
    if (name == "landmine" && weapon.nativeId == 14)
        return eProjectileKind::LandMine;
    if (name == "seamine" && weapon.nativeId == 15)
        return eProjectileKind::SeaMine;
    if (name.find("molotov") != std::string::npos)
        return eProjectileKind::Molotov;
    if (name.find("tear") != std::string::npos || name.find("gas") != std::string::npos)
        return eProjectileKind::TearGas;
    if (name.find("rocket") != std::string::npos || name == "rlaunch" || name == "rpg")
        return eProjectileKind::Rocket;
    return eProjectileKind::Grenade;
}
bool nativeTearGas(const CGame& runtime, const CWeaponProjectile& projectile) {
    return projectile.kind == eProjectileKind::TearGas && projectile.weapon < runtime.weapons.size() &&
           runtime.weapons[projectile.weapon].nativeId == 16;
}
void prepareUnusedProjectile(CGame& runtime, CWeaponProjectile& projectile, float yaw) {
    projectile.yaw = yaw;
    projectile.sequence = runtime.nextProjectileSequence++;
    if (!runtime.nextProjectileSequence)
        runtime.nextProjectileSequence = 1;
    // # Retail 17F664 creates mines without a fuse; 17F0DC gives tear gas20s.
    if (ProjectileIsMine(projectile.kind))
        projectile.remaining = 1;
    else if (nativeTearGas(runtime, projectile))
        projectile.remaining = 20;
    if (projectile.owner < 0 && projectile.weapon < runtime.weapons.size()) {
        UpdateBetaWeaponGrants(runtime);
        for (size_t index = 0; index < runtime.betaWeapons.size(); ++index) {
            const auto& grant = runtime.betaWeapons[index];
            if (grant.enabled && grant.remainingGranted > 0 &&
                grant.nativeWeapon == runtime.weapons[projectile.weapon].nativeId)
                projectile.betaFeature = uint8_t(index + 1);
        }
    }
}
bool mineTouchesActor(const CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& actors,
                      const CVector& player, const CWeaponProjectile& projectile) {
    const auto touchesPed = [&](CVector position, float yaw, int32_t model) {
        const auto matrix = ScriptObjectMatrix(position.x, position.y, position.z, 0, 0, yaw);
        const auto collision = world.collisionModels.find(uint32_t(model));
        if (collision != world.collisionModels.end())
            return MineTouchesBounds(projectile.position, matrix, collision->second.minimum,
                                     collision->second.maximum);
        return MineTouchesBounds(projectile.position, matrix, {-.35f, -.35f, 0}, {.35f, .35f, 1.8f});
    };
    // # Native181958 scans the ped and vehicle pools, including the thrower.
    if (runtime.health > 0 && runtime.occupiedVehicle < 0 &&
        touchesPed(player, 0, int32_t(runtime.playerStats.modelId)))
        return true;
    for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index)
        if (runtime.pedestrians[index].health > 0 &&
            touchesPed(actors[index].position, actors[index].yaw,
                       int32_t(runtime.pedestrians[index].stats.modelId)))
            return true;
    if (runtime.missionEnvironment)
        for (const auto& entry : runtime.missionEnvironment->missionCharacters) {
            const auto& character = entry.second;
            if (character.alive && character.health > 0 && character.vehicle < 0 &&
                touchesPed({character.x, character.y, character.z}, character.heading, character.model))
                return true;
        }
    for (size_t index = 0; index < runtime.vehicles.size(); ++index) {
        const auto& vehicle = runtime.vehicles[index];
        if (!vehicle.collisionEnabled)
            continue;
        std::array<float, 16> matrix{};
        if (index < runtime.vehicleWorldMatrices.size())
            matrix = runtime.vehicleWorldMatrices[index];
        else if (runtime.missionEnvironment && runtime.missionEnvironment->vehicleWorldMatrix &&
                 runtime.missionEnvironment->vehicleWorldMatrix(vehicle.scriptHandle, matrix)) {
        } else if (index < runtime.vehiclePositions.size()) {
            const auto& position = runtime.vehiclePositions[index];
            matrix = ScriptObjectMatrix(position.x, position.y, position.z, 0, 0, 0);
        } else
            continue;
        if (vehicle.nativeDefinition.collision) {
            const auto& collision = *vehicle.nativeDefinition.collision;
            if (MineTouchesBounds(projectile.position, matrix, collision.minimum, collision.maximum))
                return true;
        } else if (MineTouchesBounds(projectile.position, matrix, {-vehicle.halfWidth, -vehicle.halfLength, 0},
                                     {vehicle.halfWidth, vehicle.halfLength, vehicle.bodyHeight}))
            return true;
    }
    return false;
}
void updateWaterCannons(CGame& runtime) {
    auto* environment = runtime.missionEnvironment;
    if (!environment)
        return;
    const uint32_t elapsed = environment->nativeFrameMilliseconds;
    if (elapsed == 0)
        return;
    const float nativeStep = float(elapsed) * .05f;
    for (auto& cannon : runtime.waterCannons)
        AdvanceWaterCannon(cannon, environment->gameMilliseconds, elapsed, nativeStep,
                           [&](const auto& position, float radius) {
                               return SuppressFireWithWater(*environment, position, radius, nativeStep);
                           });
    // # The original firetruck also directs a cannon autonomously in traffic statuses 3 and 4. Mission-reserved fires are not candidates.
    for (size_t index = 0; index < runtime.vehicles.size(); ++index) {
        if (int32_t(index) == runtime.occupiedVehicle)
            continue;
        auto& truck = runtime.vehicles[index];
        if (truck.nativeDefinition.modelId != 194)
            continue;
        int status = truck.parked ? 4 : 3;
        if (truck.scriptHandle >= 0) {
            const auto scripted = environment->missionVehicles.find(truck.scriptHandle);
            if (scripted == environment->missionVehicles.end() || scripted->second.deleted)
                continue;
            status = scripted->second.scriptStatus;
        }
        if (status != 3 && status != 4)
            continue;
        std::array<float, 16> frame{};
        const bool liveFrame = truck.scriptHandle >= 0 && environment->vehicleWorldMatrix &&
                               environment->vehicleWorldMatrix(truck.scriptHandle, frame);
        if (!liveFrame) {
            if (index < runtime.vehicleWorldMatrices.size())
                frame = runtime.vehicleWorldMatrices[index];
            else if (index < runtime.movementCars.size()) {
                const auto& actor = runtime.movementCars[index];
                const auto& definition = truck.nativeDefinition;
                frame = VehicleMatrixProduct(
                    VehicleMeshFrame(
                        definition, {actor.position.x, actor.position.y, actor.position.z}, actor.yaw,
                        definition.previewMinimumZ, truck.suspension, truck.bodyRoll - truck.roadRoll,
                        truck.bodyPitch + truck.roadPitch),
                    definition.previewRoot);
            } else
                continue;
        }
        if (!std::all_of(frame.begin(), frame.end(), [](float value) { return std::isfinite(value); }))
            continue;
        const int32_t target =
            SelectVcsFiretruckTarget(environment->scriptFires, {frame[12], frame[13], frame[14]});
        if (target < 0)
            continue;
        AimVcsFiretruckAtFire(truck.waterCannonYaw, truck.waterCannonPitch, nativeStep, frame,
                              environment->scriptFires.at(target).position, environment->gameMilliseconds);
        if (!VcsFiretruckSprayWindow(environment->gameMilliseconds))
            continue;
        const auto sample = WaterCannonNozzle(frame, truck.waterCannonYaw, truck.waterCannonPitch,
                                              environment->nextNativeRandom());
        EmitWaterCannon(runtime.waterCannons, int32_t(index), truck.scriptHandle, environment->gameMilliseconds,
                        sample);
    }
    const int32_t slot = runtime.occupiedVehicle;
    if (slot < 0 || size_t(slot) >= runtime.vehicles.size() || !VcsPadState(*environment, 14))
        return;
    auto& vehicle = runtime.vehicles[size_t(slot)];
    if (vehicle.nativeDefinition.modelId != 194)
        return;
    int32_t handle = vehicle.scriptHandle;
    if (handle < 0 && environment->acquireOccupiedVehicle)
        handle = environment->acquireOccupiedVehicle();
    std::array<float, 16> frame{};
    const bool liveFrame =
        handle >= 0 && environment->vehicleWorldMatrix && environment->vehicleWorldMatrix(handle, frame);
    if (!liveFrame) {
        if (size_t(slot) >= runtime.vehicleWorldMatrices.size())
            return;
        frame = runtime.vehicleWorldMatrices[size_t(slot)];
    }
    std::array<float, 3> cameraForward{};
    const std::array<float, 3>* cameraAim = nullptr;
    if (environment->activeCameraMode && environment->activeCameraMode() == 18 &&
        environment->activeCameraVectors) {
        std::array<float, 3> eye{}, target{};
        if (environment->activeCameraVectors(eye, target)) {
            for (size_t axis = 0; axis < 3; ++axis)
                cameraForward[axis] = target[axis] - eye[axis];
            const float length = std::hypot(cameraForward[0], cameraForward[1], cameraForward[2]);
            if (std::isfinite(length) && length > 0) {
                for (float& value : cameraForward)
                    value /= length;
                cameraAim = &cameraForward;
            }
        }
    }
    AimWaterCannon(vehicle.waterCannonYaw, vehicle.waterCannonPitch, nativeStep, VcsPadState(*environment, 4),
                   VcsPadState(*environment, 37), frame, cameraAim);
    const auto sample = WaterCannonNozzle(frame, vehicle.waterCannonYaw, vehicle.waterCannonPitch,
                                          environment->nextNativeRandom());
    EmitWaterCannon(runtime.waterCannons, slot, handle, environment->gameMilliseconds, sample);
}

bool vehicleExplosionSourceFrame(const CGame& runtime, size_t slot, const std::vector<CTrafficActor>* cars,
                                 VehicleMatrix& frame) {
    if (slot >= runtime.vehicles.size() || (cars && slot >= cars->size()))
        return false;
    const auto& vehicle = runtime.vehicles[slot];
    const auto* environment = runtime.missionEnvironment;
    if (environment && vehicle.scriptHandle >= 0) {
        const auto scripted = environment->missionVehicles.find(vehicle.scriptHandle);
        if (scripted == environment->missionVehicles.end() || scripted->second.deleted ||
            scripted->second.spawnedSlot != int(slot))
            return false;
        if (environment->vehicleWorldMatrix && environment->vehicleWorldMatrix(vehicle.scriptHandle, frame))
            return std::all_of(frame.begin(), frame.end(), [](float value) { return std::isfinite(value); });
    }
    if (cars) {
        const auto& actor = (*cars)[slot];
        const auto& definition = vehicle.nativeDefinition;
        frame = VehicleMatrixProduct(
            VehicleMeshFrame(definition, {actor.position.x, actor.position.y, actor.position.z},
                                      actor.yaw, definition.previewMinimumZ, vehicle.suspension,
                                      vehicle.bodyRoll - vehicle.roadRoll,
                                      vehicle.bodyPitch + vehicle.roadPitch, actor.water),
            definition.previewRoot);
    } else if (slot < runtime.vehicleWorldMatrices.size())
        frame = runtime.vehicleWorldMatrices[slot];
    else
        return false;
    return std::all_of(frame.begin(), frame.end(), [](float value) { return std::isfinite(value); });
}

CVector vehicleExplosionComponentPoint(const CVehicle& vehicle, const VehicleMatrix& frame,
                                       const std::array<float, 3>& local) {
    const auto& definition = vehicle.nativeDefinition;
    auto componentFrame = frame;
    if (definition.twoWheels())
        componentFrame = VehicleMatrixProduct(
            VehicleRenderFrame(definition, {}, 0, definition.previewMinimumZ, 0, 0, 0, false, &frame,
                                        vehicle.bikeVisualLean),
            definition.previewRoot);
    const auto point = VehicleTransformPoint(componentFrame, local);
    return {point[0], point[1], point[2]};
}

void appendVehicleExplosionJet(CEffect& effect, const CVector& origin, float strength, float size,
                               std::vector<CScriptWorld::ScriptParticle>& requests) {
    const auto randomRange = [&](float lower, float upper) {
        return lower + (upper - lower) * NativeRandomUnit(effect.explosionRandom);
    };
    const CVector step{2 * randomRange(-.4f, .4f), 2 * randomRange(-.4f, .4f), 2 * randomRange(.1f, .3f)};
    auto position = origin;
    const int nodes = int(std::max(1.0f, strength) * 4);
    for (int node = 0; node < nodes; ++node) {
        for (int layer = 0; layer < 3; ++layer) {
            CScriptWorld::ScriptParticle request;
            request.type = 42;
            request.position = {position.x, position.y, position.z};
            const float spread = layer == 0 ? .02f : .04f;
            request.velocity = {randomRange(-spread, spread), randomRange(-spread, spread),
                                layer == 0 ? randomRange(-.02f, 0) : randomRange(0, .07f)};
            request.size = size;
            request.color = {240, 240, 240, 255};
            requests.push_back(request);
        }
        position.x += step.x;
        position.y += step.y;
        position.z += step.z;
    }
}

bool startVehicleExplosionPresentation(CGame& runtime, const std::vector<CTrafficActor>& cars,
                                       const CVector& position, int type, size_t sourceVehicleSlot) {
    auto* environment = runtime.missionEnvironment;
    if (!environment || !environment->createScriptParticles)
        return false;
    if (runtime.effects.size() >= 256 ||
        std::count_if(runtime.effects.begin(), runtime.effects.end(), [](const auto& effect) {
            return effect.vehicleExplosionType >= 3 && effect.vehicleExplosionType <= 5;
        }) >= 48)
        return true;
    CEffect effect;
    effect.kind = eParticleKind::Explosion;
    effect.vehicleExplosionType = type;
    effect.position = position;
    effect.remaining = 4.25f;
    effect.radius = 9;
    effect.owner = INT32_MAX;
    effect.explosionRandom = VcsNativeRandom(runtime.combatRandom);
    VehicleMatrix frame{};
    std::vector<CScriptWorld::ScriptParticle> requests;
    if (vehicleExplosionSourceFrame(runtime, sourceVehicleSlot, &cars, frame)) {
        effect.vehicle = int(sourceVehicleSlot);
        const auto& vehicle = runtime.vehicles[sourceVehicleSlot];
        const auto& definition = vehicle.nativeDefinition;
        if (definition.hasExplosionBurstOrigin) {
            const auto origin = vehicleExplosionComponentPoint(vehicle, frame, definition.explosionBurstOrigin);
            if (origin.x != 0) {
                const uint32_t count = 2 + (VcsNativeRandom(effect.explosionRandom) & 2u);
                for (uint32_t jet = 0; jet < count; ++jet) {
                    const uint32_t sample = VcsNativeRandom(effect.explosionRandom) & 7u;
                    const float strength = 3 + .5f * sample;
                    appendVehicleExplosionJet(effect, origin, strength, .3f,
                                              requests);
                }
            }
        }
    }
    if (!requests.empty()) {
        std::string error;
        environment->createScriptParticles(requests, error);
    }
    runtime.effects.push_back(effect);
    return true;
}

void updateVehicleExplosionPresentation(CGame& runtime, CEffect& effect, const std::vector<CTrafficActor>* cars,
                                        const CVector& player, float dt) {
    if (effect.remaining <= 0)
        return;
    effect.explosionFractionalTicks += double(dt) * 50;
    const uint32_t ticks = uint32_t(std::floor(effect.explosionFractionalTicks + 1.0e-6));
    effect.explosionFractionalTicks = std::max(0.0, effect.explosionFractionalTicks - ticks);
    auto* environment = runtime.missionEnvironment;
    const float dx = effect.position.x - player.x, dy = effect.position.y - player.y;
    const bool visible = dx * dx + dy * dy <= 140.0f * 140.0f;
    VehicleMatrix frame{};
    const bool hasVehicle =
        effect.vehicle >= 0 && vehicleExplosionSourceFrame(runtime, size_t(effect.vehicle), cars, frame);
    if (!hasVehicle)
        effect.vehicle = -1;
    std::vector<CScriptWorld::ScriptParticle> requests;
    for (uint32_t tick = 0; tick < ticks; ++tick) {
        const uint32_t milliseconds = ++effect.explosionTick * 20;
        effect.age = float(milliseconds) * .001f;
        effect.remaining = std::max(0.0f, 4.25f - effect.age);
        if (milliseconds > 4250)
            break;
        if (!visible || !environment || !environment->createScriptParticles)
            continue;
        const auto append = [&](int type, CVector position, CVector velocity, float size) {
            CScriptWorld::ScriptParticle request;
            request.type = type;
            request.position = {position.x, position.y, position.z};
            request.velocity = {velocity.x, velocity.y, velocity.z};
            request.size = size;
            requests.push_back(request);
        };
        if (milliseconds <= 750) {
            if (!hasVehicle)
                continue;
            const auto& vehicle = runtime.vehicles[size_t(effect.vehicle)];
            const auto& definition = vehicle.nativeDefinition;
            if ((VcsNativeRandom(effect.explosionRandom) & 15u) == 0 && definition.hasExplosionJetOrigin)
                appendVehicleExplosionJet(
                    effect, vehicleExplosionComponentPoint(vehicle, frame, definition.explosionJetOrigin), .5f,
                    0, requests);
            if (milliseconds > effect.explosionNextFlashMilliseconds) {
                effect.explosionNextFlashMilliseconds =
                    milliseconds + 125 + (VcsNativeRandom(effect.explosionRandom) & 127u);
                const uint32_t count = 1 + (VcsNativeRandom(effect.explosionRandom) & 1u);
                for (uint32_t flash = 0; flash < count; ++flash)
                    append(40, {frame[12], frame[13], frame[14]}, {}, 3.5f);
            }
        } else if (effect.explosionTick & 1u) {
            if (hasVehicle)
                append(56, {frame[12], frame[13], frame[14]}, {},
                       .5f + .3f * NativeRandomUnit(effect.explosionRandom));
            auto origin = effect.position;
            origin.z += 1;
            append(56, origin, {0, 0, .11f}, .5f + 1.5f * NativeRandomUnit(effect.explosionRandom));
        }
    }
    if (!requests.empty()) {
        std::string error;
        environment->createScriptParticles(requests, error);
    }
}

struct SwimParticleCollision {
    const CWorld& world;
    CNativeSphereRegion region;
    unsigned samples = 0;

    bool blocked(const CVector& from, const CVector& to) const {
        constexpr float margin = .15f;
        const CVector low{std::min(from.x, to.x) - margin, std::min(from.y, to.y) - margin,
                          std::min(from.z, to.z) - margin};
        const CVector high{std::max(from.x, to.x) + margin, std::max(from.y, to.y) + margin,
                           std::max(from.z, to.z) + margin};
        if (region.clearBounds(world, low, high))
            return false;
        if (!region.contains(world, low, high) || !region.scriptObjects.empty())
            return TraceNativeSegment(world, from, to) < 1.f;
        const float dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
        if (std::sqrt(dx * dx + dy * dy + dz * dz) < 1.e-5f)
            return false;
        // # Only a boolean result is needed, so sector tie ordering is immaterial.
        for (const auto& entry : region.instances) {
            if (!entry.overlaps || high.x < entry.minimum.x || low.x > entry.maximum.x ||
                high.y < entry.minimum.y || low.y > entry.maximum.y || high.z < entry.minimum.z ||
                low.z > entry.maximum.z)
                continue;
            const auto& instance = world.instances[entry.index];
            if (world.scriptEnvironment && world.scriptEnvironment->nativeObjectCollisionRemoved(
                                               (uint64_t(instance.poolHeader) << 32) | instance.poolIndex))
                continue;
            const auto model = world.collisionModels.find(instance.modelId);
            if (model != world.collisionModels.end() && world.collisionModelEnabled(model->second) &&
                TraceNativeModelSegment(model->second, instance.matrix, from, to, world.nativePsp) < 1.f)
                return true;
        }
        return false;
    }

    bool advance(CParticle& item, float dt) {
        if (!item.swimmingParticle)
            return false;
        return AdvanceSwimmingParticle(
            item, dt,
            [&](float x, float y, float& surface) {
                if (!NativeWaterHeight(world, x, y, surface))
                    return false;
                // # A single ripple needs no batch. The second sample establishes the neighborhood for the wake and the airborne spray.
                if (++samples == 2)
                    PrepareNativeSphereRegion(region, world, {x - 5.f, y - 5.f, surface - 2.f},
                                              {x + 5.f, y + 5.f, surface + 2.f});
                return !blocked({x, y, surface + .08f}, {x, y, surface - .08f});
            },
            [&](const auto& from, const auto& to) { return blocked(from, to); });
    }
};

void updateNativeParticles(CGame& runtime, const CWorld& world, float seconds) {
    runtime.particles.reserve(2048);
    runtime.particleReferenceTicks += seconds * 30.0f;
    const unsigned steps = unsigned(runtime.particleReferenceTicks + .00001f);
    runtime.particleReferenceTicks = std::max(0.0f, runtime.particleReferenceTicks - float(steps));
    auto* environment = runtime.missionEnvironment;
    const auto random = [&]() {
        return environment ? environment->nextNativeRandom()
                           : VcsNativeRandom(runtime.particleRandomState);
    };
    const auto randomUnit = [&]() { return float(random()) / 2147483648.0f; };
    const auto ground = [&](const CVector& from, float toZ, bool vehicles, float& height) {
        return ParticleVerticalHit(runtime, &world, from, toZ, vehicles, height);
    };
    std::array<float, 3> camera{}, target{};
    const bool cameraKnown =
        environment && environment->activeCameraVectors && environment->activeCameraVectors(camera, target);
    const float wind = std::hypot(runtime.windVelocity.x, runtime.windVelocity.y);
    for (unsigned step = 0; step < steps; ++step) {
        UpdateScriptParticleEmitters(runtime);
        SwimParticleCollision swim{world, {}};
        std::array<std::vector<size_t>, 90> families;
        for (size_t index = 0; index < runtime.particles.size(); ++index) {
            const auto& item = runtime.particles[index];
            if (item.nativePhysics && item.nativeType >= 0 && item.nativeType < 90 && item.remaining > 0)
                families[size_t(item.nativeType)].push_back(index);
        }
        for (size_t type = 0; type < families.size(); ++type) {
            for (auto iterator = families[type].rbegin(); iterator != families[type].rend(); ++iterator) {
                auto& item = runtime.particles[*iterator];
                if (!item.nativePhysics || item.remaining <= 0 || item.nativeType != int(type))
                    continue;
                constexpr float dt = 1.0f / 30.0f;
                item.remaining -= dt;
                if (item.remaining < 0 || item.nativePresentation.alpha == 0) {
                    item.remaining = 0;
                    continue;
                }
                const auto previous = item.position;
                const int16_t rotation = item.nativePresentation.rotation;
                const auto finish = [&]() {
                    AdvanceNativeParticlePresentation(item, dt);
                    AdvanceParticleTexture(item, dt);
                };
                if (AdvanceNativeBeastie(item, rotation, dt, cameraKnown, camera)) {
                    finish();
                    continue;
                }
                if (swim.advance(item, dt)) {
                    finish();
                    continue;
                }
                if (!AdvanceNativeParticleMotion(item, dt, wind, runtime.particleViewportSize, random))
                    continue;
                if (item.nativeVcs && (type == 34 || type == 35 || type == 36 || type == 37 || type == 44 ||
                                       type == 45 || type == 85))
                    random();
                if (item.nativeVcs && (type == 44 || type == 45)) {
                    float level = 0;
                    if (NativeWaterHeight(world, item.position.x, item.position.y, level) &&
                        item.position.z + item.size < level) {
                        item.remaining = 0;
                        continue;
                    }
                }
                const auto impact = CollideNativeParticle(item, previous, ground, random);
                if (impact.childType >= 0) {
                    CScriptWorld::ScriptParticle child;
                    child.type = impact.childType;
                    child.position = {impact.position.x, impact.position.y, impact.position.z};
                    child.velocity = {impact.velocity.x, impact.velocity.y, impact.velocity.z};
                    child.size = impact.size;
                    if (environment && environment->createScriptParticles) {
                        const size_t first = runtime.particles.size();
                        std::string error;
                        environment->createScriptParticles({child}, error);
                        for (size_t index = first; index < runtime.particles.size(); ++index) {
                            const auto& created = runtime.particles[index];
                            if (created.nativePhysics && created.nativeType > int(type) &&
                                created.nativeType < 90)
                                families[size_t(created.nativeType)].push_back(index);
                        }
                    }
                    continue;
                }
                if (impact.blood) {
                    UpdateBloodParticle(runtime, item, world, previous, runtime.visibleArea);
                    continue;
                }
                if (impact.shell) {
                    float x = .5f, y = .5f, z = .5f;
                    if (type == 69 || type == 70) {
                        x = randomUnit();
                        y = randomUnit();
                    }
                    if (type != 72)
                        z = randomUnit();
                    const auto bounce = NativeShellBounce(int(type), x, y, z);
                    CNativeParticleDescriptor descriptor;
                    const bool available = !bounce.remove && runtime.readNativeParticleDescriptor &&
                                           runtime.readNativeParticleDescriptor(bounce.nextType, descriptor);
                    const int16_t rotationStep = item.nativePresentation.rotationStep;
                    ApplyNativeShellBounce(item, previous, 0, bounce, available ? &descriptor : nullptr);
                    if (item.remaining > 0) {
                        item.position = impact.position;
                        item.nativeColor = descriptor.color;
                        item.nativeGroundZ = runtime.particleBumpGroundZ;
                        item.nativeGroundValid = runtime.particleBumpGroundValid;
                        if (type != 71 && rotationStep != 0)
                            item.nativePresentation.rotationStep = rotationStep;
                        RandomizeNativeParticle(item, descriptor, true, descriptor.lifetime, random);
                        families[size_t(item.nativeType)].push_back(*iterator);
                        if (environment && environment->audioSubsystemEnabled &&
                            environment->scriptSounds.size() < 4096) {
                            const uint16_t sound = type == 71 ? 87 : 86;
                            environment->scriptSounds.push_back({sound, {previous.x, previous.y, previous.z}});
                        }
                    }
                    continue;
                }
                if (item.remaining > 0)
                    finish();
            }
        }
    }
}

bool ignitePowerPed(CGame& runtime, bool mission, int32_t target, const CVector& position, bool riderFire,
                    bool direct);

void spreadRiderFire(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& actors,
                     CVector origin) {
    if (runtime.coopGuest || !runtime.penance.enabled)
        return;
    // # A direct hit can light two neighbours and three small ground patches. These secondary fires cannot refresh each other or start another wave.
    origin.z += .15f;
    int remaining = 2;
    const auto ignite = [&](bool mission, int target, const CVector& position) {
        if (separation(origin, position) > 1.65f ||
            TraceNativeSegment(world, origin, chest(position)) < .995f)
            return;
        if (ignitePowerPed(runtime, mission, target, position, true, false))
            --remaining;
    };
    for (size_t i = 0; remaining && i < actors.size() && i < runtime.pedestrians.size(); ++i) {
        const auto& ped = runtime.pedestrians[i];
        if (ped.health > 0 && !ped.water.active && ped.scriptHandle < 0)
            ignite(false, int(i), actors[i].position);
    }
    if (runtime.missionEnvironment)
        for (const auto& entry : runtime.missionEnvironment->missionCharacters) {
            if (!remaining)
                break;
            const auto& ped = entry.second;
            if (entry.first != 0 && ped.alive && ped.health > 0 && ped.vehicle < 0 && !ped.removeFromWorld)
                ignite(true, entry.first, {ped.x, ped.y, ped.z});
        }
    for (int i = 0; i < 3 && runtime.effects.size() < 128; ++i) {
        const float angle = (120.f * i + runtime.playerShotSerial % 120) * radians;
        CVector point{origin.x + std::cos(angle), origin.y + std::sin(angle), origin.z + .25f};
        float ground = 0, water = 0;
        if (!ParticleVerticalHit(runtime, &world, point, origin.z - 1.8f, false, ground))
            continue;
        point.z = ground + .1f;
        if (TraceNativeSegment(world, origin, point) < .995f ||
            (NativeWaterHeight(world, point.x, point.y, water) && point.z <= water + .05f))
            continue;
        CEffect patch;
        patch.position = point;
        patch.kind = eParticleKind::Flame;
        patch.riderFire = true;
        patch.remaining = 1.5f;
        patch.radius = .6f;
        patch.damage = 12.f;
        patch.nativeWeapon = 33;
        runtime.effects.push_back(patch);
    }
}

void updateEffects(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& actors,
                   const CVector& player, float dt, const std::vector<CTrafficActor>* cars) {
    auto* environment = runtime.missionEnvironment;
    runtime.effects.erase(
        std::remove_if(runtime.effects.begin(), runtime.effects.end(),
                       [&](const auto& effect) {
                           if (effect.scriptFireHandle < 0)
                               return false;
                           if (!environment)
                               return true;
                           const auto fire = environment->scriptFires.find(effect.scriptFireHandle);
                           return fire == environment->scriptFires.end() || !fire->second.active;
                       }),
        runtime.effects.end());
    if (environment)
        for (auto& entry : environment->scriptFires) {
            auto& fire = entry.second;
            if (!fire.scriptOwned && int32_t(environment->gameMilliseconds - fire.endsAt) >= 0)
                fire.active = false;
            if (fire.suppressionPending) {
                particle(runtime, eParticleKind::Steam, {fire.position[0], fire.position[1], fire.position[2]},
                         {0, 0, .15f}, .8f, 1.0f);
                fire.suppressionPending = false;
            }
            if (!fire.active)
                continue;
            const int32_t playerHandle = 0;
            if (fire.attachedKind == 1) {
                if (fire.attachedHandle == playerHandle) {
                    if (runtime.health <= 0) {
                        fire.active = false;
                        continue;
                    }
                    fire.position = {player.x, player.y, player.z};
                } else {
                    const auto ped = environment->missionCharacters.find(fire.attachedHandle);
                    if (ped == environment->missionCharacters.end() || !ped->second.alive ||
                        ped->second.health <= 0) {
                        fire.active = false;
                        continue;
                    }
                    fire.position = {ped->second.x, ped->second.y, ped->second.z};
                }
            } else if (fire.attachedKind == 2) {
                const auto car = environment->missionVehicles.find(fire.attachedHandle);
                if (car == environment->missionVehicles.end() || car->second.deleted ||
                    car->second.extinguishFireRequested || car->second.extinguishRequested) {
                    fire.active = false;
                    continue;
                }
                fire.position = {car->second.x, car->second.y, car->second.z};
            }
            auto found = std::find_if(runtime.effects.begin(), runtime.effects.end(), [&](const auto& effect) {
                return effect.scriptFireHandle == entry.first;
            });
            if (found == runtime.effects.end()) {
                if (runtime.effects.size() >= 256)
                    break;
                CEffect effect;
                effect.kind = eParticleKind::Flame;
                effect.permanent = true;
                effect.remaining = 1;
                effect.radius = .32f;
                effect.damage = 60;
                effect.scriptFireHandle = entry.first;
                effect.owner = INT32_MAX;
                runtime.effects.push_back(effect);
                found = runtime.effects.end() - 1;
            }
            found->position = {fire.position[0], fire.position[1], fire.position[2]};
            found->radius = .4f * fire.scale * std::max(0.0f, fire.strength);
            found->owner = fire.source.kind == CScriptWorld::DamageSourceKind::Character
                               ? fire.source.handle == (0)
                                     ? -1
                                     : int(runtime.pedestrians.size()) + fire.source.handle
                               : INT32_MAX;
        }
    updateWaterCannons(runtime);
    runtime.playerCoughTime = std::max(0.0f, runtime.playerCoughTime - dt);
    for (auto& ped : runtime.pedestrians)
        ped.coughTime = std::max(0.0f, ped.coughTime - dt);
    UpdateCorpseBlood(runtime, world, actors, player, dt);
    std::array<float, 3> particleCamera{}, particleCameraTarget{};
    const bool particleCameraKnown = environment && environment->activeCameraVectors &&
                                     environment->activeCameraVectors(particleCamera, particleCameraTarget);
    SwimParticleCollision swim{world, {}};
    for (auto& item : runtime.particles) {
        if (item.nativePhysics)
            continue;
        item.remaining -= dt;
        const int16_t nativeRotation = item.nativePresentation.rotation;
        AdvanceNativeParticlePresentation(item, dt);
        if (dt > 0)
            AdvanceParticleTexture(item, dt);
        const auto previous = item.position;
        if (AdvanceNativeBeastie(item, nativeRotation, dt, particleCameraKnown, particleCamera))
            continue;
        if (swim.advance(item, dt))
            continue;
        if (item.kind == eParticleKind::Dollar) {
            if (!environment || !environment->dollarParticleEnabled) {
                item.remaining = 0;
                continue;
            }
            // # Dollar manager32FD70 updates once per frame: velocity/1.4, downward0.03, then displacement. Grounded notes remain until TTL.
            if (item.nativeType != -2) {
                item.velocity.x *= .714285731f;
                item.velocity.y *= .714285731f;
                item.velocity.z = item.velocity.z * .714285731f - .03f;
                item.position.x += item.velocity.x;
                item.position.y += item.velocity.y;
                item.position.z += item.velocity.z;
                const float hit = TraceNativeSegment(world, previous, item.position);
                if (hit < 1) {
                    item.position = {previous.x + (item.position.x - previous.x) * hit,
                                     previous.y + (item.position.y - previous.y) * hit,
                                     previous.z + (item.position.z - previous.z) * hit + .01f};
                    item.velocity = {};
                    item.nativeType = -2;
                }
            }
            continue;
        }
        if (item.kind == eParticleKind::BloodPool) {
            VcsUpdateBloodPool(item, dt);
            continue;
        }
        if (item.kind == eParticleKind::Smoke || item.kind == eParticleKind::Exhaust ||
            item.kind == eParticleKind::EngineSmoke || item.kind == eParticleKind::Gas ||
            item.kind == eParticleKind::Steam || item.kind == eParticleKind::Flame) {
            const float drag = std::min(1.0f, dt * 0.8f);
            item.velocity.x += (runtime.windVelocity.x - item.velocity.x) * drag;
            item.velocity.y += (runtime.windVelocity.y - item.velocity.y) * drag;
        }
        item.position.x += item.velocity.x * dt;
        item.position.y += item.velocity.y * dt;
        item.position.z += item.velocity.z * dt;
        if (item.kind == eParticleKind::Spark || item.kind == eParticleKind::Water ||
            item.kind == eParticleKind::Debris || item.kind == eParticleKind::WheelDirt ||
            item.kind == eParticleKind::Leaves || item.kind == eParticleKind::Blood)
            item.velocity.z -= runtime.gravity * dt;
        else
            item.velocity.z += 0.2f * dt;
        if (item.kind == eParticleKind::Blood)
            UpdateBloodParticle(runtime, item, world, previous, runtime.visibleArea);
    }
    updateNativeParticles(runtime, world, dt);
    runtime.particles.erase(std::remove_if(runtime.particles.begin(), runtime.particles.end(),
                                           [](const auto& item) { return item.remaining <= 0; }),
                            runtime.particles.end());
    std::vector<CVector> riderSpread;
    for (size_t effectIndex = 0; effectIndex < runtime.effects.size() + runtime.worldEffects.size();
         ++effectIndex) {
        auto& effect = effectIndex < runtime.effects.size()
                           ? runtime.effects[effectIndex]
                           : runtime.worldEffects[effectIndex - runtime.effects.size()];
        if (effect.powerTargetKind != ePowerFireTarget::None) {
            if (runtime.coopGuest) {
                effect.remaining = 0;
                continue;
            }
            bool attached = false;
            if (effect.powerTargetKind == ePowerFireTarget::AmbientPed && effect.powerTarget >= 0 &&
                size_t(effect.powerTarget) < runtime.pedestrians.size() &&
                size_t(effect.powerTarget) < actors.size()) {
                const auto& ped = runtime.pedestrians[size_t(effect.powerTarget)];
                attached = ped.scriptHandle < 0 && ped.health > 0 && !ped.bloodBurst &&
                           effect.powerIdentity != 0 && ped.speechIdentity == effect.powerIdentity;
                if (attached)
                    effect.position = actors[size_t(effect.powerTarget)].position;
            } else if (effect.powerTargetKind == ePowerFireTarget::MissionPed && environment) {
                const auto found = environment->missionCharacters.find(effect.powerTarget);
                if (found != environment->missionCharacters.end()) {
                    const auto& character = found->second;
                    attached = character.alive && character.health > 0 && !character.removeFromWorld &&
                               effect.powerIdentity != 0 && character.speechIdentity == effect.powerIdentity;
                    if (attached)
                        effect.position = {character.x, character.y, character.z};
                }
            }
            if (!attached || !std::isfinite(effect.position.x) || !std::isfinite(effect.position.y) ||
                !std::isfinite(effect.position.z)) {
                effect.remaining = 0;
                continue;
            }
            effect.position.z += .35f;
        }
        if (effect.kind == eParticleKind::Explosion && effect.vehicleExplosionType >= 3 &&
            effect.vehicleExplosionType <= 5) {
            updateVehicleExplosionPresentation(runtime, effect, cars, player, dt);
            continue;
        }
        if (effect.scriptFireHandle >= 0 && environment) {
            const auto fire = environment->scriptFires.find(effect.scriptFireHandle);
            if (fire == environment->scriptFires.end() || !fire->second.active) {
                effect.remaining = 0;
                continue;
            }
        }
        if (effect.vehicle >= 0) {
            const size_t slot = size_t(effect.vehicle);
            if (slot >= runtime.vehicles.size() || !runtime.vehicles[slot].burning ||
                !runtime.vehicles[slot].canBeDamaged) {
                effect.remaining = 0;
                continue;
            }
            if (slot < runtime.vehiclePositions.size() &&
                (runtime.vehicles[slot].wrecked || effect.scriptFireHandle >= 0)) {
                effect.position = runtime.vehiclePositions[slot];
                effect.position.z += 0.4f;
            }
        }
        if (effect.sourceProjectile) {
            const auto source = std::find_if(
                runtime.projectiles.begin(), runtime.projectiles.end(),
                [&](const auto& projectile) { return projectile.sequence == effect.sourceProjectile; });
            if (source == runtime.projectiles.end()) {
                effect.remaining = 0;
                continue;
            }
            effect.position = source->position;
            effect.position.z += .08f;
            effect.remaining = source->remaining;
        }
        if (!effect.permanent) {
            effect.remaining -= dt;
            if (effect.remaining <= 0) {
                FinishVehicleFireEffect(runtime, effect);
                continue;
            }
        }
        effect.age += dt;
        const bool nativeGas = effect.kind == eParticleKind::Gas && effect.nativeWeapon == 16;
        const bool vehicleFire = effect.kind == eParticleKind::Flame && effect.vehicle >= 0 &&
                                 size_t(effect.vehicle) < runtime.vehicles.size();
        const bool engineFire =
            vehicleFire && effect.scriptFireHandle < 0 && !runtime.vehicles[size_t(effect.vehicle)].wrecked;
        const float dx = effect.position.x - player.x, dy = effect.position.y - player.y;
        const bool nearPlayer = dx * dx + dy * dy <= 140.0f * 140.0f;
        if (!nearPlayer && effect.scriptFireHandle < 0)
            continue;
        float water = 0;
        if (effect.kind == eParticleKind::Flame && 
            NativeWaterHeight(world, effect.position.x, effect.position.y, water) &&
            effect.position.z < water + 0.05f) {
            if (effect.scriptFireHandle >= 0 && environment) {
                environment->scriptFires[effect.scriptFireHandle].active = false;
                effect.remaining = 0;
                effect.permanent = false;
            } else if (!effect.permanent) {
                effect.remaining = 0;
                FinishVehicleFireEffect(runtime, effect);
            }
            continue;
        }
        if (effect.riderSpreadPending && effect.age >= .25f) {
            riderSpread.push_back(effect.position);
            effect.riderSpreadPending = false;
        }
        if (engineFire)
            effect.emission = 0;
        else if (nearPlayer)
            effect.emission += dt * (nativeGas ? 150.0f : effect.kind == eParticleKind::Flame ? 32.0f : 18.0f);
        const int count = nearPlayer && !engineFire ? std::min(nativeGas ? 15 : 8, int(effect.emission)) : 0;
        effect.emission -= count;
        const float extent = nativeGas                           ? effect.radius
                             : effect.kind == eParticleKind::Gas ? std::min(effect.radius, effect.age * 0.65f)
                                                                 : effect.radius;
        for (int index = 0; index < count; ++index) {
            const float angle = randomUnit(runtime) * 6.28318530718f;
            const float distance = std::sqrt(randomUnit(runtime)) * extent;
            auto position = effect.position;
            if (!nativeGas) {
                position.x += std::cos(angle) * distance;
                position.y += std::sin(angle) * distance;
            }
            const float size = effect.kind == eParticleKind::Flame ? 0.2f + randomUnit(runtime) * 0.25f
                               : effect.kind == eParticleKind::Gas ? 0.5f + randomUnit(runtime) * 0.5f
                                                                   : 0.25f + randomUnit(runtime) * 0.25f;
            auto velocity = effect.direction;
            velocity.x += (randomUnit(runtime) - 0.5f) * 0.35f;
            velocity.y += (randomUnit(runtime) - 0.5f) * 0.35f;
            velocity.z += effect.kind == eParticleKind::Flame ? 0.8f : 0.35f;
            const size_t firstParticle = runtime.particles.size();
            bool nativeCreated = false;
            if ((nativeGas || vehicleFire) && environment && environment->createScriptParticles) {
                CScriptWorld::ScriptParticle request;
                request.type = nativeGas ? 23 : 27;
                request.position = {position.x, position.y, position.z};
                request.velocity = {velocity.x / 50, velocity.y / 50, velocity.z / 50};
                if (vehicleFire)
                    request.size = size;
                std::string error;
                nativeCreated = environment->createScriptParticles({request}, error);
            }
            if (!nativeCreated)
                particle(runtime, effect.kind, position, velocity, size,
                         effect.kind == eParticleKind::Flame ? 0.65f : 2.4f);
            for (size_t emitted = firstParticle; emitted < runtime.particles.size(); ++emitted) {
                auto& created = runtime.particles[emitted];
                created.betaFeature = effect.betaFeature;
                created.riderFire = effect.riderFire;
                if (effect.kind == eParticleKind::Flame) {
                    created.fireVortex = std::clamp((effect.radius - .5f) * .5f, 0.0f, 1.0f);
                    if (vehicleFire && cars && size_t(effect.vehicle) < cars->size()) {
                        const auto& vehicle = runtime.vehicles[size_t(effect.vehicle)];
                        const float heading = (*cars)[size_t(effect.vehicle)].yaw * .017453292519943295f;
                        const float cosine = std::cos(heading), sine = std::sin(heading);
                        created.fireSourceVelocity = {cosine * vehicle.speed - sine * vehicle.lateralSpeed,
                                                      sine * vehicle.speed + cosine * vehicle.lateralSpeed,
                                                      vehicle.verticalSpeed};
                        created.fireVortex = std::max(created.fireVortex, .35f);
                    }
                }
            }
            if (effect.kind == eParticleKind::Flame && index % 3 == 0) {
                if (vehicleFire && environment && environment->createScriptParticles) {
                    CScriptWorld::ScriptParticle request;
                    request.type = 57;
                    request.position = {position.x, position.y, position.z};
                    std::string error;
                    environment->createScriptParticles({request}, error);
                } else
                    particle(runtime, eParticleKind::Smoke, position, {0.1f, 0.1f, 1}, 0.3f, 2);
            }
        }
        if (effect.damage <= 0 || effect.remaining <= 0)
            continue;
        effect.damageClock += dt;
        if (!nativeGas && effect.damageClock < 0.25f)
            continue;
        const uint32_t now = environment ? environment->gameMilliseconds : uint32_t(effect.age * 1000);
        const float elapsed = nativeGas ? TearGasExposure(now, effect.damageClock) : effect.damageClock;
        effect.damageClock = 0;
        if (elapsed <= 0)
            continue;
        const float damageRadius = extent;
        const auto exposed = [&](CVector position) {
            if (nativeGas)
                return std::abs(position.x - effect.position.x) < 6 &&
                       std::abs(position.y - effect.position.y) < 6 &&
                       std::abs(position.z - effect.position.z) < 5;
            return separation(position, effect.position) <= damageRadius &&
                   TraceNativeSegment(
                       world, {effect.position.x, effect.position.y, effect.position.z + 0.25f},
                       chest(position)) >= 0.995f;
        };
        CScriptWorld::DamageSource source;
        if (effect.vehicleFireSource.captured)
            source = ResolveVehicleFireSource(runtime, effect.vehicleFireSource);
        else if (environment && effect.scriptFireHandle >= 0) {
            const auto fire = environment->scriptFires.find(effect.scriptFireHandle);
            if (fire != environment->scriptFires.end())
                source = fire->second.source;
        } else if (effect.owner < 0)
            source = {CScriptWorld::DamageSourceKind::Character, 0};
        else if (environment && size_t(effect.owner) >= runtime.pedestrians.size() &&
                 environment->missionCharacters.count(effect.owner - int(runtime.pedestrians.size())))
            source = {CScriptWorld::DamageSourceKind::Character,
                      effect.owner - int(runtime.pedestrians.size())};
        const bool playerAttack = source.kind == CScriptWorld::DamageSourceKind::Character &&
                                  source.handle == (0);
        for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
            auto& ped = runtime.pedestrians[index];
            if (ped.health <= 0 || !exposed(actors[index].position))
                continue;
            hurtPed(runtime, index, effect.damage * elapsed, actors[index].position, playerAttack, false,
                    eCrime::Burning, nullptr, &effect.position, true, false, effect.nativeWeapon, 0, 0,
                    effect.kind == eParticleKind::Gas ? 0 : 2);
            if (effect.kind == eParticleKind::Gas)
                ped.coughTime = 0.6f;
            else if (ped.health > 0) {
                ped.hostile = false;
                ped.startFlee(effect.position, 2);
            }
        }
        if (environment && (effect.kind == eParticleKind::Flame || effect.kind == eParticleKind::Gas))
            for (const auto& entry : environment->missionCharacters) {
                const auto& character = entry.second;
                if (character.vehicle >= 0 && !character.attached &&
                    (effect.kind == eParticleKind::Gas))
                    continue;
                if (character.alive && character.health > 0 &&
                    exposed({character.x, character.y, character.z})) {
                    const float previousHealth = character.health;
                    hurtMissionCharacter(runtime, entry.first, effect.damage * elapsed, playerAttack,
                                         effect.kind == eParticleKind::Gas ? 0 : 2, effect.nativeWeapon,
                                         source);
                    if (effect.kind == eParticleKind::Gas && character.health < previousHealth)
                        runtime.missionCombat[entry.first].coughTime = .6f;
                }
            }
        if ((runtime.health > 0 && exposed(player)) &&
            (effect.kind != eParticleKind::Gas || runtime.occupiedVehicle < 0)) {
            if (effect.kind == eParticleKind::Gas) {
                runtime.inflictDamage(effect.damage * elapsed, 0, effect.nativeWeapon, false, 0, 0,
                                      playerAttack);
                runtime.playerCoughTime = 0.6f;
                if (environment) {
                    environment->playerLastWeaponDamage = effect.nativeWeapon;
                    environment->playerDamageSource = source;
                }
            } else {
                runtime.inflictDamage(effect.damage * elapsed, 2, effect.nativeWeapon, false, 0, 0,
                                      playerAttack);
                if (environment) {
                    environment->playerLastWeaponDamage = effect.nativeWeapon;
                    environment->playerDamageSource = source;
                }
            }
        }
    }
    runtime.effects.erase(
        std::remove_if(runtime.effects.begin(), runtime.effects.end(),
                       [](const auto& effect) { return !effect.permanent && effect.remaining <= 0; }),
        runtime.effects.end());
    // # Append after iteration so growth of the effect vector cannot invalidate its active reference.
    for (const auto& position : riderSpread)
        spreadRiderFire(runtime, world, actors, position);
    if (environment) {
        for (auto fire = environment->scriptFires.begin(); fire != environment->scriptFires.end();) {
            if (!fire->second.active && !fire->second.scriptOwned)
                fire = environment->scriptFires.erase(fire);
            else
                ++fire;
        }
    }
}

void explode(CGame& runtime, const std::vector<CTrafficActor>& actors, const CWorld& world,
             const CVector& player, const CWeaponProjectile& projectile) {
    const int type = projectile.kind == eProjectileKind::Rocket    ? 2
                     : projectile.kind == eProjectileKind::Molotov ? 1
                     : ProjectileIsMine(projectile.kind)           ? 8
                                                                   : 0;
    CScriptWorld::DamageSource source;
    if (runtime.missionEnvironment && projectile.scriptSlot >= 0 &&
        size_t(projectile.scriptSlot) < runtime.missionEnvironment->scriptProjectiles.size())
        source = VcsProjectileExplosionSource(
            *runtime.missionEnvironment,
            runtime.missionEnvironment->scriptProjectiles[size_t(projectile.scriptSlot)]);
    else if (projectile.owner < 0)
        source = {CScriptWorld::DamageSourceKind::Character, 0};
    else if (runtime.missionEnvironment && size_t(projectile.owner) >= runtime.pedestrians.size()) {
        const int32_t handle = projectile.owner - int(runtime.pedestrians.size());
        if (runtime.missionEnvironment->missionCharacters.count(handle))
            source = {CScriptWorld::DamageSourceKind::Character, handle};
    }
    if (runtime.missionEnvironment && runtime.missionEnvironment->createScriptExplosion) {
        std::string error;
        const size_t firstParticle = runtime.particles.size();
        AddScriptExplosion(*runtime.missionEnvironment, type,
                           {projectile.position.x, projectile.position.y, projectile.position.z}, error,
                           source);
        for (size_t index = firstParticle; index < runtime.particles.size(); ++index)
            runtime.particles[index].betaFeature = projectile.betaFeature;
        return;
    }
    const float radius = std::max(0.5f, projectile.radius);
    const int32_t nativeWeapon =
        projectile.weapon < runtime.weapons.size() ? runtime.weapons[projectile.weapon].nativeId : -1;
    if (runtime.missionEnvironment)
        for (const auto& entry : runtime.missionEnvironment->missionCharacters) {
            const auto& character = entry.second;
            const auto target = chest({character.x, character.y, character.z});
            const float distance = separation(projectile.position, target);
            if (character.visible && distance < radius &&
                TraceNativeSegment(world, projectile.position, target) >= 0.99f)
                hurtMissionCharacter(runtime, entry.first, projectile.damage * (1 - distance / radius),
                                     projectile.owner < 0, 4, nativeWeapon);
        }
    for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
        const float distance = separation(projectile.position, chest(actors[index].position));
        if (distance < radius &&
            TraceNativeSegment(world, projectile.position, chest(actors[index].position)) >= 0.99f)
            hurtPed(runtime, index, projectile.damage * (1 - distance / radius), actors[index].position,
                    projectile.owner < 0, true, eCrime::Assault, nullptr, &projectile.position, true, false,
                    nativeWeapon, 0, 0, 4);
    }
    const float distance = separation(projectile.position, chest(player));
    if (distance < radius && TraceNativeSegment(world, projectile.position, chest(player)) >= 0.99f) {
        runtime.inflictDamage(projectile.damage * (1 - distance / radius), 4, nativeWeapon, true, 0, 0,
                              projectile.owner < 0);
    }
    CExplosionProfile profile;
    ExplosionProfile(type, profile);
    const int32_t vehicleBlastWeapon =
        profile.weapon;
    for (size_t index = 0; index < runtime.vehiclePositions.size() && index < runtime.vehicles.size();
         ++index) {
        const float distance = separation(projectile.position, chest(runtime.vehiclePositions[index]));
        if (distance >= radius || !visible(world, projectile.position, runtime.vehiclePositions[index]))
            continue;
        auto& vehicle = runtime.vehicles[index];
        if (projectile.owner < 0 && runtime.coopConnected && !runtime.coopFriendlyFire &&
            vehicle.coopControlled)
            continue;
        revcsDamageVehicle(runtime, index, projectile.damage * 5.0f * (1 - distance / radius), 4,
                                       vehicleBlastWeapon, source);
        if (acceptsVehicleBlastImpulse(runtime, vehicle))
            applyVehicleBlastImpulse(vehicle, -vehicle.speed * .5f, 0, 3 * (1 - distance / radius));
    }
    if (runtime.missionEnvironment) {
        ExplodeScriptObjects(*runtime.missionEnvironment, projectile.position, radius,
                             projectile.kind == eProjectileKind::Rocket ? 10 : 9);
    }
    const size_t firstParticle = runtime.particles.size();
    for (int index = 0; index < 28; ++index) {
        const float angle = randomUnit(runtime) * 6.28318530718f;
        const float speed = 1 + randomUnit(runtime) * 5;
        particle(runtime, index < 12 ? eParticleKind::Explosion : eParticleKind::Smoke, projectile.position,
                 {std::cos(angle) * speed, std::sin(angle) * speed, 1 + randomUnit(runtime) * 3},
                 index < 12 ? 0.5f : 0.35f, index < 12 ? 0.35f : 2.5f);
    }
    for (size_t index = firstParticle; index < runtime.particles.size(); ++index)
        runtime.particles[index].betaFeature = projectile.betaFeature;
    sound(runtime, eSound::Explosion, projectile.position);
}
void refreshRandomStreetWeapons(CGame& runtime, const CWorld& world, const CVector& player) {
    if (!runtime.randomStreetWeapons) {
        runtime.pickups.erase(std::remove_if(runtime.pickups.begin(), runtime.pickups.end(),
                                             [](const auto& pickup) { return pickup.randomlyGenerated; }),
                              runtime.pickups.end());
        return;
    }
    if (runtime.elapsed < runtime.nextPickupRefresh || runtime.weapons.size() < 2 || world.paths.nodes.empty())
        return;
    runtime.nextPickupRefresh = runtime.elapsed + 2;
    size_t count = std::count_if(runtime.pickups.begin(), runtime.pickups.end(),
                                 [](const auto& pickup) { return pickup.randomlyGenerated; });
    const size_t start = size_t(randomUnit(runtime) * world.paths.nodes.size());
    for (size_t offset = 0; offset < world.paths.nodes.size() && count < 12 && runtime.pickups.size() < 64;
         ++offset) {
        const auto& node = world.paths.nodes[(start + offset) % world.paths.nodes.size()];
        const float distance = separation(node.position, player);
        if (node.vehicle || node.disabled || node.links.empty() || distance < 12 || distance > 130)
            continue;
        if (std::any_of(runtime.pickups.begin(), runtime.pickups.end(),
                        [&](const auto& pickup) { return separation(pickup.position, node.position) < 22; }))
            continue;
        auto position = node.position;
        const float hit = TraceNativeSegment(world, {position.x, position.y, position.z + 1},
                                                      {position.x, position.y, position.z - 3});
        if (hit >= 1)
            continue;
        position.z += 1 - hit * 4;
        float water = 0;
        if (NativeWaterHeight(world, position.x, position.y, water) && position.z < water + 0.15f)
            continue;
        const size_t weapon = 1 + size_t(randomUnit(runtime) * (runtime.weapons.size() - 1));
        runtime.pickups.push_back(
            {position, weapon, std::max(1, runtime.weapons[weapon].clipSize * 3), 0, true});
        ++count;
    }
}
struct WeaponSegmentResult {
    CVector impact{};
    bool hit = false;
    bool hitPedestrian = false;
    bool exemptFromCrime = false;
    bool hitStatic = false;
    bool hitBuilding = false;
};

void queueVcsBulletPass(CGame& runtime, const CWorld& world, const CVector& start, const CVector& end,
                        bool playerShooter) {
    if (!runtime.missionEnvironment)
        return;
    auto& environment = *runtime.missionEnvironment;
    if (!environment.audioSubsystemEnabled || !environment.activeBulletCameraFrame ||
        environment.scriptSounds.size() >= 4096)
        return;
    const auto velocity = runtime.pedestrianContactPlayerVelocity;
    const float speed = std::hypot(velocity.x, velocity.y, velocity.z);
    const int mode = environment.activeCameraMode ? environment.activeCameraMode() : -1;
    if (!VcsBulletTraceAllowed(playerShooter, mode, speed))
        return;
    CVcsBulletCameraFrame camera;
    CVcsBulletPass pass;
    if (!environment.activeBulletCameraFrame(camera) ||
        !VcsBulletPass(camera, {start.x, start.y, start.z}, {end.x, end.y, end.z}, pass))
        return;
    CScriptWorld::ScriptSound event;
    event.id = pass.event;
    event.frontend = true;
    event.frontendParameter = float(pass.volume);
    environment.scriptSounds.push_back(event);
}

void riderIncendiaryImpact(CGame& runtime, const CVector& impact, bool scenery) {
    const size_t first = runtime.particles.size();
    particle(runtime, eParticleKind::Flame, impact, {0, 0, .75f}, .32f, .38f);
    for (int i = 0; i < 8; ++i) {
        const float angle = (45.0f * i + runtime.playerShotSerial % 45) * radians;
        const float speed = 1.5f + .6f * (i % 3);
        particle(runtime, eParticleKind::Spark, impact,
                 {std::cos(angle) * speed, std::sin(angle) * speed, .8f + .4f * (i % 4)}, .05f, .24f);
    }
    for (size_t index = first; index < runtime.particles.size(); ++index)
        runtime.particles[index].riderFire = true;
    if (!scenery || runtime.effects.size() >= 128)
        return;
    CEffect fire;
    fire.kind = eParticleKind::Flame;
    fire.position = impact;
    fire.riderFire = true;
    fire.riderSpreadPending = true;
    fire.remaining = 2.0f;
    fire.radius = .75f;
    fire.damage = 12.0f;
    fire.nativeWeapon = 33;
    fire.owner = -1;
    runtime.effects.push_back(fire);
}

WeaponSegmentResult applyWeaponSegment(CGame& runtime, const CWorld& world, std::vector<CTrafficActor>& actors,
                                       const CVector& player, const CVector& origin, const CVector& start,
                                       const CVector& end, const CWeaponDefinition& weapon, int owner,
                                       CVcsSniperBullet* bullet = nullptr,
                                       const CVector* visualOrigin = nullptr, bool anonymousShooter = false,
                                       int firingVehicle = -1, bool riderShot = false) {
    const bool melee = weapon.fireType == 0;
    const bool bulletTrace = WeaponUsesBulletTrace(weapon);
    const bool creditPlayer =
        bullet ? bullet->sourceKind == eVcsBulletSource::Player : owner < 0 && !anonymousShooter;
    const int32_t sourceMissionCharacter =
        bullet && bullet->sourceKind == eVcsBulletSource::MissionCharacter ? bullet->sourceHandle : -1;
    float damage = bullet ? bullet->damage : weapon.damage;
    if (melee && !bullet && (creditPlayer || (owner >= 0 && size_t(owner) < runtime.pedestrians.size()))) {
        const auto& attack = creditPlayer ? runtime.playerMelee : runtime.pedestrians[size_t(owner)].melee;
        damage = MeleeDamage(weapon, attack);
        if (!creditPlayer &&
            runtime.pedestrians[size_t(owner)].stats.valid)
            damage *= runtime.pedestrians[size_t(owner)].stats.attackStrength;
    }
    // # Visible script objects are tested separately below. Keep invisible collidable objects in the first trace so they still block shots.
    const bool sharedScriptObjects =
        runtime.missionEnvironment && world.scriptEnvironment == runtime.missionEnvironment;
    uint32_t hitInstance = UINT32_MAX;
    const float scenery = TraceWeaponScenery(world, start, end, melee, bullet != nullptr, sharedScriptObjects,
                                             hitInstance, nullptr);
    float nearest = scenery;

    int hit = -1;
    bool ambientHeadHit = false;
    uint8_t ambientPiece = 0;
    const float meleeReach = melee ? std::hypot(end.x - start.x, end.y - start.y, end.z - start.z) : 0.f;
    const auto sphere = [&](CVector center, float radius) {
        const float dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z;
        if (melee && !MeleeForwardContact(center.x - start.x, center.y - start.y, center.z - start.z,
                                          std::atan2(dy, dx) / radians, meleeReach + radius))
            return 2.0f;
        const float ox = start.x - center.x, oy = start.y - center.y, oz = start.z - center.z;
        const float a = dx * dx + dy * dy + dz * dz, b = ox * dx + oy * dy + oz * dz,
                    c = ox * ox + oy * oy + oz * oz - radius * radius;
        if (c <= 0)
            return 0.0f;
        const float discriminant = b * b - a * c;
        if (discriminant < 0 || a < 1e-6f)
            return 2.0f;
        return (-b - std::sqrt(discriminant)) / a;
    };
    for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
        if (int(index) == owner || runtime.pedestrians[index].health <= 0 ||
            runtime.pedestrians[index].scriptHandle >= 0 || runtime.pedestrians[index].serviceVehicleIdentity ||
            (melee && runtime.pedestrians[index].water.active))
            continue;

        const auto& ped = runtime.pedestrians[index];
        const float fraction = sphere(ambientChest(ped, actors[index].position), melee ? .65f : .4f);
        if (fraction >= 0 && fraction < nearest) {
            nearest = fraction;
            hit = int(index);
            ambientHeadHit = false;
            ambientPiece = 0;
        }
        if (!melee && ped.headValid && std::isfinite(ped.head.x) &&
            std::isfinite(ped.head.y) && std::isfinite(ped.head.z)) {
            const float head = sphere(ped.head, .18f);
            if (head >= 0 && head < nearest) {
                nearest = head;
                hit = int(index);
                ambientHeadHit = true;
            }
        }
    }
    bool hitPlayer = false;
    uint8_t playerPiece = 0;
    const auto* mission = runtime.missionEnvironment;
    const bool playerHasBulletCollision =
        !mission || (vcsPlayerPrimaryBulletCollision(runtime, bulletTrace));
    if ((owner >= 0 || anonymousShooter) && runtime.health > 0 &&
        (melee ? runtime.occupiedVehicle < 0 && runtime.vehicleAction == eVehicleAction::None &&
                     !runtime.playerWater.active
               : playerHasBulletCollision)) {
        {
            const float fraction = sphere(runtime.playerTorsoValid ? runtime.playerTorso : chest(player), 0.4f);
            if (fraction >= 0 && fraction < nearest) {
                nearest = fraction;
                hit = -1;
                hitPlayer = true;
            }
        }
    }
    int32_t missionHit = -1;
    uint8_t missionPiece = 0;
    bool missionHeadHit = false;
    if (runtime.missionEnvironment) {
        for (const auto& entry : runtime.missionEnvironment->missionCharacters) {
            const auto& character = entry.second;
            if (entry.first == sourceMissionCharacter || !character.alive ||
                (!character.visible) || character.health <= 0)
                continue;
            const bool seated = character.vehicle >= 0 && !character.attached;
            if (melee && (seated || !character.collisionEnabled || character.vcsScriptFlags.ignoreMeleeImpacts))
                continue;
            if (!melee && (!vcsMissionPrimaryBulletCollision(runtime, character, bulletTrace)))
                continue;
            const auto limbState = runtime.missionCombat.find(entry.first);

            std::vector<CScriptWorld::CharacterHitSphere> nativeSpheres;
            const bool native = !melee && (bulletTrace) &&
                                runtime.missionEnvironment->characterHitSpheres &&
                                runtime.missionEnvironment->characterHitSpheres(entry.first, nativeSpheres);
            if (native) {
                for (const auto& volume : nativeSpheres) {
                    if (!std::isfinite(volume.radius) || volume.radius <= 0)
                        continue;
                    float fraction = nearest;
                    {
                        if (!VcsPedSphereIntersection({start.x, start.y, start.z}, {end.x, end.y, end.z},
                                                      volume.center, volume.radius, fraction))
                            continue;
                    }
                    nearest = fraction;
                    missionHit = entry.first;
                    missionPiece = volume.piece;
                    hit = -1;
                    hitPlayer = false;
                    missionHeadHit = volume.piece == 6;
                }
            } else {
                const auto pose = runtime.missionCombat.find(entry.first);
                if (character.crouch.active &&
                    (pose == runtime.missionCombat.end() || !pose->second.anchorsValid))
                    continue;
                const auto center = pose != runtime.missionCombat.end() && pose->second.anchorsValid
                                        ? pose->second.torso
                                        : chest({character.x, character.y, character.z});
                const float fraction = sphere(center, melee ? 0.65f : 0.4f);
                if (fraction >= 0 && fraction < nearest) {
                    nearest = fraction;
                    missionHit = entry.first;
                    hit = -1;
                    hitPlayer = false;
                    missionHeadHit = false;
                    missionPiece = 0;
                }
                if (!melee && pose != runtime.missionCombat.end() && pose->second.anchorsValid) {
                    const float head = sphere(pose->second.head, .18f);
                    if (head >= 0 && head < nearest) {
                        nearest = head;
                        missionHit = entry.first;
                        hit = -1;
                        hitPlayer = false;
                        missionHeadHit = true;
                        missionPiece = 6;
                    }
                }
            }
        }
    }
    int32_t objectHit = -1;
    CVector objectNormal{};
    if (runtime.missionEnvironment)
        for (const auto& object : runtime.missionEnvironment->objects) {

            if (TraceScriptObject(world, object, start, end, nearest, objectNormal)) {
                objectHit = object.handle;
                missionHit = -1;
                hit = -1;
                hitPlayer = false;
            }
        }
    CVector vehicleNormal{};
    int ignoredVehicle = firingVehicle;
    if ((!bullet && creditPlayer) && runtime.missionEnvironment && runtime.manualAimActive &&
        runtime.manualAimMode == 11 && runtime.occupiedVehicle >= 0 &&
        size_t(runtime.occupiedVehicle) < runtime.vehicles.size() &&
        runtime.vehicleAction == CGame::VehicleAction::None &&
        PlayerSeatedDriveByVehicle(*runtime.missionEnvironment, weapon.nativeId)) {
        const auto& environment = *runtime.missionEnvironment;
        const auto car = environment.missionVehicles.find(environment.occupiedMissionVehicle);
        if (car != environment.missionVehicles.end() && car->second.spawnedSlot == runtime.occupiedVehicle &&
            runtime.vehicles[size_t(runtime.occupiedVehicle)].scriptHandle == car->first &&
            runtime.playerVehicleSeat == environment.playerPassengerSeat)
            ignoredVehicle = runtime.occupiedVehicle;
    }
    float beforeVehicles = nearest;
    int tyreHit = -1;
    int vehicleHit = traceMissionVehicles(runtime, start, end, nearest, vehicleNormal, ignoredVehicle, -1,
                                          !melee && weapon.fireType == 1 ? &tyreHit : nullptr);
    if (vehicleHit >= 0) {
        objectHit = -1;
        missionHit = -1;
        hit = -1;
        hitPlayer = false;
    }
    bool hitRemote = false;
    uint8_t remotePiece = 0;
    if (creditPlayer && runtime.coopFriendlyFire && runtime.coopRemoteAlive && runtime.coopHitPlayer &&
        (melee || weapon.fireType == 1)) {
        float fraction = 2.0f;
        const bool nativeLimbPose =
            !melee && runtime.extendedAndSaFeatures &&
            VcsDismemberment::currentHitPose(runtime.remoteDismemberment, runtime.elapsed,
                                                   runtime.coopRemotePosition, runtime.coopRemoteHeading);
        if (nativeLimbPose)
            VcsDismemberment::traceHit(runtime.remoteDismemberment, start, end, fraction, remotePiece);
        else
            fraction = sphere(runtime.coopRemoteTorso, melee ? .65f : .4f);
        if (!melee && !nativeLimbPose) {
            auto head = runtime.coopRemoteTorso;
            head.z += .55f;
            const float headFraction = sphere(head, .2f);
            if (headFraction >= 0 && headFraction < fraction) {
                fraction = headFraction;
                remotePiece = 6;
            }
        }
        if (fraction >= 0 && fraction < beforeVehicles)
            beforeVehicles = fraction;
        if (fraction >= 0 && fraction < nearest) {
            nearest = fraction;
            hitRemote = true;
            objectHit = missionHit = hit = vehicleHit = -1;
            hitPlayer = false;
        }
    }
    if (!melee && (weapon.fireType == 1 || bulletTrace || bullet)) {
        const auto driver = TraceAmbientDrivers(runtime, start, end, nearest, ignoredVehicle);
        if (driver.slot != SIZE_MAX) {
            const int32_t handle = promoteShotDriver(runtime, driver.slot);
            if (handle >= 0) {
                nearest = driver.fraction;
                missionHit = handle;
                missionPiece = driver.piece;
                missionHeadHit = driver.piece == 6;
                hit = objectHit = vehicleHit = -1;
                hitPlayer = hitRemote = false;
            }
        }
    }
    if (!melee && vehicleHit >= 0 && bulletTrace) {
        float retryLimit = beforeVehicles;
        CVector blockerNormal{};
        traceMissionVehicles(runtime, start, end, retryLimit, blockerNormal, vehicleHit, ignoredVehicle);
        const auto occupant = traceVcsVehicleOccupantHead(runtime, start, end, vehicleHit,
                                                         creditPlayer ? 0 : sourceMissionCharacter, retryLimit);
        if (occupant.driverSlot != SIZE_MAX) {
            const int32_t handle = promoteShotDriver(runtime, occupant.driverSlot);
            if (handle >= 0) {
                nearest = occupant.fraction;
                missionHit = handle;
                missionPiece = occupant.piece;
                missionHeadHit = occupant.piece == 6;
                hit = objectHit = vehicleHit = -1;
                hitPlayer = false;
            }
        } else if (occupant.ambient >= 0) {
            nearest = occupant.fraction;
            hit = occupant.ambient;
            ambientHeadHit = true;
            objectHit = vehicleHit = missionHit = -1;
            hitPlayer = false;
        } else if (occupant.character >= 0) {
            nearest = occupant.fraction;
            hit = objectHit = vehicleHit = -1;
            hitPlayer = occupant.character == 0;
            playerPiece = hitPlayer ? 6 : 0;
            missionHit = hitPlayer ? -1 : occupant.character;
            missionPiece = 6;
            missionHeadHit = true;
        }
    }
    if (!bullet && !melee && weapon.fireType == 1 && vehicleHit >= 0) {
        // # Native 2C52C0 retries a vehicle hit with only its flagged occupants temporarily collidable. The original vehicle still receives damage.
        const auto occupant = traceVehicleOccupantShot(runtime, world, actors, start, end, vehicleHit,
                                                       creditPlayer ? 0 : -1, owner);
        if (occupant.character >= 0) {
            nearest = occupant.fraction;
            hit = -1;
            objectHit = -1;
            hitPlayer = occupant.character == 0;
            missionHit = hitPlayer ? -1 : occupant.character;
            missionPiece = occupant.piece;
            missionHeadHit = occupant.piece == 6;
        }
    }
    if (runtime.missionEnvironment && (bullet || bulletTrace) && damage > 0 && nearest == scenery &&
        hitInstance != UINT32_MAX && !hitPlayer && !hitRemote && hit < 0 && missionHit < 0 && objectHit < 0 &&
        vehicleHit < 0)
        TriggerNativeExplosive(*runtime.missionEnvironment, world, hitInstance);
    const CVector impact{start.x + (end.x - start.x) * nearest, start.y + (end.y - start.y) * nearest,
                         start.z + (end.z - start.z) * nearest};
    if (hitRemote) {
        CCoopPlayerHit contact;
        contact.weapon = weapon.nativeId;
        contact.kind = melee ? 16 : 1;
        contact.shot = bullet ? bullet->playerShotSerial : runtime.playerShotSerial;
        contact.targetLife = runtime.coopRemoteLife;
        contact.attackTime = runtime.elapsed;
        contact.hitPiece = remotePiece;
        contact.hitDirection =
            NativeHitDirection(runtime.coopRemoteHeading, start.x - runtime.coopRemotePosition.x,
                                        start.y - runtime.coopRemotePosition.y);
        contact.origin = start;
        contact.impact = impact;
        runtime.coopHitPlayer(contact);
    }
    if (bulletTrace && !bullet) {
        const auto& muzzle = visualOrigin ? *visualOrigin : start;
        if (riderShot) {
            if (AddWeaponTrace(runtime.shotTraces, muzzle, impact, weapon.nativeId, true)) {
                auto& trace = runtime.shotTraces.back();
                trace.radiusScale *= 2.5f;
                trace.opacity = 255;
                trace.riderFire = true;
            }
            const size_t first = runtime.particles.size();
            particle(runtime, eParticleKind::Flame, muzzle, {0, 0, .45f}, .16f, .12f);
            for (size_t index = first; index < runtime.particles.size(); ++index)
                runtime.particles[index].riderFire = true;
        } else
            weaponTrace(runtime, muzzle, impact, weapon.nativeId, creditPlayer);
        queueVcsBulletPass(runtime, world, muzzle, impact, creditPlayer);
        if (nearest < 0.999f && !hitRemote && hit < 0 && missionHit < 0 && !hitPlayer && vehicleHit < 0 &&
            objectHit < 0)
            WeaponWorldImpact(runtime, impact);
    }
    if (!bullet && !melee && (weapon.nativeId == 30 || weapon.nativeId == 31)) {
        runtime.sniperTraceActive = true;
        runtime.sniperTraceFrom = start;
        runtime.sniperTraceTo = impact;
    }
    if (objectHit >= 0 && runtime.missionEnvironment && weapon.fireType != 3) {
        auto& environment = *runtime.missionEnvironment;
        float damage = 50;
        if (melee) {
            if (weapon.nativeId == 11)
                damage = 200;
            else if (environment.nativeObjectMeleeDamage) {
                const auto& attack =
                    creditPlayer ? runtime.playerMelee : runtime.pedestrians[size_t(owner)].melee;
                damage = environment.nativeObjectMeleeDamage(weapon.nativeId, attack.sequence, attack.moving);
            } else
                damage = 0;
        }
        if (damage > 0)
            HitScriptObject(environment, objectHit, weapon.nativeId, damage, melee,
                            weapon.nativeId >= 21 && weapon.nativeId <= 23, objectNormal);
    }
    CVector waterImpact;
    const bool incendiary = riderShot && nearest < 1.0f && !hitRemote && !hitPlayer &&
                            (runtime.visibleArea != 0  ||
                             !WaterSurfaceImpact(world, start, end, nearest, waterImpact));
    if (missionHit >= 0) {
        auto& character = runtime.missionEnvironment->missionCharacters.at(missionHit);
        bool permitted = !(melee && character.vcsScriptFlags.ignoreMeleeImpacts);
        if (permitted && owner >= 0 && size_t(owner) < runtime.pedestrians.size() &&
            runtime.missionEnvironment) {
            const auto victim = runtime.missionEnvironment->missionCharacters.find(missionHit);
            if (victim != runtime.missionEnvironment->missionCharacters.end())
                permitted = MissionPedGangDamageAllowed(world.paths.vcs, victim->second.gangDamageMask,
                                                        runtime.pedestrians[size_t(owner)].stats.pedType);
        }
        if (permitted) {
            const auto previousHealth = character.health, previousArmour = character.armour;
            const auto direction = NativeHitDirection(character.heading + 90, origin.x - character.x,
                                                               origin.y - character.y);
            RequestWeaponHitSpeech(runtime, int(runtime.pedestrians.size()) + missionHit,
                                            {character.x, character.y, character.z}, weapon.nativeId);
            hurtMissionCharacter(runtime, missionHit, damage, creditPlayer, melee ? 16 : 1, weapon.nativeId,
                                 sourceMissionCharacter >= 0
                                     ? CScriptWorld::DamageSource{CScriptWorld::DamageSourceKind::Character,
                                                                  sourceMissionCharacter}
                                     : CScriptWorld::DamageSource{},
                                 missionHeadHit, false, false, true, missionPiece, direction, &start, &impact);
            if (incendiary && (character.health < previousHealth || character.armour < previousArmour))
                ignitePowerPed(runtime, true, missionHit, {character.x, character.y, character.z}, true, true);
        }
    }
    if (vehicleHit >= 0) {
        CScriptWorld::DamageSource source;
        if (creditPlayer)
            source = {CScriptWorld::DamageSourceKind::Character, 0};
        else if (sourceMissionCharacter >= 0)
            source = {CScriptWorld::DamageSourceKind::Character, sourceMissionCharacter};
        else if (!bullet && !anonymousShooter && size_t(owner) >= runtime.pedestrians.size())
            source = {CScriptWorld::DamageSourceKind::Character, owner - int(runtime.pedestrians.size())};
        bool ownVehicle = bullet && creditPlayer && vehicleHit == runtime.occupiedVehicle;
        if (bullet && sourceMissionCharacter >= 0 && runtime.missionEnvironment) {
            const auto creator = runtime.missionEnvironment->missionCharacters.find(sourceMissionCharacter);
            ownVehicle = creator != runtime.missionEnvironment->missionCharacters.end() &&
                         creator->second.vehicle == runtime.vehicles[size_t(vehicleHit)].scriptHandle;
        }
        const bool protectedCoop = creditPlayer && runtime.coopConnected && !runtime.coopFriendlyFire &&
                                   runtime.vehicles[size_t(vehicleHit)].coopControlled;
        if (!ownVehicle && !protectedCoop) {
            if (tyreHit >= 0)
                HitGameTyre(runtime, size_t(vehicleHit), size_t(tyreHit), impact, vehicleNormal);
            else
                revcsDamageVehicle(runtime, size_t(vehicleHit), damage, melee ? 16 : 1,
                                               weapon.nativeId, source, &impact, !anonymousShooter);
            if (incendiary && vehicleHit != runtime.occupiedVehicle &&
                IgnitePowerVehicle(runtime, size_t(vehicleHit))) {
                const size_t first = runtime.effects.size();
                StartVehicleEngineFire(runtime, size_t(vehicleHit), impact, false, false, false);
                for (size_t index = first; index < runtime.effects.size(); ++index) {
                    runtime.effects[index].riderFire = true;
                    runtime.effects[index].riderSpreadPending = true;
                }
            }
        }
    }
    if (hit >= 0) {
        const auto& victim = runtime.pedestrians[size_t(hit)];
        const float previousHealth = victim.health;
        const float previousArmour = victim.armour;
        const bool pedestrianAttack =
            !creditPlayer && !anonymousShooter &&
            ((owner >= 0 && size_t(owner) < runtime.pedestrians.size()) || sourceMissionCharacter >= 0);
        hurtPed(runtime, size_t(hit), damage, actors[size_t(hit)].position, creditPlayer, true,
                melee ? eCrime::Assault : eCrime::Shooting, &weapon, &origin, true, !melee && ambientHeadHit,
                -1, ambientPiece,
                NativeHitDirection(actors[size_t(hit)].yaw, origin.x - actors[size_t(hit)].position.x,
                                            origin.y - actors[size_t(hit)].position.y),
                255, actors[size_t(hit)].yaw, std::hypot(victim.contact.velocity.x, victim.contact.velocity.y),
                pedestrianAttack, &impact, PedHitVoice::Normal);
        const bool damageApplied = victim.health < previousHealth || victim.armour < previousArmour;

        if (incendiary && damageApplied)
            ignitePowerPed(runtime, false, hit, actors[size_t(hit)].position, true, true);
        if (creditPlayer && damageApplied)
            GangWitnessPlayerAttack(runtime, actors, size_t(hit));
        // # Sniper bullet source indices may outlive a population slot, so only immediate ambient contacts can safely identify an assailant here.
        VcsPoliceRememberAssailant(runtime, size_t(hit), bullet ? -1 : owner, creditPlayer, damageApplied);
    }
    if (hitPlayer) {
        bool permitted =
            !runtime.missionEnvironment ||
            !(melee && runtime.missionEnvironment->playerVcsScriptFlags.ignoreMeleeImpacts);
        if (permitted && runtime.missionEnvironment && owner >= 0 && size_t(owner) < runtime.pedestrians.size())
            permitted =
                MissionPedGangDamageAllowed(world.paths.vcs, runtime.missionEnvironment->playerGangDamageMask,
                                            runtime.pedestrians[size_t(owner)].stats.pedType);
        if (permitted && sourceMissionCharacter >= 0 && runtime.missionEnvironment) {
            const auto attacker = runtime.missionEnvironment->missionCharacters.find(sourceMissionCharacter);
            if (attacker != runtime.missionEnvironment->missionCharacters.end())
                permitted = MissionPedGangDamageAllowed(
                    world.paths.vcs, runtime.missionEnvironment->playerGangDamageMask, attacker->second.type);
        }
        if (permitted)
            RequestWeaponHitSpeech(runtime, -1, player, weapon.nativeId);
        const float playerDamage = damage;
        if (permitted &&
            runtime.inflictDamage(playerDamage, melee ? 16 : 1, weapon.nativeId, true, playerPiece,
                                  runtime.missionEnvironment
                                      ? NativeHitDirection(runtime.missionEnvironment->heading + 90,
                                                                    origin.x - player.x, origin.y - player.y)
                                      : 0,
                                  false, &origin)) {
            if (runtime.missionEnvironment) {
                runtime.missionEnvironment->playerLastWeaponDamage = weapon.nativeId;
                runtime.missionEnvironment->playerDamageSource =
                    sourceMissionCharacter >= 0
                        ? CScriptWorld::DamageSource{CScriptWorld::DamageSourceKind::Character,
                                                     sourceMissionCharacter}
                        : CScriptWorld::DamageSource{};
            }
        }
    }
    WeaponSegmentResult result;
    result.impact = impact;
    result.hit = nearest < 1;
    result.hitPedestrian = hit >= 0 || missionHit >= 0 || hitPlayer || hitRemote;
    if (hit >= 0)
        result.exemptFromCrime = exemptVictim(runtime, runtime.pedestrians[size_t(hit)]);
    else if (missionHit >= 0 && runtime.missionEnvironment) {
        const auto& victim = runtime.missionEnvironment->missionCharacters.at(missionHit);
        result.exemptFromCrime = protectedSoldier(runtime, victim.type, victim.model);
    }
    if (world.nativePsp && creditPlayer && !melee &&
        (bulletTrace || bullet || weapon.fireType == 1) &&
        (result.hitPedestrian || vehicleHit >= 0 || objectHit >= 0))
        ++runtime.statistics["BulletsThatHit"];
    result.hitStatic = result.hit && !result.hitPedestrian && vehicleHit < 0 && objectHit < 0;
    if (incendiary)
        riderIncendiaryImpact(runtime, impact, result.hitStatic || objectHit >= 0);
    if (bullet && result.hitStatic)
        result.hitBuilding = TraceNativeBuildings(world, start, end) <= nearest;
    if ((bulletTrace || bullet) && (!bullet || !bullet->waterImpactHandled)) {
        const bool crossed = bulletWaterEffect(runtime, world, start, end, nearest);
        if (bullet && (crossed || result.hit))
            bullet->waterImpactHandled = true;
    }
    return result;
}

bool addVcsSniperBullet(CGame& runtime, const CVector& origin, const CVector& destination, size_t weaponIndex,
                        eVcsBulletSource sourceKind, int32_t sourceHandle) {
    if (weaponIndex >= runtime.weapons.size())
        return false;
    const auto& weapon = runtime.weapons[weaponIndex];
    if (weapon.nativeId != 30 && weapon.nativeId != 31)
        return false;
    const float distance = separation(origin, destination);
    if (!std::isfinite(distance) || !std::isfinite(weapon.damage))
        return false;
    const auto free = std::find_if(runtime.vcsSniperBullets.begin(), runtime.vcsSniperBullets.end(),
                                   [](const auto& item) { return !item.active; });
    if (free == runtime.vcsSniperBullets.end())
        return false;
    CVcsSniperBullet bullet;
    bullet.active = true;
    bullet.position = bullet.origin = origin;
    bullet.velocity = distance > 0 ? CVector{(destination.x - origin.x) * 16.0f / distance,
                                             (destination.y - origin.y) * 16.0f / distance,
                                             (destination.z - origin.z) * 16.0f / distance}
                                   : CVector{16, 0, 0};
    bullet.weapon = weaponIndex;
    bullet.nativeWeapon = weapon.nativeId;
    bullet.damage = weapon.damage;
    const uint32_t now = runtime.missionEnvironment ? runtime.missionEnvironment->gameMilliseconds
                                                    : uint32_t(std::max(0.0f, runtime.elapsed) * 1000.0f);
    bullet.expiresAtMilliseconds = float(int32_t(now + 1000u));
    bullet.sourceKind = sourceKind;
    bullet.sourceHandle = sourceHandle;
    bullet.playerShotSerial = runtime.playerShotSerial;
    *free = bullet;
    return true;
}

void updateVcsSniperBullets(CGame& runtime, const CWorld& world, std::vector<CTrafficActor>& actors,
                            const CVector& player, float seconds) {
    const float now = runtime.missionEnvironment ? float(runtime.missionEnvironment->gameMilliseconds)
                                                 : std::max(0.0f, runtime.elapsed) * 1000.0f;
    for (auto& bullet : runtime.vcsSniperBullets) {
        if (!bullet.active)
            continue;
        if (bullet.weapon >= runtime.weapons.size() ||
            runtime.weapons[bullet.weapon].nativeId != bullet.nativeWeapon ||
            (bullet.nativeWeapon != 30 && bullet.nativeWeapon != 31)) {
            bullet.active = false;
            continue;
        }
        if (bullet.expiresAtMilliseconds < now)
            bullet.active = false;
        const auto previous = bullet.position;
        CVector next{previous.x + bullet.velocity.x * seconds * 25.0f,
                     previous.y + bullet.velocity.y * seconds * 25.0f,
                     previous.z + bullet.velocity.z * seconds * 25.0f};
        if (!std::isfinite(next.x) || !std::isfinite(next.y) || !std::isfinite(next.z) || next.x <= -2400 ||
            next.x >= 1600 || next.y <= -2000 || next.y >= 2000) {
            bullet.active = false;
            continue;
        }
        int owner = INT32_MAX;
        if (bullet.sourceKind == eVcsBulletSource::Player)
            owner = -1;
        else if (bullet.sourceKind == eVcsBulletSource::AmbientCharacter) {
            if (bullet.sourceHandle >= 0 && size_t(bullet.sourceHandle) < runtime.pedestrians.size() &&
                size_t(bullet.sourceHandle) < actors.size())
                owner = bullet.sourceHandle;
            else {
                bullet.sourceKind = eVcsBulletSource::None;
                bullet.sourceHandle = -1;
            }
        } else if (bullet.sourceKind == eVcsBulletSource::MissionCharacter) {
            if (!runtime.missionEnvironment ||
                runtime.missionEnvironment->missionCharacters.count(bullet.sourceHandle) == 0) {
                bullet.sourceKind = eVcsBulletSource::None;
                bullet.sourceHandle = -1;
            }
        }
        const auto contact = applyWeaponSegment(runtime, world, actors, player, bullet.origin, previous, next,
                                                runtime.weapons[bullet.weapon], owner, &bullet);
        if (contact.hitStatic)
            WeaponWorldImpact(runtime, contact.impact);
        if (contact.hitPedestrian) {
            bullet.active = false;
            next = contact.impact;
        } else if (contact.hitBuilding && runtime.missionEnvironment &&
                   runtime.missionEnvironment->vcsStopSniperBulletsOnBuildings != 0)
            bullet.active = false;
        if (!bullet.active && bullet.sourceKind == eVcsBulletSource::Player && !contact.exemptFromCrime)
            runtime.crime.report(eCrime::Gunshot, bullet.origin, runtime.elapsed);
        weaponTrace(runtime, previous, next, bullet.nativeWeapon,
                    bullet.sourceKind == eVcsBulletSource::Player);
        queueVcsBulletPass(runtime, world, previous, next, bullet.sourceKind == eVcsBulletSource::Player);
        runtime.sniperTraceActive = true;
        runtime.sniperTraceFrom = previous;
        runtime.sniperTraceTo = next;
        bullet.position = next;
    }
}

static bool TargetedPunchThreatEnabled(const CWorld& world) {
    return world.nativePsp;
}

static bool IsTargetedPunchWeapon(const CWeaponDefinition& weapon) {
    return weapon.fireType == 0 && (weapon.nativeId == 0 || weapon.nativeId == 1);
}

static bool TargetedPunchSoldier(const CWorld& world, const CScriptWorld::Character& target) {
    return world.nativePsp && CFortBaxterRetailResponse::trackedModel(target.model) &&
           target.leader != 0;
}

static void threatenPunchTarget(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& actors,
                                const CWeaponDefinition& weapon) {
    if (!TargetedPunchThreatEnabled(world) || !IsTargetedPunchWeapon(weapon) ||
        !revcsHasTarget(runtime) || runtime.busted || runtime.wastedActive ||
        (runtime.missionEnvironment && runtime.missionEnvironment->everyoneIgnoresPlayer))
        return;
    if (runtime.targetedPed < 0) {
        if (!runtime.missionEnvironment)
            return;
        auto& mission = *runtime.missionEnvironment;
        if (mission.playerTarget.kind != CScriptWorld::TargetKind::Character)
            return;
        auto found = mission.missionCharacters.find(mission.playerTarget.handle);
        if (found == mission.missionCharacters.end())
            return;
        auto& target = found->second;
        const bool soldier = TargetedPunchSoldier(world, target);
        const bool friendly = target.playerFriend || GangPlayerProtected(runtime, target.type) ||
                              (soldier && runtime.armyFatigues && !runtime.fortBaxterAlarm);
        if ((target.playerFriend && !soldier) || target.vehicle >= 0 || target.attached ||
            !target.collisionEnabled || target.vcsScriptFlags.ignoreMeleeImpacts ||
            (target.type == 6 && PoliceIgnorePlayer(runtime)))
            return;
        target.provokedByPlayer = true;
        return;
    }
    const auto index = size_t(runtime.targetedPed);
    if (index >= actors.size() || index >= runtime.pedestrians.size())
        return;
    auto& ped = runtime.pedestrians[index];
    if (ped.water.active || ped.serviceVehicleIdentity || ped.renderAlpha == 0 || ped.psychicControlled ||
        ped.ragdoll.active)
        return;
    if (ped.isPolice(world.paths.vcs) && PoliceIgnorePlayer(runtime))
        return;
    const bool soldier = (ped.fortBaxterSoldier || ped.serviceRole == eServiceRole::Army ||
                                             CFortBaxterRetailResponse::trackedModel(ped.stats.modelId));
    const bool friendly = !ped.hostile && !ped.personallyProvoked &&
                          (GangPlayerProtected(runtime, ped.stats.pedType) ||
                           (soldier && runtime.armyFatigues && !runtime.fortBaxterAlarm));

    ped.personallyProvoked = true;
    ped.hostile = true;
    ped.clearFlee();
    ped.clearGunThreat();
    ped.state = ePedState::Combat;
}

void shoot(CGame& runtime, const CWorld& world, std::vector<CTrafficActor>& actors, const CVector& player,
           CVector origin, float yaw, size_t weaponIndex, int owner, int preferredTarget,
           bool applyMeleeContact = false, int32_t preferredMissionTarget = -1,
           const CVector* driveByMuzzle = nullptr) {
    VcsDismemberment::AttackScope dismembermentAttack(runtime.dismembermentAttack,
                                                            runtime.dismembermentSequence);
    const auto& weapon = runtime.weapons[weaponIndex];
    const bool melee = weapon.fireType == 0;
    const bool nativePoliceAim = weapon.fireType == 1 && owner >= 0 &&
                                 size_t(owner) < runtime.pedestrians.size() &&
                                 runtime.pedestrians[size_t(owner)].isPolice(world.paths.vcs);

    if (melee && !applyMeleeContact) {
        if (owner < 0 && (runtime.playerWater.active || runtime.occupiedVehicle >= 0 ||
                          runtime.vehicleAction != eVehicleAction::None || !runtime.grounded ||
                          PlayerBulletReactionActive(runtime)))
            return;
        if (owner >= 0 &&
            (size_t(owner) >= runtime.pedestrians.size() || runtime.pedestrians[size_t(owner)].water.active))
            return;
        auto& attack = owner < 0 ? runtime.playerMelee : runtime.pedestrians[size_t(owner)].melee;
        if (attack.active)
            return;
        if (owner < 0)
            threatenPunchTarget(runtime, world, actors, weapon);
        const bool moving = owner < 0 && runtime.movementSpeed > .15f;
        if (owner < 0 && !moving) {
            int target = -1;
            float nearest = weapon.range + .3f;
            for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
                const float distance = separation(origin, actors[index].position);
                const float angle =
                    std::atan2(actors[index].position.y - origin.y, actors[index].position.x - origin.x) /
                    radians;
                if (runtime.pedestrians[index].health > 0 && runtime.pedestrians[index].scriptHandle < 0 &&
                    !runtime.pedestrians[index].water.active &&
                    !runtime.pedestrians[index].serviceVehicleIdentity && distance < nearest &&
                    std::fabs(std::remainder(angle - yaw, 360.0f)) < 60 &&
                    visible(world, origin, actors[index].position)) {
                    target = int(index);
                    preferredMissionTarget = -1;
                    nearest = distance;
                }
            }
            if (runtime.missionEnvironment) {
                for (const auto& entry : runtime.missionEnvironment->missionCharacters) {
                    const auto& character = entry.second;
                    if (!character.alive || !character.visible || character.health <= 0 ||
                        character.vehicle >= 0 || !character.collisionEnabled)
                        continue;
                    const CVector position{character.x, character.y, character.z};
                    const float distance = separation(origin, position);
                    const float angle = std::atan2(position.y - origin.y, position.x - origin.x) / radians;
                    if (distance < nearest && std::fabs(std::remainder(angle - yaw, 360.0f)) < 60 &&
                        visible(world, origin, position)) {
                        target = -1;
                        preferredMissionTarget = entry.first;
                        nearest = distance;
                    }
                }
            }
            if (runtime.coopFriendlyFire && runtime.coopRemoteAlive && runtime.coopHitPlayer) {
                const auto& position = runtime.coopRemotePosition;
                const float distance = separation(origin, position);
                const float angle = std::atan2(position.y - origin.y, position.x - origin.x) / radians;
                if (distance < nearest && std::fabs(std::remainder(angle - yaw, 360.0f)) < 60 &&
                    visible(world, origin, position)) {
                    target = -2;
                    preferredMissionTarget = -1;
                    nearest = distance;
                }
            }
            preferredTarget = target;
        }
        ++attack.sequence;
        attack.active = true;
        attack.moving = moving;
        attack.elapsed = 0;
        attack.recovery = 0;
        attack.contactApplied = false;
        attack.weapon = weaponIndex;
        attack.target = preferredTarget;
        attack.missionTarget = preferredMissionTarget;
        attack.heading = yaw;
        if (owner < 0 && !moving) {
            CVector targetPosition{};
            bool targetValid = false;
            if (preferredTarget == -2 && runtime.coopFriendlyFire && runtime.coopRemoteAlive) {
                targetPosition = runtime.coopRemotePosition;
                targetValid = true;
            } else if (preferredTarget >= 0 && size_t(preferredTarget) < actors.size()) {
                targetPosition = actors[size_t(preferredTarget)].position;
                targetValid = true;
            } else if (preferredMissionTarget >= 0 && runtime.missionEnvironment) {
                const auto target = runtime.missionEnvironment->missionCharacters.find(preferredMissionTarget);
                if (target != runtime.missionEnvironment->missionCharacters.end() && target->second.alive) {
                    targetPosition = {target->second.x, target->second.y, target->second.z};
                    targetValid = true;
                }
            }
            if (targetValid && separation(origin, targetPosition) <= weapon.range + .3f) {
                const float desired =
                    std::atan2(targetPosition.y - origin.y, targetPosition.x - origin.x) / radians;
                if (std::fabs(std::remainder(desired - yaw, 360.0f)) < 60.0f)
                    attack.heading = desired;
            }
        }
        const size_t move = (attack.sequence - 1) % 3;
        attack.duration = std::max(.1f, moving ? weapon.runningMeleeDuration : weapon.meleeDurations[move]);
        attack.contactTime = std::clamp(
            moving ? weapon.runningMeleeContactTime : weapon.meleeContactTimes[move], 0.0f, attack.duration);
        if (owner < 0)
            ++runtime.playerShotSerial;
        else
            ++runtime.pedestrians[size_t(owner)].shotSerial;
        sound(runtime, eSound::MeleeSwing, origin, int(weaponIndex), owner, &attack);
        return;
    }
    if (melee) {
        const auto& attack = owner < 0 ? runtime.playerMelee : runtime.pedestrians[size_t(owner)].melee;
        const auto start = chest(origin);
        const float angle = attack.heading * radians;
        float reach = weapon.range;
        float targetZ = start.z;
        const CVector end{start.x + std::cos(angle) * reach, start.y + std::sin(angle) * reach, targetZ};
        const auto result =
            applyWeaponSegment(runtime, world, actors, player, origin, start, end, weapon, owner);
        if (result.hit) {
            sound(runtime, eSound::Melee, result.impact, int(weaponIndex), owner, &attack,
                  !result.hitPedestrian);
        }
        return;
    }
    const bool handThrow =
        (owner < 0) && runtime.advancedSaAnimations() && VcsHandThrowable(weapon);
    if (owner < 0) {
        ++runtime.playerShotSerial;
        runtime.playerLastShotTime = runtime.elapsed;
        if (!handThrow) {
            runtime.statistics["RoundsFiredByPlayer"] += 1;
            runtime.playerLastGunshotTime = runtime.elapsed;
            runtime.playerLastGunshotPosition = origin;
        }
    } else if (size_t(owner) < runtime.pedestrians.size()) {
        ++runtime.pedestrians[size_t(owner)].shotSerial;
    }
    if (!handThrow)
        sound(runtime, eSound::WeaponShot, origin, int(weaponIndex), owner);
    auto start = chest(origin);
    if (driveByMuzzle)
        start = *driveByMuzzle;
    else if (owner < 0 && runtime.playerMuzzleValid)
        start = runtime.playerMuzzle;
    else if (owner >= 0 && size_t(owner) < runtime.pedestrians.size() &&
             runtime.pedestrians[size_t(owner)].weaponMuzzleValid)
        start = runtime.pedestrians[size_t(owner)].weaponMuzzle;
    if (weapon.fireType == 2) {
        if (runtime.projectiles.size() >= 64)
            return;
        const auto kind = handThrow ? vcsProjectileKind(weapon.nativeId) : projectileKind(weapon);
        const bool rocket = kind == eProjectileKind::Rocket;
        const float nativeSpeed = weapon.speed < 10 ? weapon.speed * 50.0f : weapon.speed;
        const float speed = std::clamp(nativeSpeed, rocket ? 25.0f : 5.0f, rocket ? 120.0f : 25.0f);
        const float pitch = owner < 0 ? -runtime.aimPitch * radians : 0.0f;
        CVector velocity{std::cos(yaw * radians) * std::cos(pitch) * speed,
                         std::sin(yaw * radians) * std::cos(pitch) * speed, std::sin(pitch) * speed};
        CVector target{};
        bool aimed = false;
        if (owner < 0 && runtime.freeAimActive) {
            target = runtime.freeAimTarget;
            aimed = true;
        } else if (owner < 0 && runtime.manualAimActive) {
            target = runtime.manualAimTarget;
            aimed = true;
        } else if (owner < 0 && revcsHasTarget(runtime)) {
            target = runtime.targetPosition;
            aimed = true;
        } else if (preferredTarget >= 0 && size_t(preferredTarget) < actors.size()) {
            target = chest(actors[size_t(preferredTarget)].position);
            aimed = true;
        } else if (owner >= 0) {
            target = chest(player);
            aimed = true;
        }
        if (handThrow && ProjectileIsMine(kind)) {
            velocity = {};
        } else if (handThrow && aimed) {
            const float distance = separation(start, target);
            const float flight = std::clamp(distance / speed, 0.15f, 2.0f);
            const float scale = std::min(1.0f / flight, speed / std::max(0.01f, distance));
            velocity = {(target.x - start.x) * scale, (target.y - start.y) * scale,
                        (target.z - start.z) * scale + 4.905f * flight};
        } else if (aimed) {
            const float distance = std::max(0.01f, separation(start, target));
            velocity = {(target.x - start.x) * speed / distance, (target.y - start.y) * speed / distance,
                        (target.z - start.z) * speed / distance};
            if (!rocket) {
                const float flight =
                    std::clamp(std::hypot(target.x - start.x, target.y - start.y) / speed, 0.15f, 2.0f);
                velocity.z = (target.z - start.z + 4.905f * flight * flight) / flight;
            }
        } else if (!rocket)
            velocity.z = 4.0f;
        CWeaponProjectile projectile{
            start, velocity, weapon.lifetime, weapon.damage, std::clamp(weapon.radius, 1.0f, 20.0f),
            owner, !rocket};
        projectile.kind = kind;
        projectile.weapon = weaponIndex;
        prepareUnusedProjectile(runtime, projectile, yaw);
        runtime.projectiles.push_back(projectile);
        return;
    }
    const bool bulletTrace = WeaponUsesBulletTrace(weapon);
    const bool riderShot = (owner == -1) && runtime.skidFlameHeightCm > 0 &&
                           runtime.usingRiderWeapon() && weaponIndex == runtime.riderWeapon.index;
    if (bulletTrace) {
        const auto source = driveByMuzzle ? eMuzzleOwner::Vehicle
                            : owner < 0   ? eMuzzleOwner::Player
                                          : eMuzzleOwner::AmbientPed;
        muzzleFlash(runtime, start, weapon.nativeId, source, driveByMuzzle ? runtime.occupiedVehicle : owner,
                    riderShot);
    }
    const bool mountedCameraRay =
        (owner < 0) && weapon.nativeId == 34 && runtime.manualAimActive &&
        runtime.manualAimMode == 45 && !runtime.freeAimActive && runtime.missionEnvironment &&
        runtime.missionEnvironment->activeVcsCharacterAttachment(0) && !runtime.missionEnvironment->inVehicle &&
        runtime.occupiedVehicle < 0 && runtime.vehicleAction == CGame::VehicleAction::None;
    const auto collisionStart = mountedCameraRay ? runtime.manualAimOrigin : start;
    CVector end{start.x + std::cos(yaw * radians) * weapon.range,
                start.y + std::sin(yaw * radians) * weapon.range, start.z};
    if (owner < 0 && runtime.freeAimActive)
        end = runtime.freeAimTarget;
    else if (owner < 0 && runtime.manualAimActive)
        end = runtime.manualAimTarget;
    else if (owner < 0 && revcsHasTarget(runtime))
        end = runtime.targetPosition;
    else if ((owner >= 0) && preferredMissionTarget >= 0 && runtime.missionEnvironment) {
        const auto found = runtime.missionEnvironment->missionCharacters.find(preferredMissionTarget);
        if (found != runtime.missionEnvironment->missionCharacters.end() && found->second.alive &&
            found->second.health > 0)
            end = chest({found->second.x, found->second.y, found->second.z});
    } else if (preferredTarget >= 0 && size_t(preferredTarget) < actors.size())
        end = chest(actors[size_t(preferredTarget)].position);
    else if (nativePoliceAim)
        end = runtime.playerTorsoValid ? runtime.playerTorso : chest(player);
    else if (owner >= 0) {
        const float distance = separation(origin, player);
        end = {start.x + std::cos(yaw * radians) * distance, start.y + std::sin(yaw * radians) * distance,
               chest(player).z};
    }
    const bool extendedAccuracy = runtime.extendedAndSaFeatures;
    if (nativePoliceAim) {
        const auto& officer = runtime.pedestrians[size_t(owner)];
        end = PoliceInstantHitEnd(runtime, officer, collisionStart, end, weapon.range,
                                  preferredTarget < 0 && preferredMissionTarget < 0,
                                  SaCrouchSpreadScale(extendedAccuracy, officer.extendedCrouch));
    }
    if (weapon.fireType == 1 && extendedAccuracy) {
        if (owner < 0 && !mountedCameraRay) {
            end = SaFirearmAimPoint(collisionStart, end, true, runtime.extendedMovement.crouched,
                                    revcsHasTarget(runtime), runtime.playerShotSerial);
        } else if (!nativePoliceAim && owner >= 0 && size_t(owner) < runtime.pedestrians.size() &&
                   (preferredTarget >= 0 || preferredMissionTarget >= 0)) {
            const auto& ped = runtime.pedestrians[size_t(owner)];
            end = SaFirearmAimPoint(collisionStart, end, true, ped.extendedCrouch, false,
                                    ped.shotSerial + uint32_t(owner) * 0x9e3779b9u);
        }
    }
    const float length = separation(collisionStart, end);
    if (length < 0.001f)
        return;
    if (!nativePoliceAim) {
        const float scale = weapon.range / length;
        end = {collisionStart.x + (end.x - collisionStart.x) * scale,
               collisionStart.y + (end.y - collisionStart.y) * scale,
               collisionStart.z + (end.z - collisionStart.z) * scale};
    }
    const bool shellMuzzleValid = owner < 0 ? driveByMuzzle || runtime.playerMuzzleValid
                                            : size_t(owner) < runtime.pedestrians.size() &&
                                                  runtime.pedestrians[size_t(owner)].weaponMuzzleValid;
    if (shellMuzzleValid)
        EmitNativeGunShell(runtime, weapon, start, end,
                           owner < 0 ? runtime.playerShotSerial : runtime.pedestrians[size_t(owner)].shotSerial,
                           owner < 0 ? 0u : uint32_t(owner) + 1u);
    const bool sniper = VcsMoon::sniper(world.paths.vcs, weapon.nativeId);
    if (owner < 0 && sniper && (runtime.manualAimActive || runtime.freeAimActive)) {
        // # FireSniper tests the camera once, before projectile travel or impact.
        const auto& eye = runtime.manualAimActive ? runtime.manualAimOrigin : runtime.freeAimOrigin;
        const auto& aim = runtime.manualAimActive ? runtime.manualAimTarget : runtime.freeAimTarget;
        VcsMoon::advance(runtime.moonSize, runtime.moonAimDirection, aim.x - eye.x, aim.y - eye.y,
                               aim.z - eye.z);
    }
    if (sniper) {
        addVcsSniperBullet(runtime, start, end, weaponIndex,
                           owner < 0 ? eVcsBulletSource::Player : eVcsBulletSource::AmbientCharacter,
                           owner < 0 ? 0 : owner);
        return;
    }
    const auto contact = applyWeaponSegment(runtime, world, actors, player, origin, collisionStart, end, weapon,
                                            owner, nullptr, mountedCameraRay ? &start : nullptr, false,
                                            driveByMuzzle ? runtime.occupiedVehicle : -1, riderShot);
    if (owner < 0 && !contact.exemptFromCrime)
        runtime.crime.report(eCrime::Gunshot, player, runtime.elapsed);
}
}

bool ApplyMissionCharacterDamage(CGame& runtime, const CMissionCharacterDamage& request,
                                          bool creditLocalPlayer) {
    if (!runtime.missionEnvironment || !std::isfinite(request.amount) || request.amount <= 0 ||
        request.sourceKind > uint8_t(CScriptWorld::DamageSourceKind::Object) || request.hitPiece > 6 ||
        request.hitDirection > 3 ||
        (request.kind != 0 && request.kind != 1 && request.kind != 2 && request.kind != 4 &&
         request.kind != 8 && request.kind != 16))
        return false;
    const auto found = runtime.missionEnvironment->missionCharacters.find(request.handle);
    if (found == runtime.missionEnvironment->missionCharacters.end() || found->second.model != request.model)
        return false;
    hurtMissionCharacter(
        runtime, request.handle, request.amount, request.playerAttack, request.kind, request.weapon,
        {static_cast<CScriptWorld::DamageSourceKind>(request.sourceKind), request.sourceHandle},
        request.headHit, request.critical, true, creditLocalPlayer, request.hitPiece, request.hitDirection);
    return true;
}

namespace {

bool finitePowerPosition(const CVector& position) {
    return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
}

struct PowerPed {
    CPed* ambient = nullptr;
    CScriptWorld::Character* mission = nullptr;
    CMissionCombatState* combat = nullptr;

    bool alive() const { return ambient ? ambient->health > 0 : mission->alive && mission->health > 0; }
    float health() const { return ambient ? ambient->health : mission->health; }
    bool& bloodBurst() const { return ambient ? ambient->bloodBurst : combat->bloodBurst; }
    uint64_t& identity() const { return ambient ? ambient->speechIdentity : mission->speechIdentity; }
};

bool findPowerPed(CGame& runtime, bool mission, int32_t target, PowerPed& ped) {
    if (runtime.coopGuest || target < 0)
        return false;
    if (mission) {
        if (!runtime.missionEnvironment || target == 0)
            return false;
        const auto found = runtime.missionEnvironment->missionCharacters.find(target);
        if (found == runtime.missionEnvironment->missionCharacters.end() || found->second.removeFromWorld ||
            !std::isfinite(found->second.health))
            return false;
        ped.mission = &found->second;
        ped.combat = &runtime.missionCombat[target];
    } else {
        if (size_t(target) >= runtime.pedestrians.size())
            return false;
        auto& ambient = runtime.pedestrians[size_t(target)];
        if (ambient.scriptHandle >= 0 || !std::isfinite(ambient.health))
            return false;
        ped.ambient = &ambient;
    }
    return true;
}

bool ignitePowerPed(CGame& runtime, bool mission, int32_t target, const CVector& position, bool riderFire,
                    bool direct) {
    PowerPed ped;
    if (!finitePowerPosition(position) || !findPowerPed(runtime, mission, target, ped) || !ped.alive() ||
        ped.bloodBurst())
        return false;
    if (ped.mission && (ped.mission->damageProofs & 2u))
        return false;
    if (!ped.identity())
        ped.identity() = NewCharacterSpeechIdentity();
    const auto kind = mission ? ePowerFireTarget::MissionPed : ePowerFireTarget::AmbientPed;
    const auto existing = std::find_if(runtime.effects.begin(), runtime.effects.end(), [&](const auto& effect) {
        return effect.powerTargetKind == kind && effect.powerTarget == target &&
               effect.powerIdentity == ped.identity();
    });
    if (existing != runtime.effects.end()) {
        if (!direct)
            return false;
        existing->remaining = 8.0f;
        existing->riderFire = riderFire;
        existing->riderSpreadPending = riderFire;
        return true;
    }
    if (runtime.effects.size() >= 128)
        return false;
    CEffect fire;
    fire.kind = eParticleKind::Flame;
    fire.position = position;
    fire.position.z += .35f;
    fire.remaining = 8.0f;
    fire.radius = .75f;
    fire.damage = 60.0f;
    fire.nativeWeapon = 33;
    fire.riderFire = riderFire;
    fire.riderSpreadPending = riderFire && direct;
    fire.owner = -1;
    fire.powerTargetKind = kind;
    fire.powerTarget = target;
    fire.powerIdentity = ped.identity();
    runtime.effects.push_back(fire);
    return true;
}

}

bool IgnitePowerPed(CGame& runtime, bool mission, int32_t target, const CVector& position) {
    return ignitePowerPed(runtime, mission, target, position, false, true);
}

bool DamagePowerPed(CGame& runtime, bool mission, int32_t target, float damage, const CVector& position,
                    const CVector& source) {
    PowerPed ped;
    if (!std::isfinite(damage) || damage <= 0 || !finitePowerPosition(position) ||
        !finitePowerPosition(source) || !findPowerPed(runtime, mission, target, ped) || !ped.alive() ||
        ped.bloodBurst())
        return false;
    const float previousHealth = ped.health();
    const int32_t weapon = NativeFallWeapon(runtime.crime.vcs);
    if (mission)
        hurtMissionCharacter(runtime, target, damage, true, 8, weapon,
                             {CScriptWorld::DamageSourceKind::Character, 0});
    else
        hurtPed(runtime, size_t(target), damage, position, true, true, eCrime::Assault, nullptr, &source, true,
                false, weapon, 0, 0, 8);
    PowerPed updated;
    return findPowerPed(runtime, mission, target, updated) && updated.health() < previousHealth;
}

bool BurstPowerPed(CGame& runtime, bool mission, int32_t target, const CVector& position,
                   const CVector& source) {
    PowerPed ped;
    if (!finitePowerPosition(position) || !finitePowerPosition(source) ||
        !findPowerPed(runtime, mission, target, ped) || ped.bloodBurst())
        return false;
    const bool wasAlive = ped.alive();
    if (wasAlive) {
        const float lethalDamage = std::min(1.0e9f, std::max(100000.0f, ped.health() * 100.0f));
        if (!DamagePowerPed(runtime, mission, target, lethalDamage, position, source) ||
            !findPowerPed(runtime, mission, target, ped) || ped.alive())
            return false;
    }
    ped.bloodBurst() = true;
    auto& dismemberment = ped.ambient ? ped.ambient->dismemberment : ped.combat->dismemberment;
    const uint8_t addedParts = VcsDismemberment::AllParts & ~dismemberment.removedMask;
    VcsDismemberment::record(dismemberment, addedParts, runtime.elapsed, position, &source);
    dismemberment.infectedBlood = false;
    dismemberment.modelId = ped.ambient ? int32_t(ped.ambient->stats.modelId) : ped.mission->model;
    if (ped.ambient) {
        ped.ambient->psychicControlled = false;
        ped.ambient->corpseBlood.suppressPool = false;
    } else {
        ped.combat->psychicControlled = false;
        ped.combat->corpseBlood.suppressPool = false;
        ped.mission->psychicControlled = false;
        ped.mission->dismemberedParts = dismemberment.removedMask;
    }
    const int speaker = mission ? int(runtime.pedestrians.size()) + target : target;
    if (wasAlive)
        QueueDismembermentScream(runtime, speaker, position, NativeFallWeapon(runtime.crime.vcs), 0,
                                          addedParts);
    for (float height : {.45f, .95f, 1.45f})
        EmitBloodImpact(runtime, {position.x, position.y, position.z + height}, 150.0f, &source, true);
    const auto kind = mission ? ePowerFireTarget::MissionPed : ePowerFireTarget::AmbientPed;
    for (auto& effect : runtime.effects)
        if (effect.powerTargetKind == kind && effect.powerTarget == target &&
            effect.powerIdentity == ped.identity())
            effect.remaining = 0;
    return true;
}

bool IgnitePowerVehicle(CGame& runtime, size_t slot) {
    if (runtime.coopGuest || slot >= runtime.vehicles.size())
        return false;
    auto& vehicle = runtime.vehicles[slot];
    if (!std::isfinite(vehicle.health) || vehicle.health <= 0 || vehicle.wrecked || !vehicle.canBeDamaged ||
        (vehicle.damageProofs & 2u) || vehicle.water.immersion > .1f)
        return false;
    if (runtime.coopConnected && !runtime.coopFriendlyFire && vehicle.coopControlled)
        return false;
    const float damage = std::max(0.0f, vehicle.health - 245.0f);
    if (damage > 0)
        revcsDamageVehicle(runtime, slot, damage, 2, 33,
                                       {CScriptWorld::DamageSourceKind::Character, 0});
    if (vehicle.health >= 250.0f)
        return false;
    vehicle.engineFireSpent = false;
    return true;
}

bool WreckGameVehicle(CGame& runtime, const std::vector<CTrafficActor>& vehicles, size_t slot) {
    if (slot >= vehicles.size() || slot >= runtime.vehicles.size())
        return false;
    auto& vehicle = runtime.vehicles[slot];
    if (vehicle.charred)
        return false;
    // # Commit destruction before applying radial damage; chain reactions must never detonate this same vehicle again on the following frame.
    vehicle.health = 0;
    vehicle.wrecked = true;
    vehicle.charred = true;
    vehicle.engineOn = false;
    vehicle.aiActive = false;
    vehicle.hasDriver = false;
    vehicle.missionDriver = false;
    vehicle.headlightsOn = false;
    vehicle.braking = false;
    vehicle.siren = false;
    vehicle.taxiLight = false;
    vehicle.throttle = 0;
    vehicle.alarmMilliseconds = 0;
    vehicle.engineFireTime = 0;
    vehicle.engineFireSpent = true;
    vehicle.visiblyDamaged = true;
    VcsVehicleTyres::wreck(vehicle.nativeDefinition, vehicle.tyreStatus);
    vehicle.tyres.pendingBursts = vehicle.tyres.pendingForces = 0;
    if (!vehicle.nativeDefinition.twoWheels()) {
        vehicle.doorDamage.fill(1);
        vehicle.panelDamage.fill(2);
        vehicle.panelDamage[4] = 3;
        vehicle.lightDamage.fill(1);
    }
    if (acceptsVehicleBlastImpulse(runtime, vehicle))
        applyVehicleBlastImpulse(vehicle, 0, 0, 6.5f);
    for (auto& effect : runtime.effects)
        if (effect.vehicle == int(slot)) {
            effect.remaining = 0;
            effect.vehicle = -1;
        }
    // # The native bike explosion paths do not directly start the persistent attached vehicle fire that automobile explosions create.
    vehicle.burning = vehicle.water.immersion <= .1f && !vehicle.nativeDefinition.twoWheels();
    if (vehicle.burning) {
        CEffect fire;
        fire.position = vehicles[slot].position;
        fire.position.z += .4f;
        fire.kind = eParticleKind::Flame;
        fire.vehicle = int(slot);
        fire.vehicleFireSource =
            vehicle.delayedExplosionTime >= 0 ? vehicle.delayedExplosionSource : vehicle.fireSource;
        fire.remaining = 10;
        fire.radius = 1.2f;
        fire.damage = 7;
        fire.owner = INT32_MAX;
        runtime.effects.push_back(fire);
    }
    if (runtime.missionEnvironment) {
        auto& world = *runtime.missionEnvironment;
        const auto found = world.missionVehicles.find(vehicle.scriptHandle);
        if (found != world.missionVehicles.end()) {
            auto& car = found->second;
            car.health = 0;
            car.healthChangedByScript = true;
            car.alive = false;
            car.wrecked = true;
            car.scriptStatus = 5;
            car.engineOn = false;
            car.drivingToTarget = false;
            car.aiActive = false;
            car.siren = false;
            car.taxiLight = false;
            car.alarmMilliseconds = 0;
            car.visiblyDamaged = true;
            car.doorDamage = vehicle.doorDamage;
            car.panelDamage = vehicle.panelDamage;
            car.lightDamage = vehicle.lightDamage;
            car.tyreStatus = vehicle.tyreStatus;
            ClearVehicleBomb(car);
        }
        for (auto& entry : world.missionCharacters) {
            auto& ped = entry.second;
            if (vehicle.scriptHandle >= 0 && ped.vehicle == vehicle.scriptHandle && !ped.attached) {
                ped.health = 0;
                ped.alive = false;
                ped.walkingToTarget = false;
            }
        }
        if (int(slot) == runtime.occupiedVehicle) {
            runtime.health = 0;
            world.health = 0;
        }
        if (vehicle.scriptHandle >= 0 && world.remoteVehicle == vehicle.scriptHandle)
            world.remoteVehicle = -1;
    } else if (int(slot) == runtime.occupiedVehicle)
        runtime.health = 0;
    return true;
}

bool WreckMissionVehicleWithoutExplosion(CGame& runtime, const std::vector<CTrafficActor>& vehicles,
                                         int32_t handle) {
    if (!runtime.missionEnvironment)
        return false;
    auto& world = *runtime.missionEnvironment;
    const auto found = world.missionVehicles.find(handle);
    if (found == world.missionVehicles.end())
        return false;
    const int32_t index = found->second.spawnedSlot;
    if (index >= 0 && size_t(index) < runtime.vehicles.size() && size_t(index) < vehicles.size() &&
        runtime.vehicles[size_t(index)].scriptHandle == handle) {
        if (runtime.vehicles[size_t(index)].charred)
            return true;
        return WreckGameVehicle(runtime, vehicles, size_t(index));
    }
    if (world.inVehicle && world.occupiedMissionVehicle == handle)
        runtime.health = world.health = 0;
    return true;
}

static float blastFactor(const CVector& origin, const CVector& target, float radius) {
    const float distance = separation(origin, target);
    return distance < radius ? std::min(1.0f, 2.0f * (1 - distance / radius)) : 0.0f;
}

static void blastLiveVehicles(CGame& runtime, const std::vector<CTrafficActor>& cars, const CVector& position,
                              const CExplosionProfile& profile, const CScriptWorld::DamageSource& source,
                              bool playerAttack) {
    for (size_t index = 0; index < cars.size() && index < runtime.vehicles.size(); ++index) {
        auto& vehicle = runtime.vehicles[index];
        const float amount = blastFactor(position, cars[index].position, profile.radius);
        if (playerAttack && runtime.coopConnected && !runtime.coopFriendlyFire && vehicle.coopControlled)
            continue;
        if (amount <= 0)
            continue;
        // # The blast moves the physical vehicle independently of whether its health accepts explosion damage.
        if (acceptsVehicleBlastImpulse(runtime, vehicle)) {
            const auto& at = cars[index].position;
            const float distance = std::max(.01f, separation(position, at));
            const float impulse = profile.force * amount * (50.0f / 1400.0f) / distance;
            const float yaw = cars[index].yaw * .0174532925199433f;
            const float dx = (at.x - position.x) * impulse, dy = (at.y - position.y) * impulse;
            applyVehicleBlastImpulse(vehicle, std::cos(yaw) * dx + std::sin(yaw) * dy,
                                     -std::sin(yaw) * dx + std::cos(yaw) * dy,
                                     std::max(0.0f, at.z - position.z) * impulse);
        }
        revcsDamageVehicle(runtime, index, 1100 * amount, 4, profile.weapon, source);
    }
}

void DetonateGameVehicle(CGame& runtime, const CWorld* native, const std::vector<CTrafficActor>& vehicles,
                         const std::vector<CTrafficActor>& pedestrians, const CVector& player, size_t slot) {
    if (slot >= runtime.vehicles.size())
        return;
    const auto source = ResolveVehicleFireSource(runtime, runtime.vehicles[slot].delayedExplosionTime >= 0
                                                              ? runtime.vehicles[slot].delayedExplosionSource
                                                              : runtime.vehicles[slot].fireSource);
    if (!WreckGameVehicle(runtime, vehicles, slot))
        return;
    const auto& vehicle = runtime.vehicles[slot];
    const auto& position = vehicles[slot].position;
    CScriptWorld::ScriptExplosion explosion;
    const auto& definition = vehicle.nativeDefinition;
    explosion.type = definition.twoWheels()                       ? 3
                     : definition.domain == eVehicleDomain::Water ? 5
                     : definition.domain == eVehicleDomain::Air   ? 6
                                                                  : 3;
    explosion.position = {position.x, position.y, position.z};
    explosion.active = true;
    explosion.source = source;
    std::string error;
    if (!native && runtime.missionEnvironment)
        native = runtime.missionEnvironment->objectWorld;
    if (native && runtime.missionEnvironment)
        CreateGameExplosion(runtime, *native, vehicles, pedestrians, player, explosion, error, slot);
    else if (runtime.missionEnvironment && runtime.missionEnvironment->createScriptExplosion)
        runtime.missionEnvironment->createScriptExplosion(explosion, error);
    else {
        CExplosionProfile profile;
        if (ExplosionProfile(explosion.type, profile)) {
            profile.weapon = NativeExplosionWeapon(runtime.crime.vcs);
            blastLiveVehicles(runtime, vehicles, position, profile, source,
                              localPlayerVehicleAttacker(runtime, source));
        }
        for (int index = 0; index < 28; ++index) {
            const float angle = randomUnit(runtime) * 6.28318530718f, speed = 1 + randomUnit(runtime) * 5;
            particle(runtime, index < 12 ? eParticleKind::Explosion : eParticleKind::Smoke, position,
                     {std::cos(angle) * speed, std::sin(angle) * speed, 1 + randomUnit(runtime) * 3},
                     index < 12 ? .5f : .35f, index < 12 ? .35f : 2.5f);
        }
        sound(runtime, eSound::Explosion, position);
    }
}

bool CreateGameExplosion(CGame& runtime, const CWorld& native, const std::vector<CTrafficActor>& cars,
                         const std::vector<CTrafficActor>& actors, const CVector& player,
                         CScriptWorld::ScriptExplosion& explosion, std::string& error,
                         size_t sourceVehicleSlot) {
    CExplosionProfile profile;
    if (!runtime.missionEnvironment || !ExplosionProfile(explosion.type, profile)) {
        error = "Native explosion requires an attached script world and valid type.";
        return false;
    }
    const auto& p = explosion.position;
    if (!std::all_of(p.begin(), p.end(), [](float v) { return std::isfinite(v); })) {
        error = "Native explosion coordinates are non-finite.";
        return false;
    }
    auto& world = *runtime.missionEnvironment;
    const CVector position{p[0], p[1], p[2]};
    if (explosion.propBlast && explosion.pendingBlast) {
        // # Type 9 plays its presentation on creation. Only damage is delayed.
        std::vector<CScriptWorld::ScriptParticle> burst(6);
        const auto spread = [&] { return float(int(world.nextNativeRandom() & 255u) - 128); };
        for (auto& spark : burst) {
            spark.type = 40;
            spark.position = {p[0] + spread() * .02f, p[1] + spread() * .02f, p[2] + spread() * .04f};
        }
        std::string particleError;
        if (!world.createScriptParticles || !world.createScriptParticles(burst, particleError))
            for (const auto& spark : burst)
                particle(runtime, eParticleKind::Explosion,
                         {spark.position[0], spark.position[1], spark.position[2]}, {}, .55f, .4f);
        sound(runtime, eSound::Explosion, position);
        ShakeCameraAt(world, position, .4f);
        return true;
    }
    if (sourceVehicleSlot >= cars.size() || sourceVehicleSlot >= runtime.vehicles.size())
        sourceVehicleSlot = SIZE_MAX;
    const bool physicalSourceExplicit = sourceVehicleSlot != SIZE_MAX;
    if (sourceVehicleSlot == SIZE_MAX && explosion.source.kind == CScriptWorld::DamageSourceKind::Vehicle &&
        explosion.source.handle >= 0) {
        const auto source = world.missionVehicles.find(explosion.source.handle);
        if (source != world.missionVehicles.end() && !source->second.deleted &&
            source->second.spawnedSlot >= 0) {
            const size_t slot = size_t(source->second.spawnedSlot);
            if (slot < cars.size() && slot < runtime.vehicles.size() &&
                runtime.vehicles[slot].scriptHandle == explosion.source.handle)
                sourceVehicleSlot = slot;
        }
    }
    // A wreck can be credited to a player or another actor. Its event type
    // still identifies the vehicle blast, including a motorcycle wreck.
    const bool vehicleBlast = explosion.type >= 3 && explosion.type <= 6;
    if (!physicalSourceExplicit && vehicleBlast &&
        explosion.source.kind == CScriptWorld::DamageSourceKind::Vehicle && explosion.source.handle >= 0) {
        const auto source = world.missionVehicles.find(explosion.source.handle);
        if (source != world.missionVehicles.end()) {
            auto& car = source->second;
            car.health = 0;
            car.healthChangedByScript = true;
            car.alive = false;
            car.wrecked = true;
            car.scriptStatus = 5;
            car.engineOn = false;
            car.drivingToTarget = false;
            car.aiActive = false;
            car.siren = false;
            car.taxiLight = false;
            car.alarmMilliseconds = 0;
            ClearVehicleBomb(car);
            for (auto& entry : world.missionCharacters)
                if (entry.second.vehicle == explosion.source.handle && !entry.second.attached) {
                    entry.second.health = 0;
                    entry.second.alive = false;
                    entry.second.walkingToTarget = false;
                }
            if (world.inVehicle && world.occupiedMissionVehicle == explosion.source.handle)
                runtime.health = world.health = 0;
        }
        if (source != world.missionVehicles.end() && source->second.spawnedSlot >= 0) {
            const size_t slot = size_t(source->second.spawnedSlot);
            if (slot < runtime.vehicles.size() &&
                runtime.vehicles[slot].scriptHandle == explosion.source.handle)
                WreckGameVehicle(runtime, cars, slot);
        }
    }
    const bool playerAttack = localPlayerVehicleAttacker(runtime, explosion.source);
    const bool remotePlayer = runtime.coopConnected &&
                              explosion.source.kind == CScriptWorld::DamageSourceKind::Character &&
                              explosion.source.handle == -2;
    if (explosion.type == 1) {
        float ground = 0, water = 0;
        if (world.groundHeightAt && world.groundHeightAt({p[0], p[1], p[2] + 2}, ground)) {
            if (NativeWaterHeight(native, p[0], p[1], water) && ground < water && ground > water - 6) {
                explosion.active = false;
                return true;
            }
            int32_t slot = 0;
            while (slot < 40 && world.scriptFires.count(slot))
                ++slot;
            if (slot < 40) {
                CScriptWorld::ScriptFire fire;
                fire.position = {p[0], p[1], ground};
                fire.scriptOwned = false;
                fire.source = explosion.source;
                fire.endsAt = world.gameMilliseconds + 10000;
                fire.scale = .7f;
                world.scriptFires[slot] = fire;
            }
        }
    } else {
        const auto factor = [&](const CVector& point) { return blastFactor(position, point, profile.radius); };
        if (playerAttack && runtime.coopFriendlyFire && runtime.coopRemoteAlive && runtime.coopHitPlayer &&
            factor(runtime.coopRemotePosition) > 0) {
            CCoopPlayerHit hit;
            hit.kind = 4;
            hit.weapon = profile.weapon;
            hit.explosionType = explosion.type;
            if (++runtime.coopDamageSerial == 0)
                ++runtime.coopDamageSerial;
            hit.shot = runtime.coopDamageSerial;
            hit.targetLife = runtime.coopRemoteLife;
            hit.attackTime = runtime.elapsed;
            hit.origin = position;
            hit.impact = runtime.coopRemotePosition;
            runtime.coopHitPlayer(hit);
        }
        for (auto& entry : world.missionCharacters) {
            auto& character = entry.second;
            // 192AE4/219D50 exclude seated vehicle occupants from radial ped
            // damage. Authored entry/exit and exterior attachments are separate.
            const bool exiting = world.vcsCharacterExitingVehicle(entry.first);
            if (character.vehicle >= 0 && !character.attached && !exiting)
                continue;
            const float amount = factor({character.x, character.y, character.z});
            if (amount > 0)
                hurtMissionCharacter(runtime, entry.first, 250 * amount, playerAttack, 4, profile.weapon,
                                     explosion.source);
        }
        for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
            const float amount = factor(actors[index].position);
            if (amount > 0)
                hurtPed(runtime, index, 250 * amount, actors[index].position, playerAttack, true,
                        eCrime::Assault, nullptr, &position, true, false, profile.weapon, 0, 0, 4);
        }
        const float playerAmount = factor(player);
        if (playerAmount > 0 && (!world.inVehicle || world.playerVehicleTransition) &&
            runtime.inflictDamage(250 * playerAmount, 4, profile.weapon, true, 0, 0, playerAttack)) {
            world.health = runtime.health;
            world.armour = runtime.armour;
            world.playerLastWeaponDamage = profile.weapon;
            world.playerDamageSource = explosion.source;
        }
        blastLiveVehicles(runtime, cars, position, profile, explosion.source, playerAttack);
        for (auto& entry : world.missionVehicles) {
            auto& car = entry.second;
            if (car.spawnedSlot >= 0 && size_t(car.spawnedSlot) < runtime.vehicles.size())
                continue;
            const float amount = factor({car.x, car.y, car.z});
            const int32_t status = car.scriptStatus >= 0 ? car.scriptStatus
                                                         : (world.inVehicle && world.playerPassengerSeat < 0 &&
                                                                    world.occupiedMissionVehicle == entry.first
                                                                ? 0
                                                                : 3);
            const bool damageAdmitted =
                VcsVehicleWeaponDamageAdmitted(profile.weapon, status, car.health);
            const bool restricted = car.onlyDamagedByPlayer && !playerAttack && !remotePlayer && status != 0;
            if (amount <= 0 || car.deleted || car.health <= 0 || !car.canBeDamaged || restricted ||
                (car.damageProofs & 4u) || !damageAdmitted)
                continue;
            const float previousHealth = car.health;
            car.health = std::max(0.0f, car.health - vehicleWeaponHealthLoss(&world, status, 1100 * amount));
            car.healthChangedByScript = true;
            if (playerAttack && previousHealth > 0 && car.health <= 0)
                RegisterKillFrenzyDeath(runtime, car.model, profile.weapon, false, true);
            car.lastWeaponDamage = profile.weapon;
            car.lastDamageSource = explosion.source;
            if (car.health <= 0)
                car.alive = false;
        }
        ExplodeScriptObjects(world, position, profile.radius, profile.weapon, profile.force);
    }
    if (explosion.propBlast)
        return true;
    ShakeCameraAt(world, position, explosion.type == 1 ? .2f : .4f);
    const bool vehiclePresentation =
        explosion.type >= 3 && explosion.type <= 5 &&
        startVehicleExplosionPresentation(runtime, cars, position, explosion.type, sourceVehicleSlot);
    if (!vehiclePresentation)
        for (int index = 0; index < 28; ++index) {
            const float angle = randomUnit(runtime) * 6.28318530718f, speed = 1 + randomUnit(runtime) * 5;
            particle(runtime, index < 12 ? eParticleKind::Explosion : eParticleKind::Smoke, position,
                     {std::cos(angle) * speed, std::sin(angle) * speed, 1 + randomUnit(runtime) * 3},
                     index < 12 ? .5f : .35f, index < 12 ? .35f : 2.5f);
        }
    sound(runtime, eSound::Explosion, position);
    return true;
}

void DamageGamePed(CGame& runtime, size_t index, float damage, const CVector& position, bool playerAttack,
                   bool vehicleImpact, uint8_t hitDirection, const CVector* source) {
    if (index >= runtime.pedestrians.size() || !std::isfinite(damage))
        return;
    hurtPed(runtime, index, damage, position, playerAttack, true,
            vehicleImpact ? eCrime::Runover : eCrime::Assault, nullptr, source, !vehicleImpact, false,
            vehicleImpact ? NativeRunoverWeapon(runtime.crime.vcs) : -1, 0, hitDirection,
            vehicleImpact ? 8 : 16);
}

void DamageGamePedWithVehicle(CGame& runtime, size_t index, float damage, const CVector& position,
                              bool playerAttack, int32_t nativeWeapon, uint8_t hitDirection,
                              const CVector& source, uint8_t hitPiece) {
    if (index >= runtime.pedestrians.size() || !std::isfinite(damage) ||
        (nativeWeapon != NativeRammedWeapon(runtime.crime.vcs) &&
         nativeWeapon != NativeRunoverWeapon(runtime.crime.vcs)))
        return;
    hurtPed(runtime, index, damage, position, playerAttack, true, eCrime::Runover, nullptr, &source, false,
            hitPiece == 6, nativeWeapon, hitPiece, hitDirection, 8);
}

void DamageGamePedWithMelee(CGame& runtime, size_t index, float damage, const CVector& position,
                            const CWeaponDefinition& weapon, const CVector& source, bool penance) {
    if (index >= runtime.pedestrians.size() || !std::isfinite(damage) || weapon.fireType != 0)
        return;
    hurtPed(runtime, index, damage, position, true, !penance, eCrime::Assault, &weapon, &source, true, false,
            weapon.nativeId, 0, 0, 16, 0, -1, false, nullptr,
            penance ? PedHitVoice::Suppressed : PedHitVoice::Normal);
}

bool BlowUpMissionVehicle(CGame& runtime, const std::vector<CTrafficActor>& vehicles,
                          const std::vector<CTrafficActor>& pedestrians, int32_t handle) {
    if (!runtime.missionEnvironment)
        return false;
    auto& environment = *runtime.missionEnvironment;
    const auto found = environment.missionVehicles.find(handle);
    if (found == environment.missionVehicles.end() || found->second.deleted || !found->second.canBeDamaged)
        return false;
    auto& scripted = found->second;
    const int32_t slot = scripted.spawnedSlot;
    const bool spawned = slot >= 0 && size_t(slot) < vehicles.size() &&
                         size_t(slot) < runtime.vehicles.size() &&
                         runtime.vehicles[size_t(slot)].scriptHandle == handle;
    const CVector position =
        spawned ? vehicles[size_t(slot)].position : CVector{scripted.x, scripted.y, scripted.z};
    if (scripted.wrecked)
        return true;
    if (spawned) {
        DetonateGameVehicle(runtime, nullptr, vehicles, pedestrians,
                            {environment.x, environment.y, environment.z}, size_t(slot));
    } else {
        scripted.health = 0;
        scripted.alive = false;
        scripted.healthChangedByScript = true;
        scripted.wrecked = true;
        scripted.scriptStatus = 5;
        scripted.engineOn = false;
        scripted.drivingToTarget = false;
        scripted.aiActive = false;
        scripted.siren = false;
        scripted.taxiLight = false;
        ClearVehicleBomb(scripted);
        for (auto& entry : environment.missionCharacters)
            if (entry.second.vehicle == handle && !entry.second.attached) {
                entry.second.health = 0;
                entry.second.alive = false;
            }
        if (environment.inVehicle && environment.occupiedMissionVehicle == handle)
            runtime.health = environment.health = 0;
        std::string error;
        const int nativeType = environment.vehicleNativeType ? environment.vehicleNativeType(handle) : -1;
        const int handlingClass =
            environment.vehicleHandlingClass ? environment.vehicleHandlingClass(handle) : -1;
        const int explosionType = VehicleExplosionType(runtime.crime.vcs, nativeType, handlingClass);
        AddScriptExplosion(environment, explosionType, {position.x, position.y, position.z}, error,
                           {CScriptWorld::DamageSourceKind::Vehicle, handle});
    }
    return true;
}

bool ExplodeMissionCharacterHead(CGame& runtime, int32_t handle) {
    if (!runtime.missionEnvironment)
        return false;
    const auto found = runtime.missionEnvironment->missionCharacters.find(handle);
    if (found == runtime.missionEnvironment->missionCharacters.end())
        return false;
    const float before = found->second.health;
    // # Native 0x416548 passes source=null, weapon30, body part6 and 1000 damage to InflictDamage. Keep the ordinary armour/proof pipeline.
    hurtMissionCharacter(runtime, handle, 1000.0f, false, 1, 30);
    const auto& ped = found->second;
    if (ped.health < before && ped.bleeding) {
        CVector point{ped.x, ped.y, ped.z + 1.6f};
        const auto combat = runtime.missionCombat.find(handle);
        if (combat != runtime.missionCombat.end() && combat->second.anchorsValid)
            point = combat->second.head;
        EmitBloodImpact(runtime, point, 100, nullptr, true);
    }
    return true;
}

int32_t CountReturnableWeapons(const CGame& runtime) {
    std::array<bool, 10> slots{};
    for (size_t index = 0; index < runtime.confiscatedWeapons.size() && index < runtime.weapons.size();
         ++index) {
        const auto& saved = runtime.confiscatedWeapons[index];
        const auto& weapon = runtime.weapons[index];
        if (saved.owned && saved.ammunition > 0 && weapon.nativeId > 0 && weapon.slot >= 0 &&
            weapon.slot < int(slots.size()))
            slots[size_t(weapon.slot)] = true;
    }
    return int32_t(std::count(slots.begin(), slots.end(), true));
}

bool ReturnPlayerWeapons(CGame& runtime) {
    if (runtime.missionEnvironment) {
        std::string error;
        if (!ApplyMissionWeapons(runtime, *runtime.missionEnvironment, error))
            return false;
    }
    std::array<size_t, 10> savedSlots{};
    savedSlots.fill(SIZE_MAX);
    for (size_t index = 0; index < runtime.confiscatedWeapons.size() && index < runtime.weapons.size();
         ++index) {
        const auto& saved = runtime.confiscatedWeapons[index];
        const auto& weapon = runtime.weapons[index];
        if (saved.owned && saved.ammunition > 0 && weapon.nativeId > 0 && weapon.slot >= 0 &&
            weapon.slot < int(savedSlots.size()))
            savedSlots[size_t(weapon.slot)] = index;
    }
    for (size_t index : savedSlots) {
        if (index == SIZE_MAX)
            continue;
        const int ammunition = runtime.confiscatedWeapons[index].ammunition;
        for (size_t current = 0; current < runtime.inventory.size() && current < runtime.weapons.size();
             ++current)
            if (current != index && runtime.weapons[current].slot == runtime.weapons[index].slot)
                runtime.inventory[current] = {};
        if (!GiveWeapon(runtime, index, ammunition, false))
            return false;
    }
    runtime.confiscatedWeapons.clear();
    runtime.weaponBuybackAvailable = false;
    if (runtime.equippedWeapon >= runtime.inventory.size() || !runtime.inventory[runtime.equippedWeapon].owned)
        runtime.equippedWeapon = 0;
    if (runtime.missionEnvironment)
        CaptureMissionWeapons(runtime, *runtime.missionEnvironment);
    return true;
}

bool GiveWeapon(CGame& runtime, size_t weapon, int ammunition, bool equip) {
    if (weapon >= runtime.weapons.size() || ammunition < 0)
        return false;
    UpdateBetaWeaponGrants(runtime);
    UpdateKillFrenzyGrant(runtime);
    if (runtime.killFrenzy.grant.enabled &&
        runtime.killFrenzy.grant.nativeWeapon == runtime.weapons[weapon].nativeId)
        runtime.killFrenzy.grant.externalGrant = true;
    for (auto& grant : runtime.betaWeapons)
        if (grant.enabled && grant.nativeWeapon == runtime.weapons[weapon].nativeId)
            grant.externalGrant = true;
    runtime.inventory.resize(runtime.weapons.size());
    auto& inventory = runtime.inventory[weapon];
    inventory.owned = true;
    inventory.ammunition =
        int(std::min(int64_t(9999), int64_t(inventory.ammunition) + ammunition));
    if (!inventory.magazine)
        inventory.magazine = std::min(runtime.weapons[weapon].clipSize, inventory.ammunition);
    if (equip)
        runtime.equippedWeapon = weapon;
    return true;
}

bool PlayerAimingDriveBy(const CGame& runtime) {
    const auto* world = runtime.missionEnvironment;
    return world && world->playerCanDoDriveBy && runtime.occupiedVehicle >= 0 &&
           runtime.vehicleAction == eVehicleAction::None && runtime.playerVehicleSeat >= 0 &&
           runtime.manualAimActive && runtime.manualAimMode == 11 &&
           runtime.equippedWeapon < runtime.weapons.size() &&
           PlayerSeatedDriveByVehicle(*world, runtime.weapons[runtime.equippedWeapon].nativeId);
}

static bool PlayerWeaponInputAllowed(const CGame& runtime) {
    if (runtime.weapons.empty() || !runtime.playerControl || runtime.paused || runtime.pauseMenu ||
        runtime.health <= 0 || runtime.busted || runtime.playerRestart.active() || runtime.playerWater.active ||
        runtime.vehicleAction != eVehicleAction::None)
        return false;
    const auto* world = runtime.missionEnvironment;
    return !world ||
           (world->control && !world->cutscene.playing && !world->playerCutsceneSafe &&
            !world->playerWalkTask.active && world->playerVehicleEntryTarget < 0 && world->remoteVehicle < 0 &&
            world->remoteControl.vehicle < 0 && !world->mobilePhones.count(0));
}

size_t PlayerDriveByWeapon(const CGame& runtime) {
    if (runtime.occupiedVehicle < 0 || size_t(runtime.occupiedVehicle) >= runtime.vehicles.size() ||
        !PlayerWeaponInputAllowed(runtime) || runtime.manualAimActive || runtime.freeAimActive ||
        runtime.playerMelee.active || runtime.playerReaction.active() || runtime.killFrenzy.active() ||
        PlayerBulletReactionActive(runtime))
        return SIZE_MAX;
    const auto* world = runtime.missionEnvironment;
    if (world && (!world->playerCanDoDriveBy || world->playerVehicleTransition || world->playerArrested ||
                  world->manualAim.forced || world->manualAim.seatedActive ||
                  world->playerAttachedVehicle >= 0 || world->clearPlayerWeaponsRequested ||
                  world->weaponInventoryChanged || world->weaponSelectionRequested))
        return SIZE_MAX;
    const auto& vehicle = runtime.vehicles[size_t(runtime.occupiedVehicle)];
    const auto& model = vehicle.nativeDefinition;
    if (vehicle.wrecked || vehicle.charred || vehicle.health <= 0 || model.domain != eVehicleDomain::Road ||
        model.bicycle())
        return SIZE_MAX;

    // # Both games use four consecutive SMGs. Leave the on-foot selection alone.
    const int first = 24;
    const auto eligible = [&](size_t index) {
        if (index >= runtime.weapons.size() || index >= runtime.inventory.size())
            return false;
        const auto& weapon = runtime.weapons[index];
        const auto& stock = runtime.inventory[index];
        return weapon.nativeId >= first && weapon.nativeId < first + 4 && weapon.fireType == 1 &&
               weapon.clipSize > 0 && weapon.range > 0 && std::isfinite(weapon.range) && stock.owned &&
               stock.ammunition > 0;
    };
    if (eligible(runtime.equippedWeapon))
        return runtime.equippedWeapon;
    for (size_t index = 0; index < runtime.weapons.size(); ++index)
        if (eligible(index))
            return index;
    return SIZE_MAX;
}

static CVector DriveByMuzzle(const CGame& runtime, const CTrafficActor& actor) {
    const auto& car = runtime.vehicles[size_t(runtime.occupiedVehicle)];
    const auto& model = car.nativeDefinition;
    const auto frame = VehicleMatrixProduct(
        VehicleRenderFrame(model, {actor.position.x, actor.position.y, actor.position.z}, actor.yaw,
                                    model.previewMinimumZ, car.suspension, car.bodyRoll - car.roadRoll,
                                    car.bodyPitch + car.roadPitch, false, nullptr, car.bikeVisualLean),
        model.previewRoot);
    const float side = float(runtime.driveBySide);
    const float width = model.motorcycle() ? .38f : car.halfWidth;
    auto seat =
        model.seatPosition(runtime.playerVehicleSeat < 0 ? 0u : unsigned(runtime.playerVehicleSeat) + 1u);
    if (runtime.playerMuzzleValid) {
        const auto& muzzle = runtime.playerMuzzle;
        const auto point = VehicleInversePoint(frame, {muzzle.x, muzzle.y, muzzle.z});
        if (point[0] * side >= width - .15f && point[0] * side < width + 1.f &&
            std::fabs(point[1] - seat[1]) < 1.f && std::fabs(point[2] - seat[2]) < 1.2f)
            return muzzle;
    }
    // # The first shot can arrive before the animated arm reaches the window.
    seat[0] = side * (width + .12f);
    seat[2] += .45f;
    const auto point = VehicleTransformPoint(frame, seat);
    return {point[0], point[1], point[2]};
}

bool CyclePlayerWeapon(CGame& runtime, int direction) {
    if (!PlayerWeaponInputAllowed(runtime) || runtime.occupiedVehicle >= 0 || runtime.playerReaction.active() ||
        runtime.playerMelee.active || runtime.killFrenzy.active())
        return false;
    auto* world = runtime.missionEnvironment;
    if (world && (world->playerAttachedVehicle >= 0 || world->clearPlayerWeaponsRequested ||
                  world->weaponInventoryChanged || world->weaponSelectionRequested || world->manualAim.forced))
        return false;
    const auto selectable = [&](size_t index) {
        const auto& weapon = runtime.weapons[index];
        if (weapon.nativeId == 0 || (index == 0 && weapon.nativeId < 0))
            return true;
        if (index == runtime.riderWeapon.index)
            return true;
        if (index >= runtime.inventory.size() || !runtime.inventory[index].owned)
            return false;
        return weapon.fireType == 0 || weapon.nativeId == (36) ||
               runtime.inventory[index].ammunition > 0;
    };
    const auto before = [&](size_t first, size_t second) {
        const auto& a = runtime.weapons[first];
        const auto& b = runtime.weapons[second];
        if (a.slot != b.slot)
            return a.slot < b.slot;
        if (a.nativeId != b.nativeId)
            return a.nativeId < b.nativeId;
        return first < second;
    };
    size_t first = SIZE_MAX, last = SIZE_MAX, next = SIZE_MAX, previous = SIZE_MAX;
    for (size_t index = 0; index < runtime.weapons.size(); ++index) {
        if (!selectable(index))
            continue;
        if (first == SIZE_MAX || before(index, first))
            first = index;
        if (last == SIZE_MAX || before(last, index))
            last = index;
        if (runtime.equippedWeapon < runtime.weapons.size() && before(runtime.equippedWeapon, index) &&
            (next == SIZE_MAX || before(index, next)))
            next = index;
        if (runtime.equippedWeapon < runtime.weapons.size() && before(index, runtime.equippedWeapon) &&
            (previous == SIZE_MAX || before(previous, index)))
            previous = index;
    }
    if (direction < 0)
        next = previous == SIZE_MAX ? last : previous;
    else if (next == SIZE_MAX)
        next = first;
    if (next == SIZE_MAX || next == runtime.equippedWeapon)
        return false;
    if (runtime.equippedWeapon < runtime.inventory.size())
        runtime.heldWeaponInventory().reloading = 0;
    if (runtime.playerReloadWeapon == runtime.equippedWeapon) {
        runtime.playerReloadWeapon = SIZE_MAX;
        runtime.playerReloadClipSeconds = runtime.playerReloadElapsed = 0.0f;
    }
    if (next == runtime.riderWeapon.index)
        runtime.riderWeapon.previous =
            runtime.equippedWeapon < runtime.weapons.size() ? runtime.equippedWeapon : 0;
    runtime.equippedWeapon = next;
    runtime.playerCrouchPose = {};
    ClearGameTarget(runtime);
    runtime.freeAimActive = false;
    runtime.manualAimActive = false;
    runtime.manualAimMode = 0;
    runtime.equalizerScope = false;
    runtime.equalizerScopeHeld = false;
    runtime.combatControlWeapon = -1;
    runtime.playerMuzzleValid = false;
    if (world) {
        // # The first switch after a call or vehicle exit takes precedence over auto-restore.
        world->playerSavedWeapon = 48;
        world->currentWeapon = std::max(0, runtime.weapons[runtime.persistentWeapon()].nativeId);
        world->manualAim = {};
        world->manualAim.resetRequested = runtime.crime.vcs;
    }
    return true;
}

size_t BetaWeaponIndex(const CGame& runtime, eBetaWeapon feature, bool vcs) {
    if (feature >= eBetaWeapon::Count)
        return SIZE_MAX;
    const int32_t nativeId = BetaWeaponId(feature);
    const char* expected = feature == eBetaWeapon::TearGas    ? "teargas"
                           : feature == eBetaWeapon::LandMine ? "landmine"
                                                              : "seamine";
    for (size_t index = 0; index < runtime.weapons.size(); ++index) {
        const auto& weapon = runtime.weapons[index];
        if (weapon.nativeId != nativeId || weapon.fireType != 2 || weapon.modelId < 0)
            continue;
        std::string name;
        for (unsigned char character : weapon.name)
            if (std::isalnum(character))
                name.push_back(char(std::tolower(character)));
        if (name == expected)
            return index;
    }
    return SIZE_MAX;
}

static int BetaAmmunition(const CGame& runtime, size_t index) {
    int64_t total = 0;
    if (index < runtime.inventory.size())
        total += std::max(0, runtime.inventory[index].ammunition);
    if (index < runtime.confiscatedWeapons.size())
        total += std::max(0, runtime.confiscatedWeapons[index].ammunition);
    return int(std::min<int64_t>(INT32_MAX, total));
}

static void UpdateKillFrenzyGrant(CGame& runtime) {
    auto& grant = runtime.killFrenzy.grant;
    if (!grant.enabled)
        return;
    const auto weapon = std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                                     [&](const auto& item) { return item.nativeId == grant.nativeWeapon; });
    const int ammunition =
        weapon == runtime.weapons.end() ? 0 : BetaAmmunition(runtime, size_t(weapon - runtime.weapons.begin()));
    if (ammunition < grant.observedAmmunition)
        grant.remainingGranted = std::max(0, grant.remainingGranted - (grant.observedAmmunition - ammunition));
    else if (ammunition > grant.observedAmmunition)
        grant.externalGrant = true;
    grant.remainingGranted = std::min(grant.remainingGranted, ammunition);
    grant.observedAmmunition = ammunition;
}

int32_t KillFrenzyRemainingMilliseconds(const CGame& runtime) {
    const auto& frenzy = runtime.killFrenzy;
    if (!frenzy.active() || !runtime.missionEnvironment)
        return 0;
    if (frenzy.timeLimitMilliseconds < 0)
        return -1;
    const uint32_t elapsed = runtime.missionEnvironment->gameMilliseconds - frenzy.startedAt;
    return elapsed >= uint32_t(frenzy.timeLimitMilliseconds) ? 0
                                                             : frenzy.timeLimitMilliseconds - int32_t(elapsed);
}

static void FinishKillFrenzy(CGame& runtime, uint16_t status) {
    auto& frenzy = runtime.killFrenzy;
    UpdateKillFrenzyGrant(runtime);
    auto& grant = frenzy.grant;
    if (grant.enabled) {
        const auto weapon = std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                                         [&](const auto& item) { return item.nativeId == grant.nativeWeapon; });
        if (weapon != runtime.weapons.end()) {
            const size_t index = size_t(weapon - runtime.weapons.begin());
            int remaining = grant.remainingGranted;
            const auto removeGrant = [&](std::vector<CWeaponInventory>& inventory) {
                if (index >= inventory.size())
                    return;
                auto& item = inventory[index];
                const int removed = std::min(remaining, std::max(0, item.ammunition));
                item.ammunition -= removed;
                remaining -= removed;
                item.magazine = std::min(item.magazine, std::max(0, item.ammunition));
                if (item.ammunition == 0 && !grant.originallyOwned && !grant.externalGrant)
                    item = {};
            };
            removeGrant(runtime.inventory);
            removeGrant(runtime.confiscatedWeapons);
            if (runtime.equippedWeapon == index) {
                for (size_t previous = 0;
                     previous < runtime.weapons.size() && previous < runtime.inventory.size(); ++previous)
                    if (runtime.weapons[previous].nativeId == grant.previousWeapon &&
                        runtime.inventory[previous].owned) {
                        runtime.equippedWeapon = previous;
                        break;
                    }
                if (runtime.equippedWeapon >= runtime.inventory.size() ||
                    !runtime.inventory[runtime.equippedWeapon].owned)
                    runtime.equippedWeapon = 0;
            }
        }
        grant = {};
    }
    frenzy.status = status;
    if (runtime.missionEnvironment) {
        runtime.missionEnvironment->killFrenzyStatus = status;
        CaptureMissionWeapons(runtime, *runtime.missionEnvironment);
    }
}

void CancelKillFrenzy(CGame& runtime) {
    if (runtime.killFrenzy.active() || runtime.killFrenzy.grant.enabled)
        FinishKillFrenzy(runtime, 3);
}

bool SetHeadshotRampageEnabled(CGame& runtime, bool enabled, std::string& error) {
    error.clear();
    if (!enabled && runtime.killFrenzy.custom)
        CancelKillFrenzy(runtime);
    runtime.killFrenzy.enabled = enabled;
    return true;
}

bool StartKillFrenzy(CGame& runtime, const std::string& text, int32_t nativeWeapon,
                     int32_t timeLimitMilliseconds, int32_t targetKills, const std::array<int32_t, 4>& models,
                     bool completedText, bool onlyHeadshots, bool custom, std::string& error) {
    error.clear();
    if (!runtime.missionEnvironment) {
        error = "The rampage requires a live game world.";
        return false;
    }
    if (custom && (!runtime.killFrenzy.enabled || !onlyHeadshots)) {
        error = "Enable the custom headshot-only challenge first.";
        return false;
    }
    if (custom && runtime.killFrenzy.active()) {
        error = "Finish or cancel the current rampage before starting another challenge.";
        return false;
    }
    if (custom && (runtime.missionEnvironment->cutscene.playing || !runtime.missionEnvironment->control ||
                   !runtime.playerControl)) {
        error = "Start the custom challenge after the cutscene or scripted player control ends.";
        return false;
    }
    if ((timeLimitMilliseconds <= 0 && timeLimitMilliseconds != -1) || timeLimitMilliseconds > 3600000 ||
        targetKills <= 0 || targetKills > 100000 || text.size() > 128) {
        error = "Rampage duration, target count or text exceeds the supported range.";
        return false;
    }
    const auto weapon = std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                                     [&](const auto& item) { return item.nativeId == nativeWeapon; });
    if (weapon == runtime.weapons.end() || (onlyHeadshots && (weapon->fireType != 1 || weapon->damage <= 0))) {
        error = "The rampage requires a loaded weapon; headshots require a firearm.";
        return false;
    }
    if (runtime.health <= 0 || runtime.busted || runtime.wastedActive ||
        runtime.missionEnvironment->health <= 0 || runtime.missionEnvironment->playerArrested) {
        error = "The player cannot start a rampage while incapacitated.";
        return false;
    }
    if (!ApplyMissionWeapons(runtime, *runtime.missionEnvironment, error))
        return false;
    CancelKillFrenzy(runtime);
    const size_t index = size_t(weapon - runtime.weapons.begin());
    const bool enabled = runtime.killFrenzy.enabled;
    runtime.killFrenzy = {};
    auto& frenzy = runtime.killFrenzy;
    frenzy.enabled = enabled;
    frenzy.custom = custom;
    frenzy.onlyHeadshots = onlyHeadshots;
    frenzy.completedText = completedText;
    frenzy.text = text;
    frenzy.models = models;
    frenzy.nativeWeapon = nativeWeapon;
    frenzy.timeLimitMilliseconds = timeLimitMilliseconds;
    frenzy.targetKills = targetKills;
    frenzy.startedAt = runtime.missionEnvironment->gameMilliseconds;
    auto& grant = frenzy.grant;
    grant.enabled = true;
    grant.nativeWeapon = nativeWeapon;
    grant.originallyOwned =
        (index < runtime.inventory.size() && runtime.inventory[index].owned) ||
        (index < runtime.confiscatedWeapons.size() && runtime.confiscatedWeapons[index].owned);
    grant.previousWeapon = runtime.persistentWeapon() < runtime.weapons.size()
                               ? runtime.weapons[runtime.persistentWeapon()].nativeId
                               : -1;
    grant.observedAmmunition = BetaAmmunition(runtime, index);
    const int before = grant.observedAmmunition;
    const int ammunition = custom ? int(std::clamp<int64_t>(int64_t(targetKills) * 8, 100, 9999)) : 9999;
    if (!GiveWeapon(runtime, index, ammunition)) {
        frenzy.grant = {};
        error = "The rampage weapon could not be equipped.";
        return false;
    }
    grant.externalGrant = false;
    grant.observedAmmunition = BetaAmmunition(runtime, index);
    grant.remainingGranted = std::max(0, grant.observedAmmunition - before);
    frenzy.status = 1;
    runtime.missionEnvironment->killFrenzyStatus = 1;
    CaptureMissionWeapons(runtime, *runtime.missionEnvironment);
    return true;
}

void UpdateKillFrenzy(CGame& runtime) {
    auto& frenzy = runtime.killFrenzy;
    if (frenzy.active()) {
        const bool incapacitated = !runtime.missionEnvironment || runtime.health <= 0 || runtime.busted ||
                                   runtime.wastedActive || runtime.missionEnvironment->health <= 0 ||
                                   runtime.missionEnvironment->playerArrested;
        if (incapacitated || KillFrenzyRemainingMilliseconds(runtime) == 0)
            frenzy.status = 3;
    }
    if (!frenzy.active() && frenzy.grant.enabled)
        FinishKillFrenzy(runtime, frenzy.status);
    else
        UpdateKillFrenzyGrant(runtime);
    if (runtime.missionEnvironment && frenzy.status)
        runtime.missionEnvironment->killFrenzyStatus = frenzy.status;
}

static void RegisterKillFrenzyDeath(CGame& runtime, int32_t model, int32_t nativeWeapon, bool headshot,
                                    bool vehicle) {
    auto& frenzy = runtime.killFrenzy;
    if (!frenzy.active())
        return;
    if (!runtime.missionEnvironment || runtime.health <= 0 || runtime.busted || runtime.wastedActive ||
        runtime.missionEnvironment->health <= 0 || runtime.missionEnvironment->playerArrested ||
        KillFrenzyRemainingMilliseconds(runtime) == 0)
        frenzy.status = 3;
    else if (KillFrenzyMatches(frenzy, model, nativeWeapon, headshot)) {
        ++frenzy.kills;
        if (frenzy.kills >= frenzy.targetKills)
            frenzy.status = 2;
    }
    if (runtime.missionEnvironment)
        runtime.missionEnvironment->killFrenzyStatus = frenzy.status;
    // # Inventory cleanup occurs after the shot consumes its round, not inside damage callbacks.
}

void UpdateBetaWeaponGrants(CGame& runtime) {
    for (auto& grant : runtime.betaWeapons) {
        if (!grant.enabled)
            continue;
        const auto weapon =
            std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                         [&](const auto& definition) { return definition.nativeId == grant.nativeWeapon; });
        const size_t index = size_t(weapon - runtime.weapons.begin());
        const int ammunition = weapon == runtime.weapons.end() ? 0 : BetaAmmunition(runtime, index);
        if (ammunition < grant.observedAmmunition)
            grant.remainingGranted =
                std::max(0, grant.remainingGranted - (grant.observedAmmunition - ammunition));
        else if (ammunition > grant.observedAmmunition)
            grant.externalGrant = true;
        grant.remainingGranted = std::min(grant.remainingGranted, ammunition);
        grant.observedAmmunition = ammunition;
    }
}

bool GiveBetaWeapon(CGame& runtime, eBetaWeapon feature, int ammunition, bool vcs, std::string& error) {
    error.clear();
    const size_t index = BetaWeaponIndex(runtime, feature, vcs);
    if (index == SIZE_MAX || !runtime.betaWeapons[size_t(feature)].enabled) {
        error = "Enable an available unused weapon first.";
        return false;
    }
    if (ammunition < 0 || ammunition > 9999) {
        error = "Ammunition must be between 0 and 9999.";
        return false;
    }
    if (runtime.missionEnvironment && !ApplyMissionWeapons(runtime, *runtime.missionEnvironment, error))
        return false;
    UpdateBetaWeaponGrants(runtime);
    auto& grant = runtime.betaWeapons[size_t(feature)];
    const int before = BetaAmmunition(runtime, index);
    const bool externalGrant = grant.externalGrant;
    if (!GiveWeapon(runtime, index, ammunition)) {
        error = "The unused weapon could not be equipped.";
        return false;
    }
    grant.externalGrant = externalGrant;
    const int after = BetaAmmunition(runtime, index);
    grant.remainingGranted += after - before;
    grant.observedAmmunition = after;
    if (runtime.missionEnvironment)
        CaptureMissionWeapons(runtime, *runtime.missionEnvironment);
    return true;
}

bool SetBetaWeaponEnabled(CGame& runtime, eBetaWeapon feature, bool enabled, bool vcs, std::string& error) {
    error.clear();
    if (feature >= eBetaWeapon::Count) {
        error = "Unknown unused weapon.";
        return false;
    }
    auto& grant = runtime.betaWeapons[size_t(feature)];
    if (enabled == grant.enabled)
        return true;
    const size_t index = BetaWeaponIndex(runtime, feature, vcs);
    if (enabled && index == SIZE_MAX) {
        error = "This weapon's VCS definition and model are not loaded.";
        return false;
    }
    if (runtime.missionEnvironment && !ApplyMissionWeapons(runtime, *runtime.missionEnvironment, error))
        return false;
    UpdateBetaWeaponGrants(runtime);
    if (enabled) {
        grant.enabled = true;
        grant.nativeWeapon = runtime.weapons[index].nativeId;
        grant.originallyOwned =
            (index < runtime.inventory.size() && runtime.inventory[index].owned) ||
            (index < runtime.confiscatedWeapons.size() && runtime.confiscatedWeapons[index].owned);
        grant.observedAmmunition = BetaAmmunition(runtime, index);
        grant.previousWeapon = runtime.persistentWeapon() < runtime.weapons.size()
                                   ? runtime.weapons[runtime.persistentWeapon()].nativeId
                                   : -1;
        if (GiveBetaWeapon(runtime, feature, 5, vcs, error))
            return true;
        grant = {};
        return false;
    }
    const auto weapon =
        std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                     [&](const auto& definition) { return definition.nativeId == grant.nativeWeapon; });
    if (weapon != runtime.weapons.end()) {
        const size_t current = size_t(weapon - runtime.weapons.begin());
        int remaining = grant.remainingGranted;
        const auto removeGrant = [&](std::vector<CWeaponInventory>& inventory) {
            if (current >= inventory.size())
                return;
            auto& entry = inventory[current];
            const int removed = std::min(remaining, std::max(0, entry.ammunition));
            entry.ammunition -= removed;
            remaining -= removed;
            entry.magazine = std::min(entry.magazine, std::max(0, entry.ammunition));
            if (entry.ammunition == 0 && !grant.originallyOwned && !grant.externalGrant)
                entry = {};
        };
        removeGrant(runtime.inventory);
        removeGrant(runtime.confiscatedWeapons);
        if (runtime.equippedWeapon == current &&
            (current >= runtime.inventory.size() || !runtime.inventory[current].owned)) {
            runtime.equippedWeapon = 0;
            for (size_t previous = 0; previous < runtime.weapons.size() && previous < runtime.inventory.size();
                 ++previous)
                if (runtime.weapons[previous].nativeId == grant.previousWeapon &&
                    runtime.inventory[previous].owned) {
                    runtime.equippedWeapon = previous;
                    break;
                }
        }
    }
    const uint8_t tag = uint8_t(size_t(feature) + 1);
    const auto removeTransient = [tag](auto& values) {
        values.erase(std::remove_if(values.begin(), values.end(),
                                    [tag](const auto& value) { return value.betaFeature == tag; }),
                     values.end());
    };
    removeTransient(runtime.projectiles);
    removeTransient(runtime.effects);
    removeTransient(runtime.particles);
    grant = {};
    if (runtime.missionEnvironment)
        CaptureMissionWeapons(runtime, *runtime.missionEnvironment);
    return true;
}

static float PlayerNativeReloadDuration(const CGame& runtime, const CWeaponDefinition& weapon) {
    const float timer = std::max(0.05f, weapon.reloadSeconds);
    if (weapon.animationGroup < 0 || !runtime.missionEnvironment ||
        !runtime.missionEnvironment->weaponAnimationDuration)
        return timer;
    const int32_t reloadAssociation = 216;
    const float clip =
        runtime.missionEnvironment->weaponAnimationDuration(weapon.animationGroup, reloadAssociation);
    return std::isfinite(clip) && clip > 0.05f ? std::max(clip, timer) : timer;
}

static void StartPlayerReload(CGame& runtime, size_t index) {
    if (index >= runtime.weapons.size() || index >= runtime.inventory.size())
        return;
    const bool held = index == runtime.equippedWeapon;
    const auto& weapon = runtime.weapons[index];
    auto& inventory = held ? runtime.heldWeaponInventory() : runtime.inventory[index];
    if (weapon.fireType && inventory.reloading <= 0 && inventory.magazine < weapon.clipSize &&
        inventory.ammunition > inventory.magazine) {
        const bool fastReload = runtime.missionEnvironment && runtime.missionEnvironment->playerFastReload;
        // # A missing crouch clip still uses the normal reload timer.
        if (held && !fastReload && !BeginCrouchReload(runtime, 0, runtime.playerCrouchPose, weapon))
            runtime.playerCrouchPose = {};
        const float duration = fastReload ? 0.0f : PlayerNativeReloadDuration(runtime, weapon);
        inventory.reloading = duration;
        if (held) {
            runtime.playerReloadWeapon = fastReload ? SIZE_MAX : index;
            runtime.playerReloadClipSeconds = duration;
            runtime.playerReloadElapsed = 0.0f;
        }
        if (fastReload)
            inventory.magazine = std::min(weapon.clipSize, inventory.ammunition);
        runtime.soundEvents.emplace_back(eSound::WeaponReload);
        runtime.soundEvents.back().weapon = int(index);
    }
}

void ReloadWeapon(CGame& runtime) {
    StartPlayerReload(runtime, runtime.equippedWeapon);
}
void SetGameWantedLevel(CGame& runtime, int wanted) {
    runtime.wanted = std::clamp(wanted, 0, 6);
    runtime.crime.events.clear();
    runtime.crime.setWantedLevel(runtime.wanted);
}
static void UpdateMissionCombat(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& actors,
                                const CVector& player, float dt,
                                const CVcsMountedGunRequest* mountedRequest = nullptr) {
    if (!runtime.missionEnvironment || runtime.coopGuest)
        return;
    auto& environment = *runtime.missionEnvironment;
    const bool vcs = world.paths.vcs;
    std::vector<CVcsMountedGunRequest> mountedRequests;
    std::set<int32_t> mountedCommands;
    if (!mountedRequest) {
        mountedRequests.swap(environment.mountedGunRequests);
        for (const auto& request : mountedRequests)
            mountedCommands.insert(request.character);
    }
    for (auto& entry : environment.missionCharacters) {
        const int32_t handle = entry.first;
        auto& character = entry.second;
        if (mountedRequest && mountedRequest->character != handle)
            continue;
        character.threatVisible = false;
        auto& combat = runtime.missionCombat[handle];
        // # Any early transition to a fall, a scripted animation or another task releases the gun pose.
        const auto previousRanged = combat.ranged;
        combat.ranged = {};
        combat.standingGunAnimation = false;
        combat.poseTargetValid = false;
        // # A script can take over the stance while the autonomous task is active. Its changed request or deadline relinquishes our ownership.
        if (combat.extendedAutoCrouch &&
            (!character.crouch.requested || character.crouch.deadline != combat.extendedAutoCrouchDeadline))
            combat.extendedAutoCrouch = false;
        struct AutoCrouchGuard {
            CScriptWorld::Character& character;
            CMissionCombatState& combat;
            uint32_t now;
            bool keep = false;
            ~AutoCrouchGuard() {
                if (!combat.extendedAutoCrouch || keep)
                    return;
                character.crouch.requested = false;
                ClearCrouch(character.crouch, now);
                combat.crouchPose = {};
                combat.extendedAutoCrouch = false;
                combat.extendedAutoCrouchDeadline = 0;
            }
        } autoCrouchGuard{character, combat, environment.gameMilliseconds};
        if (character.psychicControlled || combat.psychicControlled || combat.ragdoll.active ||
            (combat.ragdoll.requested && !combat.ragdoll.failed)) {
            combat.melee = {};
            combat.crouchPose = {};
            combat.contact.clear();
            character.movementSpeed = 0;
            continue;
        }
        if (PlayerReactionHoldsTarget(runtime.playerReaction, eReactionTargetKind::Mission, handle,
                                      uint32_t(character.model))) {
            combat.melee = {};
            character.movementSpeed = 0;
            continue;
        }
        combat.coughTime = std::max(0.0f, combat.coughTime - dt);
        const bool waterOwned = character.vehicle < 0 && !character.attached && !character.removeFromWorld &&
                                !character.networkControlled && !environment.cutscene.playing &&
                                !character.positionFrozen && character.collisionEnabled &&
                                !character.disableVerticalMovement;
        if (waterOwned) {
            float surface = 0;
            const CVector feet{character.x, character.y, character.z};
            const bool deep = CharacterInDeepWater(world, feet, surface, vcs);
            const float entryVelocity = combat.water.active || combat.verticalSpeed == 0
                                            ? combat.water.verticalSpeed
                                            : combat.verticalSpeed;
            if (!combat.water.active)
                combat.water.verticalSpeed = entryVelocity;
            CCharacterWaterBody body;
            if (deep) {
                float origin = 1.04f;
                if (environment.characterOriginOffset) {
                    float decoded = 0;
                    if (environment.characterOriginOffset(handle, decoded) && std::isfinite(decoded))
                        origin = decoded;
                }
                body = SamplePedWaterBody(world, uint32_t(character.model), feet, character.heading + 90,
                                          origin, surface);
            }
            const auto water = StepWaterCharacter(combat.water, character.z, surface, deep, false, false, true,
                                                  dt, runtime.crime.vcs, character.movementSpeed,
                                                  character.type, character.drownsInWater, false, false, &body,
                                                  character.alive && character.health > 0);
            if (combat.water.active) {
                const CVector previous{character.x, character.y, character.z};
                auto desired = previous;
                desired.z = water.height;
                const auto moved =
                    MoveGameCharacter(world, runtime, previous, desired, INT32_MAX, false, false, false);
                if (moved.clear) {
                    character.x = moved.position.x;
                    character.y = moved.position.y;
                    character.z = moved.position.z;
                }
                if (moved.blocked)
                    combat.water.verticalSpeed = 0;
                combat.verticalSpeed = 0;
                combat.grounded = false;
                combat.airborneTime = 0;
                combat.landingTime = 0;
                combat.fall = {};
                combat.melee = {};
                combat.crouchPose = {};
                if (!character.walkingToTarget || combat.water.drowning || !character.alive ||
                    character.health <= 0) {
                    character.movementSpeed = 0;
                    StepPedSurfaceSwimming(combat.water, 1, dt, runtime.reactionBindings, 0,
                                               character.alive && character.health > 0);
                }
                if (character.drownsInWater) {
                    hurtMissionCharacter(runtime, handle, water.damage, false, 0,
                                         NativeDrowningWeapon(runtime.crime.vcs));
                }
                if (water.entered) {
                    CSoundEvent splash(eSound::WaterSplash);
                    splash.position = {character.x, character.y, surface};
                    splash.positioned = true;
                    runtime.soundEvents.push_back(splash);
                }
                UpdateSwimmingParticles(runtime, combat.water, {character.x, character.y, character.z}, surface,
                                        character.heading + 90.0f, character.movementSpeed, entryVelocity, dt,
                                        water.entered, character.alive && character.health > 0);
            }
        } else if (character.vehicle >= 0 || character.attached || character.removeFromWorld ||
                   character.networkControlled) {
            StepWaterCharacter(combat.water, character.z, 0, false, false, false, true, dt, vcs);
        }
        if (character.behavior.leavingVehicleToDie) {
            combat.crouchPose = {};
            combat.melee = {};
            environment.characterTargets.erase(handle);
            continue;
        }
        if (character.health <= 0 || !character.alive) {
            if (!character.deathRecorded) {
                character.deathRecorded = true;
                character.deathStartedAt = environment.gameMilliseconds;
                character.animationStartedAt = character.deathStartedAt;
                character.animationId = 16;
                character.animationGroup = 0;
                character.animationBlend = 4;
                character.animationLoop = false;
            }
            character.alive = false;
            character.walkingToTarget = false;
            combat.crouchPose = {};
            combat.melee = {};
            environment.characterTargets.erase(handle);
            DropMissionCharacterPossessions(runtime, handle);
            continue;
        }
        if (environment.vcsPedFalls.count(handle)) {
            combat.crouchPose = {};
            combat.melee = {};
            character.movementSpeed = 0;
            continue;
        }
        if (MissionBulletReactionActive(runtime, handle)) {
            autoCrouchGuard.keep = !combat.bulletReaction.knockdown && combat.extendedAutoCrouch;
            combat.melee = {};
            if (combat.bulletReaction.knockdown) {
                combat.contact.clear();
                combat.crouchPose = {};
                character.movementSpeed = 0;
            }
            combat.cooldown = std::max(0.0f, combat.cooldown - dt);
            continue;
        }
        const auto selected =
            std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                         [&](const auto& weapon) { return weapon.nativeId == character.currentWeapon; });
        if (selected == runtime.weapons.end()) {
            if (combat.melee.active)
                CancelMelee(combat.melee);
            continue;
        }
        const auto& weapon = *selected;
        combat.weapon = size_t(selected - runtime.weapons.begin());
        combat.nativeWeapon = character.currentWeapon;
        const bool weaponCooling = combat.cooldown > 0;
        combat.cooldown =
            weapon.fireType && weaponCooling ? combat.cooldown - dt : std::max(0.0f, combat.cooldown - dt);
        bool meleeContactDue = false;
        bool meleeFinished = false;
        if (combat.melee.active) {
            if (combat.melee.weapon != combat.weapon || weapon.fireType != 0 || combat.water.active ||
                character.vehicle >= 0 || character.attached || character.positionFrozen)
                CancelMelee(combat.melee);
            else {
                const auto step = StepMeleeClock(combat.melee.elapsed, combat.melee.duration,
                                                 combat.melee.contactTime, combat.melee.contactApplied, dt);
                meleeContactDue = step.contact;
                meleeFinished = step.finished;
                if (step.finished)
                    combat.melee.active = false;
                character.walkingToTarget = false;
                character.movementSpeed = 0;
            }
        }
        int32_t* ammunition = nullptr;
        bool weaponOwned = false;
        const auto useInventory = [&](auto& inventory) {
            const auto slot = inventory.find(character.currentWeapon);
            if (slot != inventory.end()) {
                ammunition = &slot->second.ammunition;
                weaponOwned = slot->second.owned;
            }
        };
        useInventory(character.weapons);
        if (previousRanged.active && previousRanged.weapon == combat.weapon &&
            (previousRanged.reloading || previousRanged.reloadPending)) {
            combat.reloading -= dt;
        } else if (combat.reloading > 0) {
            combat.reloading = std::max(0.0f, combat.reloading - dt);
            if (combat.reloading <= 0 && ammunition)
                combat.magazine = std::min(weapon.clipSize, *ammunition);
        }
        if (!mountedRequest && mountedCommands.count(handle))
            continue;
        int32_t target = -1;
        bool acquiredThreat = false;
        const bool retaliatingFriendlySoldier =
            character.playerFriend && character.provokedByPlayer && TargetedPunchSoldier(world, character);
        bool objectTarget = !mountedRequest && character.objective == (0x00EB);
        bool vehicleTarget =
            mountedRequest ? mountedRequest->vehicle : character.objective == (0x00EC);
        const bool characterAttack =
            !mountedRequest && ((character.objective == 0x00E4 || character.objective == 0x00E5));
        const bool explicitAttack = characterAttack || objectTarget || vehicleTarget;
        const bool seatedDriveBy = (character.vehicle >= 0) &&
                                   character.behavior.canDoDriveBy && character.currentWeapon >= 24 &&
                                   character.currentWeapon <= 27;
        const bool waitingDriveBy =
            seatedDriveBy && (character.objective == 2 || character.objective == 0x00E3);
        const bool aimOnly = !mountedRequest && character.objective == (0x00F4);
        if (mountedRequest)
            target = mountedRequest->target;
        else if (explicitAttack || aimOnly) {
            target = character.objectiveTarget;
        } else if (character.heedThreats && character.searchThreats &&
                   (character.objective == 0 || waitingDriveBy ||
                    ((character.objective == 0x00E1 || character.objective == 0x00E2 ||
                            character.objective == 0x00EF)))) {
            const uint32_t mask = character.fearFlags;
            const float view = character.pedStat >= 0 ? float(character.behavior.statView) / 50.0f : 1.0f;
            float nearest = std::max(1.0f, 30.0f * environment.threatReactionRangeMultiplier * view);
            if ((!character.playerFriend || retaliatingFriendlySoldier) && !environment.everyoneIgnoresPlayer &&
                (runtime.health > 0 || runtime.coopRemoteAlive) &&
                (character.provokedByPlayer ||
                 ((mask & 1u) && !GangPlayerProtected(runtime, character.type)))) {
                const float distance = separation({character.x, character.y, character.z}, player);
                const bool scanAttachedGunner =
                    world.nativePsp && character.attached && !character.provokedByPlayer;
                if (!scanAttachedGunner || distance < nearest) {
                    target = 0;
                    nearest = distance;
                }
            }
            for (const auto& candidate : environment.missionCharacters) {
                if (candidate.first == handle || !candidate.second.alive || candidate.second.type < 0 ||
                    candidate.second.type >= 32 || !(mask & (1u << unsigned(candidate.second.type))))
                    continue;
                const float distance = separation({character.x, character.y, character.z},
                                                  {candidate.second.x, candidate.second.y, candidate.second.z});
                if (distance < nearest) {
                    nearest = distance;
                    target = candidate.first;
                }
            }
            acquiredThreat = target >= 0;
        }
        if (!mountedRequest && character.playerFriend && !retaliatingFriendlySoldier &&
            character.canFightInGroup && !explicitAttack && !aimOnly) {
            const auto selectedTarget = environment.playerTarget;
            if (selectedTarget.kind == CScriptWorld::TargetKind::Character &&
                selectedTarget.handle > (0) && selectedTarget.handle != handle) {
                target = selectedTarget.handle;
                acquiredThreat = false;
            }
        }
        if (!mountedRequest && !explicitAttack && !aimOnly && character.behavior.forcedThreat >= 0) {
            target = character.behavior.forcedThreat;
            acquiredThreat = false;
            objectTarget = false;
            vehicleTarget = character.behavior.forcedThreatIsVehicle;
        }
        if ((!mountedRequest && target == 0 && !objectTarget && !vehicleTarget) &&
            !MissionPedCanAttackPlayer(environment, handle, weapon.fireType == 0))
            target = -1;
        if (!mountedRequest &&
            ((character.waitState || (environment.vcsCharacterExitingVehicle(handle)) ||
             (character.vehicle >= 0 && !character.attached && !seatedDriveBy)) || character.stopShooting ||
             character.behavior.conversationPartner >= 0 || character.behavior.diveDeadline ||
             character.behavior.iceCreamVehicle >= 0 || combat.water.active || combat.coughTime > 0 ||
             (((character.playerFriend && !retaliatingFriendlySoldier) || character.leader >= 0) &&
              !character.canFightInGroup)))
            target = -1;
        bool remoteTarget = false;
        if (!mountedRequest && target == 0 && !objectTarget && !vehicleTarget && runtime.coopChooseTarget) {
            const bool police = (character.type == 6 || character.pedStats.name == "STAT_COP") &&
                                !explicitAttack && !character.provokedByPlayer;
            const int selectedPlayer =
                runtime.coopChooseTarget({character.x, character.y, character.z}, police);
            if (selectedPlayer < 0)
                target = -1;
            else
                remoteTarget = selectedPlayer == 1;
        }
        CVector destination;
        if (objectTarget && target >= 0) {
            const auto object = std::find_if(environment.objects.begin(), environment.objects.end(),
                                             [target](const auto& item) { return item.handle == target; });
            if (object == environment.objects.end() || object->damage.renderDamaged ||
                !object->damage.visible) {
                target = -1;
            } else {
                destination = {object->x, object->y, object->z};
                const auto model = world.collisionModels.find(uint32_t(object->model));
                if (model != world.collisionModels.end()) {
                    const auto& collision = model->second;
                    const std::array<float, 3> center{(collision.minimum.x + collision.maximum.x) * 0.5f,
                                                      (collision.minimum.y + collision.maximum.y) * 0.5f,
                                                      (collision.minimum.z + collision.maximum.z) * 0.5f};
                    const auto matrix = ScriptObjectMatrix(
                        object->x, object->y, object->z, object->rotationX, object->rotationY, object->heading);
                    destination.x =
                        matrix[12] + matrix[0] * center[0] + matrix[4] * center[1] + matrix[8] * center[2];
                    destination.y =
                        matrix[13] + matrix[1] * center[0] + matrix[5] * center[1] + matrix[9] * center[2];
                    destination.z =
                        matrix[14] + matrix[2] * center[0] + matrix[6] * center[1] + matrix[10] * center[2];
                }
            }
        } else if (vehicleTarget && target >= 0) {
            const auto vehicle = environment.missionVehicles.find(target);
            if (vehicle == environment.missionVehicles.end() || !vehicle->second.alive ||
                vehicle->second.deleted) {
                target = -1;
            } else {
                destination = {vehicle->second.x, vehicle->second.y, vehicle->second.z + 0.5f};
            }
        } else if (target == 0)
            destination = remoteTarget               ? chest(runtime.coopRemotePosition)
                          : runtime.playerTorsoValid ? runtime.playerTorso
                                                     : chest(player);
        else {
            const auto victim = environment.missionCharacters.find(target);
            if (victim == environment.missionCharacters.end() || !victim->second.alive)
                target = -1;
            else {
                const auto pose = runtime.missionCombat.find(target);
                if (victim->second.crouch.active &&
                    (pose == runtime.missionCombat.end() || !pose->second.anchorsValid))
                    target = -1;
                else
                    destination = pose != runtime.missionCombat.end() && pose->second.anchorsValid
                                      ? pose->second.torso
                                      : chest({victim->second.x, victim->second.y, victim->second.z});
            }
        }
        const auto origin = weapon.fireType != 0 && combat.muzzleValid
                                ? combat.muzzle
                                : chest({character.x, character.y, character.z});
        const bool clear =
            target >= 0 &&
            (weapon.fireType == 0 ? TraceMeleeScenery(world, origin, destination,
                                                      objectTarget && world.scriptEnvironment == &environment)
                                  : TraceNativeSegment(world, origin, destination)) >= .995f;
        character.threatVisible = target >= 0 && clear;
        bool canFire = target >= 0 && !aimOnly && clear && separation(origin, destination) <= weapon.range;
        if (weapon.fireType == 0 &&
            (character.vehicle >= 0 || character.attached || combat.water.active || character.positionFrozen))
            canFire = false;
        if (!mountedRequest && !seatedDriveBy && character.objective == 0 && acquiredThreat && canFire) {
            // # Retail processes the current objective before civilian threat AI assigns the next one. A following script update can cancel it.
            character.objective = 0x00E4;
            character.objectiveTarget = target;
            character.objectiveCompleted = false;
            character.attackStartedAt = environment.gameMilliseconds;
            character.walkingToTarget = false;
            environment.characterTargets.erase(handle);
            continue;
        }
        if (!mountedRequest && (explicitAttack) && character.attackStartedAt &&
            character.ceaseAttackDelay &&
            uint32_t(character.attackStartedAt + character.ceaseAttackDelay) < environment.gameMilliseconds) {
            character.objective = 0;
            character.objectiveCompleted = true;
            character.walkingToTarget = false;
            character.attackStartedAt = 0;
            character.threatVisible = false;
            environment.characterTargets.erase(handle);
            continue;
        }
        auto& attackTimers = character.attackTimers;
        const bool pspAttachedGun = world.nativePsp && !mountedRequest && character.attached &&
                                    characterAttack && weapon.fireType == 1 && !attackTimers.shootOverride &&
                                    !attackTimers.attackOverride;
        if (pspAttachedGun && canFire) {
            canFire =
                VcsPspAttachedGunBurst(attackTimers, environment.gameMilliseconds, weapon.animationFireTime,
                                       combat.cooldown, [&]() { return environment.nextNativeRandom(); });
        } else if (!mountedRequest && canFire && (attackTimers.shootOverride || attackTimers.attackOverride)) {
            const uint32_t now = environment.gameMilliseconds;
            if (attackTimers.shootDeadline < now) {
                if (attackTimers.attackDeadline < now) {
                    // # Native setters replace the AI's requested duration; weapon cadence remains independent inside the resulting burst.
                    const uint32_t cadence = uint32_t(std::max(1.0f, weapon.interval * 1000.0f));
                    attackTimers.setShoot(now, cadence, character.crouch.requested,
                                          [&]() { return environment.nextNativeRandom(); });
                    attackTimers.setAttack(now, cadence, [&]() { return environment.nextNativeRandom(); });
                } else
                    canFire = false;
            }
        }
        const float planarDistance = std::hypot(destination.x - character.x, destination.y - character.y);
        bool armedThreat = false;
        if (target == 0 && runtime.equippedWeapon < runtime.weapons.size())
            armedThreat = runtime.weapons[runtime.equippedWeapon].fireType != 0;
        else if (target > 0) {
            const auto threat = environment.missionCharacters.find(target);
            if (threat != environment.missionCharacters.end())
                armedThreat = threat->second.currentWeapon >= (19);
        }
        // # The extended setting lets armed mission combatants use the same supported crouch associations as scripted duck-and-fire tasks.
        const float extendedDuckDuration = (0);
        const float extendedShotDuration = (0);
        const bool extendedDuck =
            runtime.extendedAndSaFeatures && !mountedRequest && canFire && weapon.fireType != 0 &&
            (weapon.nativeFlags & 0x20000u) != 0 && character.vehicle < 0 && !character.attached &&
            !combat.water.active && character.animationId < 0 && environment.mobilePhones.count(handle) == 0 &&
            planarDistance > 5.0f && planarDistance < 20.0f && std::isfinite(extendedDuckDuration) &&
            extendedDuckDuration > 0 && extendedDuckDuration < 60 && std::isfinite(extendedShotDuration) &&
            extendedShotDuration > 0 && extendedShotDuration < 60 && std::isfinite(weapon.crouchLoopStart) &&
            std::isfinite(weapon.crouchLoopEnd) && std::isfinite(weapon.crouchFireTime) &&
            weapon.crouchLoopStart >= 0 && weapon.crouchLoopEnd > weapon.crouchLoopStart &&
            weapon.crouchLoopEnd <= extendedShotDuration && weapon.crouchFireTime >= weapon.crouchLoopStart &&
            weapon.crouchFireTime <= weapon.crouchLoopEnd;
        autoCrouchGuard.keep = extendedDuck;
        if (extendedDuck && combat.extendedAutoCrouch) {
            combat.extendedAutoCrouchDeadline = environment.gameMilliseconds + 1000;
            character.crouch.deadline = combat.extendedAutoCrouchDeadline;
        } else if (extendedDuck && !character.crouch.active && !character.crouch.requested) {
            auto& crouch = character.crouch;
            combat.extendedAutoCrouchDeadline = environment.gameMilliseconds + 1000;
            crouch.requested = true;
            crouch.active = true;
            crouch.deadline = combat.extendedAutoCrouchDeadline;
            crouch.poseAnimation = 155;
            crouch.startedAt = environment.gameMilliseconds;
            crouch.poseFade = {0, 4.0f, environment.gameMilliseconds, true};
            combat.extendedAutoCrouch = true;
        }
        if (!combat.extendedAutoCrouch && !mountedRequest && canFire && character.creationSource == 2 &&
            character.crouchWhenThreatened &&
            (MissionPedCanDuckAtThreat(character, armedThreat)) &&
            planarDistance > 5.0f && planarDistance < 20.0f && character.animationId < 0 &&
            environment.mobilePhones.count(handle) == 0) {
            auto& crouch = character.crouch;
            const uint32_t deadline = environment.gameMilliseconds + 10000;
            if (crouch.active) {
                if (deadline > crouch.deadline)
                    crouch.deadline = deadline;
            } else {
                const int association = crouch.requested ? 155 : 153;
                const float duration =
                    environment.animationDuration ? environment.animationDuration(0, association) : 0;
                if (std::isfinite(duration) && duration > 0 && duration < 60) {
                    crouch.active = true;
                    crouch.deadline = deadline;
                    crouch.poseAnimation = association;
                    crouch.startedAt = environment.gameMilliseconds;
                    crouch.poseFade = {0, 4.0f, environment.gameMilliseconds, true};
                }
            }
        }
        if (!mountedRequest)
            AdvanceCrouchWeaponPose(runtime, handle, combat.crouchPose, weapon, canFire);
        CNpcRangedTiming standingTiming;
        const bool standingCop =
            world.nativePsp && character.type == 6 && !mountedRequest && character.vehicle < 0 &&
            !character.attached && !character.crouch.active && character.animationId < 0 &&
            !combat.water.active && !combat.coughTime && environment.weaponAnimationDuration &&
            VcsNpcRangedAnimation(true, true, weapon, environment.weaponAnimationDuration,
                                        standingTiming);
        combat.standingGunAnimation = standingCop;
        const bool canStartStanding =
            canFire && runtime.weaponAi && weaponOwned && ammunition && *ammunition > 0;
        bool standingShot = false;
        if (standingCop && ammunition && weaponOwned) {
            if (previousRanged.weapon == combat.weapon &&
                (canStartStanding || previousRanged.reloading || previousRanged.reloadPending))
                combat.ranged = previousRanged;
            if (combat.ranged.active || (canStartStanding && combat.cooldown <= 0)) {
                const auto events = stepNpcRangedAssociation(
                    combat.ranged, standingTiming, weapon, combat.weapon, combat.magazine, *ammunition,
                    combat.reloading, dt, canStartStanding, false, weapon.nativeId == 35);
                standingShot = events.shot;
                if (events.reloadSound)
                    sound(runtime, eSound::WeaponReload, origin, int(combat.weapon),
                          int(runtime.pedestrians.size()) + handle);
            }
        }
        if (target < 0 || (!clear && character.ignoreThreatsBehindObjects)) {
            environment.characterTargets.erase(handle);
            continue;
        }
        // # Keep the exact point selected this tick, including co-op partners and object centres.
        combat.poseTarget = destination;
        combat.poseTargetValid = weapon.fireType != 0;
        if (mountedRequest || vehicleTarget) {
            environment.characterTargets.erase(handle);
        } else {
            environment.characterTargets[handle] = {objectTarget ? CScriptWorld::TargetKind::Object
                                                                 : CScriptWorld::TargetKind::Character,
                                                    target};
        }
        if (!mountedRequest) {
            if (combat.melee.active || meleeContactDue)
                character.heading = combat.melee.heading - 90.0f;
            else if ((character.movementSpeed <= 0 || character.vehicle >= 0 || character.attached ||
                      (combat.poseTargetValid && clear)) &&
                     planarDistance > .0001f)
                character.heading =
                    std::atan2(-(destination.x - character.x), destination.y - character.y) * 57.2957795131f;
        }
        if (!canFire || !runtime.weaponAi ||
            (standingCop ? !standingShot : (combat.cooldown > 0 || combat.reloading > 0)))
            continue;
        if (mountedRequest && !combat.muzzleValid)
            continue;
        if (!mountedRequest && character.crouch.active && !combat.anchorsValid)
            continue;
        if (weapon.fireType && !standingShot && (!ammunition || !weaponOwned || *ammunition <= 0))
            continue;
        if (weapon.fireType && !standingShot && combat.magazine <= 0) {
            if (BeginCrouchReload(runtime, handle, combat.crouchPose, weapon)) {
                combat.reloading = weapon.reloadSeconds;
                sound(runtime, eSound::WeaponReload, origin, int(combat.weapon),
                      int(runtime.pedestrians.size()) + handle);
            }
            continue;
        }
        if (!mountedRequest && PrepareCrouchShot(runtime, handle, combat.crouchPose, weapon) != 1)
            continue;
        if (combat.muzzleValid)
            EmitNativeGunShell(runtime, weapon, origin, destination, combat.shotSerial + 1u, uint32_t(handle));
        if (weapon.fireType == 0) {
            const int targetKind = objectTarget ? 1 : vehicleTarget ? 2 : remoteTarget ? 3 : 0;
            if (!combat.melee.active && !meleeContactDue && !meleeFinished) {
                character.walkingToTarget = false;
                character.movementSpeed = 0;
                combat.contact.clear();
                character.heading =
                    std::atan2(-(destination.x - character.x), destination.y - character.y) * 57.2957795131f;
                ++combat.melee.sequence;
                combat.melee.active = true;
                combat.melee.elapsed = 0;
                combat.melee.contactApplied = false;
                combat.melee.moving = false;
                combat.melee.weapon = combat.weapon;
                combat.melee.target = target;
                combat.melee.targetKind = targetKind;
                combat.melee.heading = character.heading + 90.0f;
                const size_t move = (combat.melee.sequence - 1) % 3;
                combat.melee.duration = std::max(.1f, weapon.meleeDurations[move]);
                combat.melee.contactTime =
                    std::clamp(weapon.meleeContactTimes[move], 0.0f, combat.melee.duration);
                ++combat.shotSerial;
                sound(runtime, eSound::MeleeSwing, origin, int(combat.weapon),
                      int(runtime.pedestrians.size()) + handle, &combat.melee);
                continue;
            }
            if (!meleeContactDue || combat.melee.target != target || combat.melee.targetKind != targetKind ||
                !MeleeForwardContact(destination.x - origin.x, destination.y - origin.y,
                                     destination.z - origin.z, combat.melee.heading, weapon.range))
                continue;
            const float attackAngle = combat.melee.heading * radians;
            const CVector end{origin.x + std::cos(attackAngle) * weapon.range,
                              origin.y + std::sin(attackAngle) * weapon.range, origin.z};
            float fraction = TraceMeleeScenery(world, origin, end, world.scriptEnvironment == &environment);
            CVector normal{};
            int32_t contactedObject = -1;
            for (const auto& object : environment.objects)
                if (TraceScriptObject(world, object, origin, end, fraction, normal))
                    contactedObject = object.handle;
            const int vehicleSlot = traceMissionVehicles(runtime, origin, end, fraction, normal);
            const float meleeDamage = MeleeDamage(weapon, combat.melee);
            if (objectTarget) {
                if (vehicleSlot >= 0 || contactedObject != target)
                    continue;
                const float objectDamage = (weapon.nativeId == 11 ? 200.0f : meleeDamage);
                HitScriptObject(environment, target, weapon.nativeId, objectDamage, true, false, normal);
            } else if (vehicleTarget) {
                if (vehicleSlot < 0 || runtime.vehicles[size_t(vehicleSlot)].scriptHandle != target)
                    continue;
                revcsDamageVehicle(runtime, size_t(vehicleSlot), meleeDamage, 16, weapon.nativeId,
                                               {CScriptWorld::DamageSourceKind::Character, handle});
            } else if (!VcsPedSphereIntersection({origin.x, origin.y, origin.z}, {end.x, end.y, end.z},
                                                 {destination.x, destination.y, destination.z},
                                                 target == 0 && !remoteTarget ? .4f : .65f, fraction)) {
                continue;
            } else if (target == 0) {
                if (!remoteTarget &&
                    (runtime.occupiedVehicle >= 0 || runtime.vehicleAction != eVehicleAction::None ||
                     runtime.playerWater.active))
                    continue;
                if (remoteTarget) {
                    if (!runtime.coopRemoteAlive || !runtime.coopDamageRemote)
                        continue;
                    runtime.coopDamageRemote(meleeDamage, weapon.nativeId, 16, handle, 0);
                } else if (!(environment.playerVcsScriptFlags.ignoreMeleeImpacts) &&
                           MissionPedGangDamageAllowed(runtime.crime.vcs, environment.playerGangDamageMask,
                                                       character.type)) {
                    RequestWeaponHitSpeech(runtime, -1, player, weapon.nativeId);
                    if (runtime.inflictDamage(
                            meleeDamage *
                                (character.pedStat >= 0 ? character.behavior.statAttackStrength : 1.0f),
                            16, weapon.nativeId, true, 0,
                            NativeHitDirection(environment.heading + 90, origin.x - player.x,
                                                        origin.y - player.y),
                            false, &origin)) {
                        environment.playerLastWeaponDamage = weapon.nativeId;
                        environment.playerDamageSource = {CScriptWorld::DamageSourceKind::Character, handle};
                    }
                } else
                    continue;
            } else {
                const auto victim = environment.missionCharacters.find(target);
                if (victim == environment.missionCharacters.end() || victim->second.vehicle >= 0 ||
                    !victim->second.collisionEnabled ||
                    (victim->second.vcsScriptFlags.ignoreMeleeImpacts))
                    continue;
                RequestWeaponHitSpeech(runtime, int(runtime.pedestrians.size()) + target,
                                                {victim->second.x, victim->second.y, victim->second.z},
                                                weapon.nativeId);
                hurtMissionCharacter(
                    runtime, target, meleeDamage, false, 16, weapon.nativeId,
                    {CScriptWorld::DamageSourceKind::Character, handle}, false, false, false, true, 0,
                    NativeHitDirection(victim->second.heading + 90.0f, origin.x - victim->second.x,
                                                origin.y - victim->second.y));
            }
            const CVector impact{origin.x + (end.x - origin.x) * fraction,
                                 origin.y + (end.y - origin.y) * fraction, origin.z};
            sound(runtime, eSound::Melee, impact, int(combat.weapon), int(runtime.pedestrians.size()) + handle,
                  &combat.melee, objectTarget || vehicleTarget);
        } else if (weapon.fireType == 2) {
            if (runtime.projectiles.size() >= 64)
                continue;
            const float distance = std::max(.001f, separation(origin, destination));
            const float speed = weapon.speed < 10 ? weapon.speed * 50.0f : weapon.speed;
            CWeaponProjectile projectile;
            projectile.position = origin;
            projectile.velocity = {(destination.x - origin.x) * speed / distance,
                                   (destination.y - origin.y) * speed / distance,
                                   (destination.z - origin.z) * speed / distance};
            projectile.remaining = weapon.lifetime;
            projectile.damage = weapon.damage;
            projectile.radius = weapon.radius;
            projectile.kind = projectileKind(weapon);
            projectile.gravity = projectile.kind != eProjectileKind::Rocket;
            projectile.owner = int(runtime.pedestrians.size()) + handle;
            projectile.weapon = combat.weapon;
            prepareUnusedProjectile(runtime, projectile, character.heading);
            if (projectile.gravity)
                projectile.velocity.z += 4;
            runtime.projectiles.push_back(projectile);
        } else if (weapon.fireType == 3) {
            if (runtime.effects.size() >= 128)
                continue;
            const float distance = std::max(.001f, separation(origin, destination));
            const float reach = std::min(weapon.range, distance);
            const CVector end{origin.x + (destination.x - origin.x) * reach / distance,
                              origin.y + (destination.y - origin.y) * reach / distance,
                              origin.z + (destination.z - origin.z) * reach / distance};
            const float contact = TraceNativeSegment(world, origin, end);
            CEffect effect;
            effect.position = {origin.x + (end.x - origin.x) * contact, origin.y + (end.y - origin.y) * contact,
                               origin.z + (end.z - origin.z) * contact};
            effect.kind = eParticleKind::Flame;
            effect.remaining = std::max(.1f, weapon.lifetime);
            effect.radius = std::max(.1f, weapon.radius);
            effect.damage = weapon.damage;
            effect.nativeWeapon = weapon.nativeId;
            effect.owner = int(runtime.pedestrians.size()) + handle;
            runtime.effects.push_back(effect);
        } else if ((weapon.nativeId == 30 || weapon.nativeId == 31)) {
            muzzleFlash(runtime, origin, weapon.nativeId, eMuzzleOwner::MissionPed, handle);
            const float accuracy = std::clamp(float(character.accuracy) * .01f, 0.0f, 1.0f);
            const float deviation =
                (1.0f - accuracy) * .04f * separation(origin, destination) *
                SaCrouchSpreadScale(runtime.extendedAndSaFeatures,
                                    character.crouch.active);
            destination.x += (randomUnit(runtime) - .5f) * deviation;
            destination.y += (randomUnit(runtime) - .5f) * deviation;
            destination.z += (randomUnit(runtime) - .5f) * deviation;
            addVcsSniperBullet(runtime, origin, destination, combat.weapon, eVcsBulletSource::MissionCharacter,
                               handle);
        } else {
            muzzleFlash(runtime, origin, weapon.nativeId, eMuzzleOwner::MissionPed, handle);
            CVector end;
            {
                const bool playerTarget = target == 0 && !objectTarget && !vehicleTarget;
                float targetSpeed = 0;
                if (playerTarget && !remoteTarget) {
                    if (runtime.occupiedVehicle >= 0 &&
                        size_t(runtime.occupiedVehicle) < runtime.vehicles.size()) {
                        const auto& vehicle = runtime.vehicles[size_t(runtime.occupiedVehicle)];
                        targetSpeed = std::hypot(vehicle.speed, vehicle.lateralSpeed, vehicle.verticalSpeed);
                    } else {
                        const float verticalSpeed = runtime.playerWater.active
                                                        ? runtime.playerWater.verticalSpeed
                                                        : runtime.verticalSpeed;
                        targetSpeed = std::hypot(runtime.movementSpeed, verticalSpeed);
                    }
                }
                auto aimPoint = destination;
                if (VcsSoldierSwimAim::applies(environment, character,
                                                        playerTarget && !remoteTarget && !mountedRequest &&
                                                            runtime.playerWater.active)) {
                    aimPoint = VcsSoldierSwimAim::aimPoint(origin, destination,
                                                                    [&]() { return randomUnit(runtime); });
                }
                end = VcsNpcInstantHitEnd(
                    origin, aimPoint, weapon.range, character.accuracy, playerTarget,
                    targetSpeed / NativePhysicsRate,
                    SaCrouchSpreadScale(runtime.extendedAndSaFeatures, character.crouch.active),
                    [&]() { return randomUnit(runtime); });
            }
            uint32_t hitInstance = UINT32_MAX;
            const float scenery = TraceWeaponScenery(world, origin, end, false, false,
                                                     world.scriptEnvironment == &environment, hitInstance);
            float nearest = scenery;
            int32_t hit = -1;
            bool headHit = false;
            uint8_t hitPiece = 0;
            const auto sphere = [&](const CVector& center, float radius = .4f) {
                const float dx = end.x - origin.x, dy = end.y - origin.y, dz = end.z - origin.z;
                const float ox = origin.x - center.x, oy = origin.y - center.y, oz = origin.z - center.z;
                const float a = dx * dx + dy * dy + dz * dz, b = ox * dx + oy * dy + oz * dz,
                            c = ox * ox + oy * oy + oz * oz - radius * radius;
                const float discriminant = b * b - a * c;
                return discriminant < 0 || a < .00001f ? 2.0f : (-b - std::sqrt(discriminant)) / a;
            };
            if (runtime.health > 0 && (vcsPlayerPrimaryBulletCollision(runtime, true))) {
                {
                    const float fraction =
                        sphere(runtime.playerTorsoValid ? runtime.playerTorso : chest(player));
                    if (fraction >= 0 && fraction < nearest) {
                        nearest = fraction;
                        hit = 0;
                    }
                }
            }
            if (runtime.coopRemoteAlive && runtime.coopDamageRemote) {
                {
                    const float fraction = sphere(chest(runtime.coopRemotePosition));
                    if (fraction >= 0 && fraction < nearest) {
                        nearest = fraction;
                        hit = -2;
                        hitPiece = 0;
                        headHit = false;
                    }
                }
            }
            for (const auto& victim : environment.missionCharacters) {
                if (victim.first == handle || !victim.second.alive)
                    continue;
                if (!vcsMissionPrimaryBulletCollision(runtime, victim.second, true))
                    continue;
                const auto limbState = runtime.missionCombat.find(victim.first);

                std::vector<CScriptWorld::CharacterHitSphere> nativeSpheres;
                const bool native = environment.characterHitSpheres &&
                                    environment.characterHitSpheres(victim.first, nativeSpheres);
                if (native) {
                    for (const auto& volume : nativeSpheres) {
                        if (!std::isfinite(volume.radius) || volume.radius <= 0)
                            continue;
                        if (VcsPedSphereIntersection({origin.x, origin.y, origin.z}, {end.x, end.y, end.z},
                                                     volume.center, volume.radius, nearest)) {
                            hit = victim.first;
                            headHit = volume.piece == 6;
                            hitPiece = volume.piece;
                        }
                    }
                } else {
                    const auto pose = runtime.missionCombat.find(victim.first);
                    if (victim.second.crouch.active &&
                        (pose == runtime.missionCombat.end() || !pose->second.anchorsValid))
                        continue;
                    const auto center = pose != runtime.missionCombat.end() && pose->second.anchorsValid
                                            ? pose->second.torso
                                            : chest({victim.second.x, victim.second.y, victim.second.z});
                    const float fraction = sphere(center);
                    if (fraction >= 0 && fraction < nearest) {
                        nearest = fraction;
                        hit = victim.first;
                        headHit = false;
                        hitPiece = 0;
                    }
                    if (pose != runtime.missionCombat.end() && pose->second.anchorsValid) {
                        const float head = sphere(pose->second.head, .18f);
                        if (head >= 0 && head < nearest) {
                            nearest = head;
                            hit = victim.first;
                            headHit = true;
                            hitPiece = 6;
                        }
                    }
                }
            }
            int32_t ambientHit = -1;
            for (size_t slot = 0; slot < actors.size() && slot < runtime.pedestrians.size(); ++slot) {
                    const auto& pedestrian = runtime.pedestrians[slot];
                    if (pedestrian.scriptHandle >= 0 || pedestrian.health <= 0 || pedestrian.renderAlpha == 0 ||
                        pedestrian.serviceVehicleIdentity)
                        continue;
                    {
                        const float fraction = sphere(ambientChest(pedestrian, actors[slot].position), .4f);
                        if (fraction >= 0 && fraction < nearest) {
                            nearest = fraction;
                            ambientHit = int32_t(slot);
                            hit = -1;
                            headHit = false;
                            hitPiece = 0;
                        }
                    }
                }
            int32_t objectHit = -1;
            CVector normal{};
            for (const auto& object : environment.objects)
                if (TraceScriptObject(world, object, origin, end, nearest, normal)) {
                    objectHit = object.handle;
                    hit = -1;
                    ambientHit = -1;
                }
            int ignoredVehicle = -1;
            if (character.vehicle >= 0) {
                const auto occupied = environment.missionVehicles.find(character.vehicle);
                if (occupied != environment.missionVehicles.end() && !occupied->second.deleted) {
                    const int slot = occupied->second.spawnedSlot;
                    if (slot >= 0 && size_t(slot) < runtime.vehicles.size())
                        ignoredVehicle = VcsSeatedShooterIgnoredVehicle(
                            vcs, weapon.nativeId, character.vehicle, occupied->second.deleted, slot,
                            runtime.vehicles[size_t(slot)].scriptHandle);
                }
            }
            const float beforeVehicles = nearest;
            int tyreHit = -1;
            int vehicleHit =
                traceMissionVehicles(runtime, origin, end, nearest, normal, ignoredVehicle, -1, &tyreHit);
            if (vehicleHit >= 0) {
                hit = -1;
                objectHit = -1;
                ambientHit = -1;
            }
            const auto driver = TraceAmbientDrivers(runtime, origin, end, nearest, ignoredVehicle);
            if (driver.slot != SIZE_MAX) {
                const int32_t promoted = promoteShotDriver(runtime, driver.slot);
                if (promoted >= 0) {
                    hit = promoted;
                    nearest = driver.fraction;
                    hitPiece = driver.piece;
                    headHit = hitPiece == 6;
                    objectHit = ambientHit = vehicleHit = -1;
                }
            }
            if (vehicleHit >= 0) {
                float retryLimit = beforeVehicles;
                CVector blockerNormal{};
                traceMissionVehicles(runtime, origin, end, retryLimit, blockerNormal, vehicleHit,
                                     ignoredVehicle);
                VehicleOccupantShot occupant;
                occupant =
                        traceVcsVehicleOccupantHead(runtime, origin, end, vehicleHit, handle, retryLimit);
                if (occupant.driverSlot != SIZE_MAX) {
                    const int32_t promoted = promoteShotDriver(runtime, occupant.driverSlot);
                    if (promoted >= 0) {
                        hit = promoted;
                        nearest = occupant.fraction;
                        hitPiece = occupant.piece;
                        headHit = hitPiece == 6;
                        vehicleHit = ambientHit = -1;
                    }
                } else if (occupant.ambient >= 0) {
                    ambientHit = occupant.ambient;
                    nearest = occupant.fraction;
                    headHit = true;
                    hitPiece = 6;
                    vehicleHit = -1;
                    hit = -1;
                } else if (occupant.character >= 0) {
                    hit = occupant.character;
                    nearest = occupant.fraction;
                    headHit = true;
                    hitPiece = 6;
                    vehicleHit = -1;
                    ambientHit = -1;
                }
            }
            if (vehicleHit >= 0) {
                const auto occupant =
                    traceVehicleOccupantShot(runtime, world, actors, origin, end, vehicleHit, handle, -1);
                if (occupant.character >= 0) {
                    hit = occupant.character;
                    nearest = occupant.fraction;
                    headHit = occupant.piece == 6;
                    hitPiece = occupant.piece;
                    ambientHit = -1;
                }
            }
            const CScriptWorld::DamageSource source{CScriptWorld::DamageSourceKind::Character, handle};
            if (hit == -2 && runtime.coopDamageRemote)
                runtime.coopDamageRemote(weapon.damage, weapon.nativeId, 1, handle, hitPiece);
            else if (hit == 0) {
                if (MissionPedGangDamageAllowed(runtime.crime.vcs, environment.playerGangDamageMask,
                                                character.type)) {
                    RequestWeaponHitSpeech(runtime, -1, player, weapon.nativeId);
                    if (runtime.inflictDamage(weapon.damage, 1, weapon.nativeId, true, headHit ? 6 : hitPiece,
                                              NativeHitDirection(environment.heading + 90,
                                                                          origin.x - player.x,
                                                                          origin.y - player.y),
                                              false, &origin)) {
                        environment.playerLastWeaponDamage = weapon.nativeId;
                        environment.playerDamageSource = source;
                    }
                }
            } else if (hit > 0) {
                const auto victim = environment.missionCharacters.find(hit);
                if (victim != environment.missionCharacters.end())
                    RequestWeaponHitSpeech(runtime, int(runtime.pedestrians.size()) + hit,
                                                    {victim->second.x, victim->second.y, victim->second.z},
                                                    weapon.nativeId);
                hurtMissionCharacter(runtime, hit, weapon.damage, false, 1, weapon.nativeId, source, headHit,
                                     false, false, true, hitPiece,
                                     victim == environment.missionCharacters.end()
                                         ? 0
                                         : NativeHitDirection(victim->second.heading + 90,
                                                                       origin.x - victim->second.x,
                                                                       origin.y - victim->second.y));
            }
            if (ambientHit >= 0) {
                auto& victim = runtime.pedestrians[size_t(ambientHit)];
                const float previousHealth = victim.health, previousArmour = victim.armour;
                const CVector wound{origin.x + (end.x - origin.x) * nearest,
                                    origin.y + (end.y - origin.y) * nearest,
                                    origin.z + (end.z - origin.z) * nearest};
                hurtPed(runtime, size_t(ambientHit), weapon.damage, actors[size_t(ambientHit)].position, false,
                        true, eCrime::Shooting, &weapon, &origin, true, headHit, weapon.nativeId, hitPiece,
                        NativeHitDirection(actors[size_t(ambientHit)].yaw,
                                                    origin.x - actors[size_t(ambientHit)].position.x,
                                                    origin.y - actors[size_t(ambientHit)].position.y),
                        1, actors[size_t(ambientHit)].yaw,
                        std::hypot(victim.contact.velocity.x, victim.contact.velocity.y), true, &wound);
                VcsPoliceRememberMissionAssailant(runtime, size_t(ambientHit), handle,
                                                  victim.health < previousHealth ||
                                                      victim.armour < previousArmour);
            }
            if (vehicleHit >= 0) {
                const CVector vehicleImpact{origin.x + (end.x - origin.x) * nearest,
                                            origin.y + (end.y - origin.y) * nearest,
                                            origin.z + (end.z - origin.z) * nearest};
                if (tyreHit >= 0)
                    HitGameTyre(runtime, size_t(vehicleHit), size_t(tyreHit), vehicleImpact, normal);
                else
                    revcsDamageVehicle(runtime, size_t(vehicleHit), weapon.damage, 1,
                                                   weapon.nativeId, source, &vehicleImpact, true);
            }
            if (nearest == scenery && hitInstance != UINT32_MAX && hit == -1 && ambientHit < 0 &&
                vehicleHit < 0 && objectHit < 0)
                TriggerNativeExplosive(environment, world, hitInstance);
            if (objectHit >= 0)
                HitScriptObject(environment, objectHit, weapon.nativeId, 50, false,
                                weapon.nativeId >= (21) && weapon.nativeId <= (23),
                                normal);
            const CVector impact{origin.x + (end.x - origin.x) * nearest,
                                 origin.y + (end.y - origin.y) * nearest,
                                 origin.z + (end.z - origin.z) * nearest};
            weaponTrace(runtime, origin, impact, weapon.nativeId);
            if (WeaponUsesBulletTrace(weapon))
                bulletWaterEffect(runtime, world, origin, end, nearest);
            queueVcsBulletPass(runtime, world, origin, impact, false);
            if (nearest < 0.999f && hit < 0 && ambientHit < 0 && vehicleHit < 0 && objectHit < 0)
                WeaponWorldImpact(runtime, impact);
            if (weapon.nativeId == (30) || weapon.nativeId == (31)) {
                runtime.sniperTraceActive = true;
                runtime.sniperTraceFrom = origin;
                runtime.sniperTraceTo = impact;
            }
        }
        if (weapon.fireType != 0)
            ++combat.shotSerial;
        character.shotAt = environment.gameMilliseconds;
        character.hasShot = true;
        if (!mountedRequest && (explicitAttack) && character.attackStartedAt == 0) {
            character.attackStartedAt = environment.gameMilliseconds;
        }
        float shotDelay = weapon.fireType ? std::max(0.0f, -combat.cooldown) : 0.0f;
        if (!mountedRequest && weapon.fireType && character.crouch.active &&
            combat.crouchPose.animation == 215) {
            const auto& pose = combat.crouchPose;
            const float animationDelay =
                std::clamp(float(environment.gameMilliseconds - pose.startedAt) * .001f + pose.offset -
                               weapon.crouchFireTime,
                           0.0f, dt);
            shotDelay = weaponCooling ? std::min(shotDelay, animationDelay) : animationDelay;
        }
        const float empireRate =
            ExtendedEmpireFireRate(vcs, runtime.extendedAndSaFeatures, environment, character.type, character.x,
                                   character.y, player.x, player.y);
        const float shotInterval =
            pspAttachedGun ? std::max(weapon.interval, weapon.animationLoopEnd - weapon.animationLoopStart)
                           : weapon.interval;
        combat.cooldown = std::max(0.0f, shotInterval / empireRate - shotDelay);
        if (weapon.fireType) {
            sound(runtime, eSound::WeaponShot, origin, int(combat.weapon),
                  int(runtime.pedestrians.size()) + handle);
            if (!standingShot) {
                --combat.magazine;
                --*ammunition;
            }
        }
    }
    // # Consume each original0505 call once. Re-entering with dt0 preserves the production weapon cooldown, magazine, range, LOS and hit consumers.
    for (const auto& request : mountedRequests)
        if (request.fire)
            UpdateMissionCombat(runtime, world, actors, player, 0, &request);
}

bool TakePhotograph(CGame& runtime, const CWorld& nativeWorld) {
    if (!runtime.missionEnvironment || runtime.equippedWeapon >= runtime.weapons.size())
        return false;
    auto& world = *runtime.missionEnvironment;
    const auto& weapon = runtime.weapons[runtime.equippedWeapon];
    const bool cameraWeapon = weapon.fireType == 4 && weapon.nativeId == (38);
    if ((!cameraWeapon || !world.activeCameraVectors || !world.screenCoordinates) || (!world.characterWorldMatrix) ||
        !world.photographLineClear || !world.activeCameraMode || world.activeCameraMode() != 46)
        return false;
    std::array<float, 3> eye{}, target{};
    if (!world.activeCameraVectors(eye, target))
        return false;
    const float length = std::hypot(target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]);
    if (!std::isfinite(length) || length <= .0001f ||
        (!std::isfinite(world.cameraNearClip)))
        return false;
    const float nearClip = std::clamp(world.cameraNearClip, .001f, 50.0f);
    auto start = eye;
    for (size_t axis = 0; axis < 3; ++axis)
        start[axis] += 2 * (target[axis] - eye[axis]) / length;
    world.photographTaken = true;
    world.photographFlashUntil = world.gameMilliseconds + 120;
    ++runtime.photographSerial;
    ++runtime.playerShotSerial;
    for (const auto& entry : world.missionCharacters) {
        const auto& character = entry.second;
        std::array<float, 3> origin{character.x, character.y, character.z};
        {
            std::array<float, 16> frame{};
            if (!world.characterWorldMatrix(entry.first, frame) ||
                !std::all_of(frame.begin(), frame.end(), [](float value) { return std::isfinite(value); }))
                continue;
            origin = {frame[12], frame[13], frame[14]};
        }
        const std::array<float, 3> center{origin[0], origin[1], origin[2] + .8f};
        {
            float depth = 0;
            for (size_t axis = 0; axis < 3; ++axis)
                depth += (center[axis] - eye[axis]) * (target[axis] - eye[axis]) / length;
            if (depth < nearClip)
                continue;
        }
        std::array<float, 2> screen{};
        if ((std::hypot(origin[0] - eye[0], origin[1] - eye[1], origin[2] - eye[2]) >= 125) ||
            !world.screenCoordinates(center, screen) || screen[0] <= 48 || screen[0] >= 432 ||
            screen[1] <= 27.2f || screen[1] >= 244.8f)
            continue;
        if (world.photographLineClear(entry.first, start, center))
            world.photographedCharacters.insert(entry.first);
    }
    if (world.vehicleWorldMatrix && world.photographVehicleLineClear) {
        // # Expose existing physical pool identities without making ambient cars mission-owned.
        if (world.findScriptVehiclesInArea)
            world.findScriptVehiclesInArea({eye[0] - 125, eye[1] - 125, eye[0] + 125, eye[1] + 125}, -1, 0);
        for (const auto& entry : world.missionVehicles) {
            if (entry.second.deleted)
                continue;
            std::array<float, 16> frame{};
            if (!world.vehicleWorldMatrix(entry.first, frame) ||
                !std::all_of(frame.begin(), frame.end(), [](float value) { return std::isfinite(value); }))
                continue;
            const std::array<float, 3> origin{frame[12], frame[13], frame[14]};
            const std::array<float, 3> center{origin[0], origin[1], origin[2] + .8f};
            float depth = 0;
            for (size_t axis = 0; axis < 3; ++axis)
                depth += (center[axis] - eye[axis]) * (target[axis] - eye[axis]) / length;
            if (depth < nearClip ||
                std::hypot(origin[0] - eye[0], origin[1] - eye[1], origin[2] - eye[2]) >= 125)
                continue;
            std::array<float, 2> screen{};
            if (!world.screenCoordinates(center, screen) || screen[0] <= 48 || screen[0] >= 432 ||
                screen[1] <= 27.2f || screen[1] >= 244.8f)
                continue;
            if (world.photographVehicleLineClear(entry.first, start, center))
                world.photographedVehicles.insert(entry.first);
        }
    }
    return true;
}

bool CanAimGameWeapon(const CGame& runtime) {
    if (!runtime.playerControl || runtime.health <= 0 || runtime.occupiedVehicle >= 0 ||
        PlayerBulletReactionOwnsMovement(runtime) || runtime.entryTransition >= 0 ||
        runtime.playerWater.active || runtime.manualAimActive ||
        runtime.vehicleAction != CGame::VehicleAction::None || runtime.equippedWeapon >= runtime.weapons.size())
        return false;
    if (runtime.missionEnvironment &&
        (runtime.missionEnvironment->remoteVehicle >= 0 ||
         runtime.missionEnvironment->mobilePhones.count(0) ||
         runtime.missionEnvironment->cutscene.playing))
        return false;
    const auto& weapon = runtime.weapons[runtime.equippedWeapon];
    // # CWeaponInfo::canAim, tested by VCS CPlayerPed at 0x2364E0. Missing native metadata must not turn every weapon into a lock-on gun.
    return weapon.nativeId >= 0 && ((weapon.nativeFlags & 0x40u) != 0 || weapon.nativeId == 0) &&
           std::isfinite(weapon.targetRange) && weapon.targetRange > 0;
}

bool revcsCanFreeAimWeapon(const CGame& runtime) {
    if (!runtime.playerControl || runtime.health <= 0 || runtime.paused || runtime.pauseMenu ||
        runtime.occupiedVehicle >= 0 || runtime.entryTransition >= 0 || runtime.playerWater.active ||
        runtime.manualAimActive || runtime.playerReaction.active() || runtime.playerCoughTime > 0 ||
        runtime.vehicleAction != eVehicleAction::None || runtime.debugMovement != eDebugMovement::Walking ||
        runtime.equippedWeapon >= runtime.weapons.size() || runtime.equippedWeapon >= runtime.inventory.size())
        return false;
    const auto& weapon = runtime.weapons[runtime.equippedWeapon];
    if (!runtime.heldWeaponInventory().owned || weapon.nativeId < 0 || weapon.fireType < 1 ||
        weapon.fireType > 3 || !std::isfinite(weapon.range) || weapon.range <= 0)
        return false;
    if (PlayerWeaponManualAimMode(runtime, weapon.nativeId) != 0)
        return false;
    if (runtime.missionEnvironment) {
        const auto& environment = *runtime.missionEnvironment;
        if (!environment.cameraControlEnabled || !environment.control || environment.camera.active ||
            environment.cutscene.playing || environment.playerWalkTask.active ||
            environment.playerVehicleEntryTarget >= 0 || environment.activeVcsCharacterAttachment(0) ||
            environment.remoteVehicle >= 0 || environment.remoteControl.vehicle >= 0 ||
            environment.playerArrested || environment.playerPositionFrozen || environment.manualAim.forced ||
            environment.mobilePhones.count(0))
            return false;
    }
    return true;
}

static bool TargetCharacterAllowed(const CGame& runtime, const CScriptWorld::Character& character);

static CVector FreeAimPoint(const CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& actors,
                            const CVector& start, const CVector& end) {
    float nearest = TraceNativeSegment(world, start, end);
    const float dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z;
    const float lengthSquared = dx * dx + dy * dy + dz * dz;
    const auto sphere = [&](const CVector& center, float radius) {
        if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z) ||
            !std::isfinite(radius) || radius <= 0 || lengthSquared <= .000001f)
            return;
        const float x = start.x - center.x, y = start.y - center.y, z = start.z - center.z;
        const float projection = x * dx + y * dy + z * dz;
        const float distance = x * x + y * y + z * z - radius * radius;
        const float discriminant = projection * projection - lengthSquared * distance;
        if (discriminant < 0)
            return;
        const float hit = distance <= 0 ? 0 : (-projection - std::sqrt(discriminant)) / lengthSquared;
        if (hit >= 0 && hit < nearest)
            nearest = hit;
    };
    for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
        const auto& pedestrian = runtime.pedestrians[index];
        if (pedestrian.health <= 0 || pedestrian.scriptHandle >= 0)
            continue;
        if (pedestrian.serviceVehicleIdentity) {
            if (pedestrian.torsoValid &&
                AmbientServiceRiderLockAllowed(runtime, pedestrian.serviceVehicleIdentity))
                sphere(pedestrian.torso, .30f);
            continue;
        }
        sphere(ambientChest(pedestrian, actors[index].position), .4f);
        if (pedestrian.headValid)
            sphere(pedestrian.head, .18f);
    }
    CVector normal{};
    if (runtime.missionEnvironment) {
        const auto& environment = *runtime.missionEnvironment;
        for (const auto& entry : environment.missionCharacters) {
            const auto& character = entry.second;
            if (!character.alive || character.health <= 0 || character.removeFromWorld ||
                ((!character.visible ||
                  !vcsMissionPrimaryBulletCollision(
                      runtime, character,
                      runtime.equippedWeapon < runtime.weapons.size() &&
                          WeaponUsesBulletTrace(runtime.weapons[runtime.equippedWeapon])))))
                continue;
            std::vector<CScriptWorld::CharacterHitSphere> volumes;
            const bool traceNative =
                (world.nativePsp && runtime.equippedWeapon < runtime.weapons.size() &&
                                     WeaponUsesBulletTrace(runtime.weapons[runtime.equippedWeapon]));
            if (traceNative && environment.characterHitSpheres &&
                environment.characterHitSpheres(entry.first, volumes)) {
                for (const auto& volume : volumes)
                    sphere({volume.center[0], volume.center[1], volume.center[2]}, volume.radius);
            } else {
                const auto pose = runtime.missionCombat.find(entry.first);
                if (character.crouch.active &&
                    (pose == runtime.missionCombat.end() || !pose->second.anchorsValid))
                    continue;
                sphere(pose != runtime.missionCombat.end() && pose->second.anchorsValid
                           ? pose->second.torso
                           : chest({character.x, character.y, character.z}),
                       .4f);
                if (pose != runtime.missionCombat.end() && pose->second.anchorsValid)
                    sphere(pose->second.head, .18f);
            }
        }
        for (const auto& object : environment.objects)
            TraceScriptObject(world, object, start, end, nearest, normal);
    }
    const float beforeVehicles = nearest;
    const int ignoredVehicle = runtime.occupiedVehicle;
    const int vehicleHit = traceMissionVehicles(runtime, start, end, nearest, normal, ignoredVehicle);
    const auto driver = TraceAmbientDrivers(runtime, start, end, nearest, ignoredVehicle);
    if (driver.slot != SIZE_MAX)
        nearest = driver.fraction;
    else if (vehicleHit >= 0) {
        float retryLimit = beforeVehicles;
        traceMissionVehicles(runtime, start, end, retryLimit, normal, vehicleHit, ignoredVehicle);
        const auto occupant = TraceAmbientDrivers(runtime, start, end, retryLimit, ignoredVehicle, vehicleHit);
        if (occupant.slot != SIZE_MAX)
            nearest = occupant.fraction;
    }
    if (runtime.coopRemoteAlive) {
        sphere(runtime.coopRemoteTorso, .4f);
        auto head = runtime.coopRemoteTorso;
        head.z += .55f;
        sphere(head, .2f);
    }
    return {start.x + dx * nearest, start.y + dy * nearest, start.z + dz * nearest};
}

static void UpdateFreeAimLock(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& actors,
                              const CVector& player, const CVector& eye, const CVector& rayEnd, float range) {
    const auto previous = runtime.freeAimLock;
    CFreeAimLock best, retained;
    float bestMetric = std::numeric_limits<float>::infinity();
    float bestDepth = std::numeric_limits<float>::infinity();
    float retainedMetric = std::numeric_limits<float>::infinity();
    const auto consider = [&](eFreeAimLockKind kind, int32_t index, uint64_t identity, const CVector& position,
                              float radius, float healthRatio, int ignoredVehicle, int32_t ignoredObject) {
        const bool same = previous.weapon == runtime.equippedWeapon && previous.kind == kind &&
                          previous.index == index && previous.identity == identity;
        float metric = 0, depth = 0;
        if (!FreeAimLockMetric(eye, rayEnd, player, position, range, radius, same, metric, depth))
            return;
        if (same && metric >= retainedMetric)
            return;
        if (!same && (metric > bestMetric || (metric == bestMetric && depth >= bestDepth)))
            return;
        if (TraceNativeSegmentWithoutVisibleScriptObjects(world, eye, position) < 1.0f)
            return;
        if (runtime.missionEnvironment)
            for (const auto& object : runtime.missionEnvironment->objects) {
                if (object.handle == ignoredObject)
                    continue;
                float fraction = 1.0f;
                CVector normal;
                if (TraceScriptObject(world, object, eye, position, fraction, normal) && fraction < 1.0f)
                    return;
            }
        float fraction = 1.0f;
        CVector normal;
        if (traceMissionVehicles(runtime, eye, position, fraction, normal, ignoredVehicle) >= 0 &&
            fraction < 1.0f)
            return;
        CFreeAimLock candidate;
        candidate.kind = kind;
        candidate.index = index;
        candidate.identity = identity;
        candidate.weapon = runtime.equippedWeapon;
        candidate.position = position;
        candidate.healthRatio = std::isfinite(healthRatio) ? std::clamp(healthRatio, 0.0f, 1.0f) : 1.0f;
        if (same) {
            retained = candidate;
            retainedMetric = metric;
        } else {
            best = candidate;
            bestMetric = metric;
            bestDepth = depth;
        }
    };
    for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
        const auto& ped = runtime.pedestrians[index];
        if (ped.scriptHandle >= 0 || ped.health <= 0 || ped.state == ePedState::Dead || !ped.renderAlpha ||
            !ped.torsoValid || !AmbientServiceRiderLockAllowed(runtime, ped.serviceVehicleIdentity))
            continue;
        int ignoredVehicle = -1;
        if (ped.serviceVehicleIdentity)
            for (size_t slot = 0; slot < runtime.vehicles.size(); ++slot)
                if (runtime.vehicles[slot].serviceCrewIdentity == ped.serviceVehicleIdentity) {
                    ignoredVehicle = int(slot);
                    break;
                }
        const auto kind = eFreeAimLockKind::Pedestrian;
        consider(kind, int32_t(index), ped.speechIdentity, ped.torso, .32f, ambientHealthFraction(ped),
                 ignoredVehicle, -1);
        if (ped.headValid)
            consider(kind, int32_t(index), ped.speechIdentity, ped.head, .16f, ambientHealthFraction(ped),
                     ignoredVehicle, -1);
    }
    for (size_t slot = 0; slot < runtime.vehicles.size(); ++slot) {
        if (!AmbientDriverLockAllowed(runtime, slot))
            continue;
        const auto& aim = runtime.vehicles[slot].driverAim;
        consider(eFreeAimLockKind::Driver, int32_t(slot), aim.identity, aim.torso, .30f, 1.0f, int(slot), -1);
        consider(eFreeAimLockKind::Driver, int32_t(slot), aim.identity, aim.head, .16f, 1.0f, int(slot), -1);
    }
    if (runtime.missionEnvironment) {
        const auto& environment = *runtime.missionEnvironment;
        for (const auto& entry : environment.missionCharacters) {
            const auto& character = entry.second;
            if (!TargetCharacterAllowed(runtime, character))
                continue;
            const auto pose = runtime.missionCombat.find(entry.first);
            if (pose == runtime.missionCombat.end() || !pose->second.anchorsValid)
                continue;
            int ignoredVehicle = -1;
            if (character.vehicle >= 0) {
                const auto vehicle = environment.missionVehicles.find(character.vehicle);
                if (vehicle != environment.missionVehicles.end())
                    ignoredVehicle = vehicle->second.spawnedSlot;
            }
            const float health = character.maximumHealth > 0 ? character.health / character.maximumHealth : 0;
            consider(eFreeAimLockKind::MissionCharacter, entry.first, 0, pose->second.torso, .32f, health,
                     ignoredVehicle, -1);
            consider(eFreeAimLockKind::MissionCharacter, entry.first, 0, pose->second.head, .16f, health,
                     ignoredVehicle, -1);
        }
        for (const int32_t handle : environment.targettableObjects) {
            const auto object = std::find_if(environment.objects.begin(), environment.objects.end(),
                                             [handle](const auto& value) { return value.handle == handle; });
            if (object == environment.objects.end() || !object->damage.visible ||
                object->damage.renderDamaged || !object->collisionEnabled)
                continue;
            consider(eFreeAimLockKind::Object, handle, 0, {object->x, object->y, object->z}, .25f, 1.0f, -1,
                     handle);
        }
    }
    runtime.freeAimLock = retained.active() ? retained : best;
}

void PrepareGameFreeAim(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& pedestrians,
                        const CVector& player, float& heading, CCamera& camera, const CCameraInput& input,
                        float seconds, bool firstPerson) {
    const bool wasActive = camera.freeAimActive;
    if (!wasActive)
        runtime.freeAimLock.clear();
    runtime.freeAimActive = false;
    camera.freeAimActive = false;
    if (!input.freeAim || !revcsCanFreeAimWeapon(runtime) || revcsHasTarget(runtime)) {
        runtime.freeAimLock.clear();
        if (wasActive && !camera.manualAimActive) {
            camera.fieldOfView = 70;
            camera.target = {player.x, player.y, player.z + 1.0f};
            camera.stringEye = camera.eye;
            if (!runtime.targetLockRequested)
                runtime.playerAiming = false;
        }
        return;
    }
    const CVector anchor =
        runtime.playerTorsoValid ? runtime.playerTorso : CVector{player.x, player.y, player.z + 1.25f};
    const float range = runtime.weapons[runtime.equippedWeapon].range;
    const auto eye = FirstPersonEye(runtime, player, heading);
    if (!UpdateFreeAimCamera(camera, player, anchor, heading, input, seconds, range, world,
                             firstPerson ? &eye : nullptr)) {
        runtime.freeAimLock.clear();
        return;
    }
    runtime.freeAimActive = true;
    runtime.playerAiming = true;
    runtime.freeAimOrigin = camera.eye;
    runtime.freeAimTarget = FreeAimPoint(runtime, world, pedestrians, camera.eye, camera.target);
    const float targetRange = runtime.weapons[runtime.equippedWeapon].targetRange;
    const float lockRange =
        std::isfinite(targetRange) && targetRange > 0 ? std::min(range, targetRange) : range;
    UpdateFreeAimLock(runtime, world, pedestrians, player, camera.eye, camera.target, lockRange);
    if (runtime.freeAimLock.active())
        runtime.freeAimTarget = runtime.freeAimLock.position;
    runtime.aimPitch = camera.pitch;
    if (firstPerson || runtime.weapons[runtime.equippedWeapon].fireType != 1)
        heading = camera.yaw;
}

void RefreshGameFreeAim(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& pedestrians,
                        const CVector& player, float& heading, CCamera& camera) {
    if (runtime.manualAimActive && world.nativePsp && runtime.occupiedVehicle < 0 &&
        runtime.manualAimMode == 11 && runtime.equippedWeapon < runtime.weapons.size() &&
        runtime.weapons[runtime.equippedWeapon].fireType == 1) {
        runtime.manualAimTarget = FreeAimPoint(runtime, world, pedestrians, camera.eye, camera.target);
    }
    if (!runtime.freeAimActive)
        return;
    CCameraInput input;
    input.freeAim = true;
    PrepareGameFreeAim(runtime, world, pedestrians, player, heading, camera, input, .02f,
                       camera.firstPersonOnFoot);
}

static bool TargetCharacterAllowed(const CGame& runtime, const CScriptWorld::Character& character) {
    if (!character.alive || character.health <= 0 || !character.visible || character.renderAlpha == 0 ||
        character.removeFromWorld || character.neverTargeted || character.leader == 0)
        return false;
    if (character.vehicle < 0)
        return true;
    if (!runtime.missionEnvironment)
        return false;
    const auto& environment = *runtime.missionEnvironment;
    // # A rider can be targeted on a motorcycle.
    const int motorcycleType = 6;
    if (environment.vehicleNativeType)
        return environment.vehicleNativeType(character.vehicle) == motorcycleType;
    const auto vehicle = environment.missionVehicles.find(character.vehicle);
    return vehicle != environment.missionVehicles.end() && vehicle->second.spawnedSlot >= 0 &&
           size_t(vehicle->second.spawnedSlot) < runtime.vehicles.size() &&
           runtime.vehicles[size_t(vehicle->second.spawnedSlot)].nativeDefinition.nativeType == motorcycleType;
}

bool revcsHasTarget(const CGame& runtime) {
    if (!runtime.playerAiming || !runtime.targetLockRequested || !runtime.targetVisible ||
        runtime.targetWeapon != runtime.equippedWeapon || !CanAimGameWeapon(runtime))
        return false;
    if (runtime.targetedDriverIdentity)
        return VcsFindTargetedDriver(runtime) != SIZE_MAX;
    if (runtime.targetedPed >= 0) {
        if (size_t(runtime.targetedPed) >= runtime.pedestrians.size())
            return false;
        const auto& ped = runtime.pedestrians[size_t(runtime.targetedPed)];
        return ped.scriptHandle < 0 && ped.health > 0 && ped.state != ePedState::Dead && ped.torsoValid &&
               AmbientServiceRiderLockAllowed(runtime, ped.serviceVehicleIdentity);
    }
    if (!runtime.missionEnvironment)
        return false;
    const auto& environment = *runtime.missionEnvironment;
    const auto target = environment.playerTarget;
    if (target.kind == CScriptWorld::TargetKind::Character) {
        const auto character = environment.missionCharacters.find(target.handle);
        const auto pose = runtime.missionCombat.find(target.handle);
        return character != environment.missionCharacters.end() &&
               TargetCharacterAllowed(runtime, character->second) && pose != runtime.missionCombat.end() &&
               pose->second.anchorsValid;
    }
    if (target.kind == CScriptWorld::TargetKind::Object) {
        if (std::find(environment.targettableObjects.begin(), environment.targettableObjects.end(),
                      target.handle) == environment.targettableObjects.end())
            return false;
        const auto object = std::find_if(environment.objects.begin(), environment.objects.end(),
                                         [&](const auto& item) { return item.handle == target.handle; });
        return object != environment.objects.end() && object->damage.visible && !object->damage.renderDamaged;
    }
    return false;
}

static bool turnPlayerToAim(CGame& runtime, const CVector& player, float& heading, float seconds) {
    const auto* environment = runtime.missionEnvironment;
    const bool ownsHeading =
        runtime.playerControl && runtime.grounded && runtime.health > 0 && runtime.occupiedVehicle < 0 &&
        runtime.vehicleAction == eVehicleAction::None && !runtime.playerWater.active &&
        !runtime.playerReaction.active() && !runtime.playerMelee.active && !runtime.jumpLaunching &&
        !runtime.extendedMovement.busy() && !PlayerBulletReactionOwnsMovement(runtime) &&
        runtime.debugMovement == eDebugMovement::Walking && runtime.entryTransition < 0 &&
        (!environment || (environment->control && !environment->inVehicle && !environment->playerArrested &&
                          !environment->cutscene.playing && !environment->playerPositionFrozen &&
                          !environment->playerWalkTask.active && environment->playerAttachedVehicle < 0 &&
                          !environment->activeVcsCharacterAttachment(0) &&
                          !environment->scriptedCharacterAnimations.count(0)));
    const CVector* target = nullptr;
    if (ownsHeading && runtime.equippedWeapon < runtime.weapons.size() &&
        runtime.weapons[runtime.equippedWeapon].fireType == 1) {
        if (runtime.freeAimActive)
            target = &runtime.freeAimTarget;
        else if (runtime.manualAimActive && runtime.manualAimMode == 11)
            target = &runtime.manualAimTarget;
        else if (revcsHasTarget(runtime))
            target = &runtime.targetPosition;
    }
    const auto releaseAimTurn = [&]() {
        if (runtime.playerTurn.aimDriven)
            runtime.playerTurn = {};
        runtime.playerAimTurning = false;
        return true;
    };
    if (!target || !std::isfinite(heading))
        return releaseAimTurn();
    const float dx = target->x - player.x, dy = target->y - player.y;
    if (!std::isfinite(dx) || !std::isfinite(dy) || std::hypot(dx, dy) < .001f) {
        return releaseAimTurn();
    }
    const auto& weapon = runtime.weapons[runtime.equippedWeapon];
    const bool armAim =
        (weapon.nativeFlags & 0x80u) != 0 && !NativeWeaponUsesTwoHands(runtime.crime.vcs, weapon.nativeId);
    const float reach = StandingWeaponAimArc(armAim);
    const float desired = std::atan2(dy, dx) / radians;
    const float difference = std::remainder(desired - heading, 360.0f);
    if (!runtime.playerAimTurning && std::fabs(difference) <= reach)
        return releaseAimTurn();
    const float rate = runtime.playerStats.valid && runtime.playerStats.headingChangeRate > 0
                           ? runtime.playerStats.headingChangeRate
                           : 7.5f;
    heading = VcsLawCombat::turn(heading, desired, rate, seconds);
    const float remaining = std::fabs(std::remainder(desired - heading, 360.0f));
    runtime.playerAimTurning = remaining > .001f;
    return remaining <= reach;
}

bool GameAimKeepsHeading(const CGame& runtime) {
    return false;
}

bool GameAimBlocksMovement(const CGame& runtime, bool fireHeld, bool aimHeld) {
    if (runtime.equippedWeapon < runtime.weapons.size()) {
        const auto& weapon = runtime.weapons[runtime.equippedWeapon];
        if (NativeWeaponUsesTwoHands(runtime.crime.vcs, weapon.nativeId) &&
            (runtime.playerAiming || runtime.manualAimActive || runtime.freeAimActive || fireHeld || aimHeld))
            return true;
    }
    if (GameAimKeepsHeading(runtime))
        return false;
    if (runtime.manualAimActive)
        return true;
    return revcsHasTarget(runtime) && runtime.equippedWeapon < runtime.weapons.size() &&
           !(runtime.weapons[runtime.equippedWeapon].nativeFlags & 0x80u);
}

bool GameTargetNativeRoot(const CGame& runtime, CVector& result) {
    if (!revcsHasTarget(runtime))
        return false;
    CVector point{};
    if (runtime.targetedDriverIdentity) {
        const auto slot = VcsFindTargetedDriver(runtime);
        if (slot == SIZE_MAX)
            return false;
        point = runtime.vehicles[slot].driverAim.root;
    } else if (runtime.targetedPed >= 0) {
        const auto& ped = runtime.pedestrians[size_t(runtime.targetedPed)];
        if (!ped.nativeRootValid)
            return false;
        point = ped.nativeRoot;
    } else {
        const auto& environment = *runtime.missionEnvironment;
        const auto target = environment.playerTarget;
        if (target.kind == CScriptWorld::TargetKind::Character) {
            const auto pose = runtime.missionCombat.find(target.handle);
            if (pose == runtime.missionCombat.end() || !pose->second.nativeRootValid)
                return false;
            point = pose->second.nativeRoot;
        } else if (target.kind == CScriptWorld::TargetKind::Object) {
            const auto object = std::find_if(environment.objects.begin(), environment.objects.end(),
                                             [&](const auto& item) { return item.handle == target.handle; });
            if (object == environment.objects.end())
                return false;
            point = {object->x, object->y, object->z};
        } else
            return false;
    }
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
        return false;
    result = point;
    return true;
}

void ClearGameTarget(CGame& runtime) {
    runtime.targetedDriverIdentity = 0;
    runtime.targetedPed = -1;
    runtime.targetPosition = {};
    runtime.targetVisible = false;
    runtime.targetLockRequested = false;
    runtime.playerAiming = false;
    runtime.targetWeapon = SIZE_MAX;
    runtime.targetIndicator.reset();
    if (runtime.missionEnvironment)
        runtime.missionEnvironment->playerTarget = {};
}

static void UpdateGameTarget(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& actors,
                             const CVector& player, float& heading, bool targetHeld, int cycleDirection = 0,
                             const CVector* cameraPosition = nullptr) {
    using TargetKind = CScriptWorld::TargetKind;
    const bool targetPressed = targetHeld && !runtime.targetLockRequested;
    const bool changedWeapon =
        runtime.targetWeapon != SIZE_MAX && runtime.targetWeapon != runtime.equippedWeapon;
    const bool releasingSprint =
        runtime.playerSprintActive;
    const bool aiming = targetHeld && CanAimGameWeapon(runtime) &&
                        !(releasingSprint && runtime.weapons[runtime.equippedWeapon].fireType != 0);
    const auto clear = [&]() {
        ClearGameTarget(runtime);
        // # A rejected or lost target is not another target-button press. It cannot silently acquire somebody else while the button stays down.
        runtime.targetLockRequested = targetHeld;
        runtime.playerAiming = aiming || runtime.freeAimActive;
        runtime.targetWeapon = runtime.equippedWeapon;
    };
    if (!aiming || (changedWeapon && !targetPressed) || !std::isfinite(heading) || !std::isfinite(player.x) ||
        !std::isfinite(player.y) || !std::isfinite(player.z)) {
        clear();
        return;
    }
    if (!targetPressed && !runtime.targetVisible) {
        clear();
        return;
    }
    runtime.targetLockRequested = targetHeld;
    runtime.playerAiming = true;
    runtime.targetWeapon = runtime.equippedWeapon;
    const auto& weapon = runtime.weapons[runtime.equippedWeapon];
    struct Candidate {
        int priority = 0, ambient = -1;
        float score = 0, distance = 0, angle = 0, healthRatio = 1;
        CScriptWorld::Target target;
        CVector root, position;
        uint64_t driverIdentity = 0;
    };
    std::vector<Candidate> candidates;
    const auto sameTarget = [&](int ambient, CScriptWorld::Target target, uint64_t driverIdentity = 0) {
        if (driverIdentity || runtime.targetedDriverIdentity)
            return driverIdentity != 0 && driverIdentity == runtime.targetedDriverIdentity;
        if (ambient >= 0)
            return ambient == runtime.targetedPed;
        if (!runtime.missionEnvironment || runtime.targetedPed >= 0)
            return false;
        const auto current = runtime.missionEnvironment->playerTarget;
        return target.kind != TargetKind::None && current.kind == target.kind &&
               current.handle == target.handle;
    };
    const float facing = heading * radians, forwardX = std::cos(facing), forwardY = std::sin(facing);
    const CVector eye{player.x, player.y, player.z + 1.0f};
    const auto modelOnScreen = [&](int32_t model, const CVector& position, float rotation) {
        if (!runtime.missionEnvironment || !runtime.missionEnvironment->sphereOnScreen)
            return false;
        const auto collision = world.collisionModels.find(uint32_t(model));
        if (collision == world.collisionModels.end())
            return false;
        const auto& bounds = collision->second;
        const float c = std::cos(rotation * radians), s = std::sin(rotation * radians);
        return runtime.missionEnvironment->sphereOnScreen(
            {position.x + c * bounds.boundingCenter.x - s * bounds.boundingCenter.y,
             position.y + s * bounds.boundingCenter.x + c * bounds.boundingCenter.y,
             position.z + bounds.boundingCenter.z},
            bounds.boundingRadius);
    };
    const auto addCandidate = [&](int ambient, CScriptWorld::Target target, const CVector& root,
                                  const CVector& point, int priority, float healthRatio, bool priorityBonus,
                                  bool missionCreated, bool onScreen, uint64_t driverIdentity = 0) {
        if (!targetPressed && !sameTarget(ambient, target, driverIdentity))
            return;
        if (!std::isfinite(root.x) || !std::isfinite(root.y) || !std::isfinite(root.z) ||
            !std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
            return;
        const float dx = root.x - player.x, dy = root.y - player.y, dz = root.z - player.z;
        const float distance = std::hypot(dx, dy);
        const bool retaining = runtime.targetVisible && sameTarget(ambient, target, driverIdentity);
        const bool punchThreat = !driverIdentity && (ambient >= 0 || target.kind == TargetKind::Character) &&
                                 TargetedPunchThreatEnabled(world) && IsTargetedPunchWeapon(weapon);
        const float lockRange = punchThreat ? std::max(5.0f, weapon.targetRange) : weapon.targetRange;
        if (std::hypot(distance, dz) > lockRange ||
            (!retaining && distance >= lockRange))
            return;
        const float angle =
            distance > 0 ? std::acos(std::clamp((dx * forwardX + dy * forwardY) / distance, -1.0f, 1.0f)) : 0;
        // # Keep the target as the player turns away.
        if (!retaining && (dx * forwardX + dy * forwardY < 0 || distance >= 40.0f ||
                           (!(weapon.nativeFlags & 0x80u) && std::fabs(dz) > distance)))
            return;
        float score = 0;
        {
            if (std::fabs(-dx * forwardY + dy * forwardX) < .15f)
                priority = std::max(priority, 7);
            score = angle * distance;
        }
        const CVector sight = driverIdentity ? point : CVector{root.x, root.y, root.z + 1.0f};
        // # Retail's acquisition ray tests buildings and objects, not other pedestrians or cars (0x1EF590). Include live scripted object COLs.
        if (TraceNativeSegmentCategories(world, eye, sight, true, false) < 1.0f)
            return;
        if (runtime.missionEnvironment)
            for (const auto& object : runtime.missionEnvironment->objects) {
                if (target.kind == TargetKind::Object && object.handle == target.handle)
                    continue;
                float fraction = 1;
                CVector normal;
                if (TraceScriptObject(world, object, eye, sight, fraction, normal) && fraction < 1)
                    return;
            }
        candidates.push_back(
            {priority, ambient, score, distance, angle, healthRatio, target, root, point, driverIdentity});
    };
    for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
        const auto& ped = runtime.pedestrians[index];
        if (ped.scriptHandle >= 0 || ped.health <= 0 || ped.state == ePedState::Dead || !ped.torsoValid ||
            !AmbientServiceRiderLockAllowed(runtime, ped.serviceVehicleIdentity))
            continue;
        const auto& root =
            ped.serviceVehicleIdentity && ped.nativeRootValid ? ped.nativeRoot : actors[index].position;
        const auto& point = ped.torso;
        int priority = ped.isPolice(world.paths.vcs)                                                     ? 3
                       : ped.weapon < runtime.weapons.size() && runtime.weapons[ped.weapon].nativeId > 0 ? 2
                                                                                                         : 0;
        if (ped.hostile && (ped.state == ePedState::Combat || ped.ranged.active || ped.melee.active))
            priority = 9;
        addCandidate(int(index), {}, root, point, priority, ambientHealthFraction(ped), true, false,
                     false);
    }
    if (weapon.fireType != 0)
        for (size_t slot = 0; slot < runtime.vehicles.size(); ++slot) {
            if (!AmbientDriverLockAllowed(runtime, slot))
                continue;
            const auto& vehicle = runtime.vehicles[slot];
            const auto& aim = vehicle.driverAim;
            const auto model = VehicleDriverModel(runtime, vehicle, uint32_t(slot));
            const bool known =
                model < runtime.pedestrianModelStats.size() && runtime.pedestrianModelStats[model].valid;
            const int priority = known && runtime.pedestrianModelStats[model].pedType == 6 ? 3 : 1;
            addCandidate(-1, {}, aim.root, aim.torso, priority, 1, true, false,
                         false,
                         aim.identity);
        }
    if (runtime.missionEnvironment) {
        auto& environment = *runtime.missionEnvironment;
        for (const auto& entry : environment.missionCharacters) {
            const auto& character = entry.second;
            if (!TargetCharacterAllowed(runtime, character))
                continue;
            const CVector root{character.x, character.y, character.z};
            const auto pose = runtime.missionCombat.find(entry.first);
            if (pose == runtime.missionCombat.end() || !pose->second.anchorsValid)
                continue;
            const auto& point = pose->second.torso;
            const auto aimed = environment.characterTargets.find(entry.first);
            const bool aimingAtPlayer = aimed != environment.characterTargets.end() &&
                                        aimed->second.kind == TargetKind::Character &&
                                        aimed->second.handle == 0;
            const bool attacking =
                aimingAtPlayer || (character.objectiveTarget == 0 &&
                                   (character.objective == 0x00E4 || character.objective == 0x00E5));
            bool attackingAlly = false;
            if (aimed != environment.characterTargets.end() && aimed->second.kind == TargetKind::Character) {
                const auto ally = environment.missionCharacters.find(aimed->second.handle);
                attackingAlly = ally != environment.missionCharacters.end() && ally->second.alive &&
                                ally->second.health > 0 && ally->second.leader == 0;
            }
            int priority = attacking                                        ? 9
                           : character.creationSource == 2 && attackingAlly ? 8
                           : character.creationSource == 2                  ? 5
                           : character.type == 6                            ? 3
                           : character.currentWeapon > 0                    ? 2
                           : character.vehicle >= 0                         ? 1
                                                                            : 0;
            priority = std::max(priority, std::clamp(character.behavior.targetPriority, 0, 9));
            addCandidate(-1, {TargetKind::Character, entry.first}, root, point, priority,
                         character.maximumHealth > 0 ? character.health / character.maximumHealth : 0,
                         !character.playerFriend || attacking, character.creationSource == 2,
                         false);
        }
        for (int32_t handle : environment.targettableObjects) {
            if (handle < 0)
                continue;
            const auto object = std::find_if(environment.objects.begin(), environment.objects.end(),
                                             [handle](const auto& item) { return item.handle == handle; });
            if (object == environment.objects.end() || !object->damage.visible || object->damage.renderDamaged)
                continue;
            const CVector root{object->x, object->y, object->z};
            addCandidate(-1, {TargetKind::Object, handle}, root, root, 4, 1, true, false,
                         false);
        }
    }
    const auto selected = std::find_if(candidates.begin(), candidates.end(), [&](const auto& candidate) {
        return sameTarget(candidate.ambient, candidate.target, candidate.driverIdentity);
    });
    const Candidate* chosen = selected == candidates.end() ? nullptr : &*selected;
    if (!chosen && targetPressed) {
        if (runtime.freeAimActive) {
            const auto& origin = runtime.freeAimOrigin;
            const auto& endpoint = runtime.freeAimTarget;
            const float dx = endpoint.x - origin.x, dy = endpoint.y - origin.y, dz = endpoint.z - origin.z;
            const float length = std::hypot(dx, dy, dz);
            if (std::isfinite(length) && length > .001f) {
                float bestDistance = std::numeric_limits<float>::infinity();
                float bestDepth = std::numeric_limits<float>::infinity();
                for (const auto& candidate : candidates) {
                    const float x = candidate.position.x - origin.x;
                    const float y = candidate.position.y - origin.y;
                    const float z = candidate.position.z - origin.z;
                    const float depth = (x * dx + y * dy + z * dz) / length;
                    if (depth < 0 || depth > length + 1.0f)
                        continue;
                    const float distance = std::sqrt(std::max(0.0f, x * x + y * y + z * z - depth * depth));
                    if (distance > .65f)
                        continue;
                    if (distance < bestDistance - .001f ||
                        (std::fabs(distance - bestDistance) <= .001f && depth < bestDepth)) {
                        chosen = &candidate;
                        bestDistance = distance;
                        bestDepth = depth;
                    }
                }
            }
        }
        // # Native non-firearm targeting first selects the nearest candidate in five metres (0x2D6C80). The firearm bitmap is 0xFFFF80000, IDs19..35.
        const bool closePass = (weapon.nativeId < 19 || weapon.nativeId > 35);
        if (closePass)
            for (const auto& candidate : candidates)
                if (candidate.distance < 5.0f && candidate.angle < 1.570796327f &&
                    (!chosen || candidate.distance < chosen->distance))
                    chosen = &candidate;
        if (!chosen)
            for (const auto& candidate : candidates)
                if (!chosen || candidate.priority > chosen->priority ||
                    (candidate.priority == chosen->priority && candidate.score < chosen->score))
                    chosen = &candidate;
    }
    if (!chosen) {
        clear();
        return;
    }
    runtime.targetedDriverIdentity = chosen->driverIdentity;
    if (chosen->driverIdentity && weapon.fireType == 1 && chosen->distance < 30.f)
        ThreatenVcsDriver(runtime, VcsFindTargetedDriver(runtime), eVcsDriverThreat::Aim);
    runtime.targetedPed = chosen->ambient;
    runtime.targetPosition = chosen->position;
    runtime.targetVisible = true;
    if (runtime.missionEnvironment)
        runtime.missionEnvironment->playerTarget = chosen->target;
    const uint32_t frame = runtime.missionEnvironment ? runtime.missionEnvironment->nativeFrameCounter
                                                      : uint32_t(std::max(0.0f, runtime.elapsed) * 50.0f);
    runtime.targetIndicator.update(chosen->ambient, chosen->driverIdentity ? 3 : uint8_t(chosen->target.kind),
                                   chosen->driverIdentity ? int32_t(chosen->driverIdentity & 0x7fffffffu)
                                                          : chosen->target.handle,
                                   chosen->healthRatio, frame);
    if (weapon.fireType == 0 || (weapon.fireType != 1 && !(weapon.nativeFlags & 0x80u)))
        heading = std::atan2(chosen->position.y - player.y, chosen->position.x - player.x) / radians;
    if (targetPressed && runtime.targetedPed >= 0) {
        CSoundEvent draw(eSound::Damage);
        draw.nativeSpeech = 0x74;
        StampCharacterSoundEvent(runtime, draw);
        runtime.soundEvents.push_back(draw);
        {
            CSoundEvent threatened(eSound::Damage);
            threatened.nativeSpeech = 0x76;
            threatened.speaker = runtime.targetedPed;
            threatened.position = actors[size_t(runtime.targetedPed)].position;
            threatened.positioned = true;
            StampCharacterSoundEvent(runtime, threatened);
            runtime.soundEvents.push_back(threatened);
        }
    }
}

void PrepareGameTarget(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& pedestrians,
                       const CVector& player, float& heading, bool targetHeld, int cycleDirection,
                       const CVector* cameraPosition) {
    if (!targetHeld && !runtime.freeAimActive && !runtime.manualAimActive)
        runtime.playerAimTurning = false;
    if (runtime.missionEnvironment && (runtime.missionEnvironment->playerWalkTask.active ||
                                       runtime.missionEnvironment->playerVehicleEntryTarget >= 0)) {
        runtime.playerAimTurning = false;
        ClearGameTarget(runtime);
        return;
    }
    if (!runtime.playerReaction.active())
        UpdateGameTarget(runtime, world, pedestrians, player, heading, targetHeld, cycleDirection,
                         cameraPosition);
}

void RestoreScriptProjectiles(CGame& runtime, float seconds) {
    runtime.projectiles.erase(std::remove_if(runtime.projectiles.begin(), runtime.projectiles.end(),
                                             [](const auto& projectile) { return projectile.scriptSlot >= 0; }),
                              runtime.projectiles.end());
    if (!runtime.missionEnvironment)
        return;
    auto& world = *runtime.missionEnvironment;
    for (size_t slot = 0; slot < world.scriptProjectiles.size(); ++slot) {
        auto& saved = world.scriptProjectiles[slot];
        if (!saved.active)
            continue;
        const auto weapon =
            std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                         [&](const auto& definition) { return definition.nativeId == saved.weaponType; });
        if (weapon == runtime.weapons.end())
            continue;
        CWeaponProjectile projectile;
        projectile.scriptSlot = int32_t(slot);
        projectile.position = {saved.position[0], saved.position[1], saved.position[2]};
        projectile.velocity = {saved.velocity[0], saved.velocity[1], saved.velocity[2]};
        projectile.weapon = size_t(weapon - runtime.weapons.begin());
        projectile.kind = vcsProjectileKind(saved.weaponType);
        if (ProjectileIsMine(projectile.kind))
            projectile.remaining = 1.0f;
        else if (saved.deadline < world.gameMilliseconds)
            projectile.remaining = 0;
        else
            projectile.remaining = float(saved.deadline - world.gameMilliseconds) * .001f + seconds + .000001f;
        projectile.damage = weapon->damage;
        projectile.radius = weapon->radius;
        projectile.gravity = saved.weaponType != 18 && !saved.settled;
        projectile.age = saved.age;
        projectile.trailTime = saved.trailTime;
        projectile.yaw = saved.yaw;
        projectile.settled = saved.settled;
        if (!saved.sequence) {
            saved.sequence = runtime.nextProjectileSequence++;
            if (!runtime.nextProjectileSequence)
                runtime.nextProjectileSequence = 1;
        } else if (saved.sequence >= runtime.nextProjectileSequence) {
            runtime.nextProjectileSequence = saved.sequence + 1;
            if (!runtime.nextProjectileSequence)
                runtime.nextProjectileSequence = 1;
        }
        projectile.sequence = saved.sequence;
        projectile.owner = VcsProjectileOwner(world, saved, runtime.pedestrians.size());
        runtime.projectiles.push_back(projectile);
    }
}

void StoreScriptProjectiles(CGame& runtime) {
    if (!runtime.missionEnvironment)
        return;
    for (const auto& projectile : runtime.projectiles) {
        if (projectile.scriptSlot < 0 ||
            size_t(projectile.scriptSlot) >= runtime.missionEnvironment->scriptProjectiles.size())
            continue;
        auto& saved = runtime.missionEnvironment->scriptProjectiles[size_t(projectile.scriptSlot)];
        saved.active = projectile.remaining > 0;
        saved.position = {projectile.position.x, projectile.position.y, projectile.position.z};
        saved.velocity = {projectile.velocity.x, projectile.velocity.y, projectile.velocity.z};
        saved.age = projectile.age;
        saved.trailTime = projectile.trailTime;
        saved.yaw = projectile.yaw;
        saved.settled = projectile.settled;
    }
}

static void UpdateVcsPoliceHeliWeapon(CGame& runtime, const CWorld& world,
                                      std::vector<CTrafficActor>& pedestrians,
                                      const std::vector<CTrafficActor>& vehicles, const CVector& player) {
    auto* environment = runtime.missionEnvironment;
    if (!environment)
        return;
    const auto definition =
        std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                     [](const auto& weapon) { return weapon.nativeId == 25 && weapon.fireType == 1; });
    if (definition == runtime.weapons.end())
        return;
    for (size_t slot = 0; slot < vehicles.size() && slot < runtime.vehicles.size(); ++slot) {
        auto& helicopter = runtime.vehicles[slot];
        if ((helicopter.nativeDefinition.modelId != 261) ||
            helicopter.nativeDefinition.nativeType != 4 || helicopter.scriptHandle != -261)
            continue;
        const uint32_t now = environment->gameMilliseconds;
        const bool playerAirborneVehicle =
            runtime.occupiedVehicle >= 0 && size_t(runtime.occupiedVehicle) < runtime.vehicles.size() &&
            runtime.vehicles[size_t(runtime.occupiedVehicle)].nativeDefinition.domain == eVehicleDomain::Air;
        if (!helicopter.aiActive || helicopter.aiMission != 27 || !helicopter.hasDriver ||
            helicopter.health <= 0 || helicopter.wrecked || !helicopter.visible ||
            int(slot) == runtime.occupiedVehicle || int(slot) == runtime.transitionVehicle ||
            helicopter.coopControlled || runtime.wanted < 3 || runtime.wanted > 6 ||
            PoliceIgnorePlayer(runtime) || runtime.health <= 0 || runtime.busted || runtime.wastedActive ||
            runtime.visibleArea != 0 || environment->cutscene.playing || playerAirborneVehicle) {
            helicopter.policeHeliAiming = false;
            continue;
        }
        auto target = runtime.playerTorsoValid ? runtime.playerTorso : chest(player);
        if (runtime.occupiedVehicle >= 0 && size_t(runtime.occupiedVehicle) < vehicles.size())
            target = vehicles[size_t(runtime.occupiedVehicle)].position;
        const auto& actor = vehicles[slot];
        const float angle = actor.yaw * radians;
        CVector muzzle{actor.position.x + std::cos(angle) * 3.5f, actor.position.y + std::sin(angle) * 3.5f,
                       actor.position.z - 1.0f};
        // # Use the live transform when available; the yaw-only fallback keeps the weapon functional while the model has not yet been rendered.
        if (slot < runtime.vehicleWorldMatrices.size()) {
            const auto& frame = runtime.vehicleWorldMatrices[slot];
            if (VcsPoliceHeliMuzzleFrameValid(frame, {actor.position.x, actor.position.y, actor.position.z}))
                muzzle = {frame[12] + frame[4] * 3.5f - frame[8], frame[13] + frame[5] * 3.5f - frame[9],
                          frame[14] + frame[6] * 3.5f - frame[10]};
        }
        const float horizontal = std::hypot(target.x - actor.position.x, target.y - actor.position.y);
        const float distance = separation(muzzle, target);
        if (!std::isfinite(horizontal) || !std::isfinite(distance) || distance < 3.01f || horizontal > 42.0f ||
            TraceNativeSegment(world, muzzle, target) < .995f) {
            helicopter.policeHeliAiming = false;
            continue;
        }
        if (!helicopter.policeHeliAiming || now < helicopter.policeHeliLastClock) {
            helicopter.policeHeliAiming = true;
            helicopter.policeHeliAimSince = now;
            helicopter.policeHeliNextShot = now;
        }
        helicopter.policeHeliLastClock = now;
        if (!VcsPoliceHeliCanShoot(now, helicopter.policeHeliAimSince, helicopter.policeHeliNextShot,
                                   runtime.wanted))
            continue;
        const CVector unit{(target.x - muzzle.x) / distance, (target.y - muzzle.y) / distance,
                           (target.z - muzzle.z) / distance};
        const CVector start{muzzle.x + unit.x * 3.0f, muzzle.y + unit.y * 3.0f, muzzle.z + unit.z * 3.0f};
        const float offsetX = float(int(environment->nextNativeRandom() & 255u) - 128) * .02f;
        const float offsetY = float(int(environment->nextNativeRandom() & 255u) - 128) * .02f;
        const CVector end{target.x + offsetX + unit.x * 3.0f, target.y + offsetY + unit.y * 3.0f,
                          target.z + unit.z * 3.0f};
        auto weapon = *definition;
        weapon.damage = 20.0f;
        muzzleFlash(runtime, muzzle, weapon.nativeId, eMuzzleOwner::Vehicle, int32_t(slot));
        applyWeaponSegment(runtime, world, pedestrians, player, muzzle, start, end, weapon, -1, nullptr,
                           &muzzle, true, int(slot));
        if (environment->audioSubsystemEnabled && environment->scriptSounds.size() < 4096) {
            CScriptWorld::ScriptSound sound;
            sound.id = 55;
            sound.vcsVehicleAudioEvent = 55;
            sound.position = {actor.position.x, actor.position.y, actor.position.z};
            environment->scriptSounds.push_back(sound);
        }
        const float random = float(environment->nextNativeRandom()) * (1.0f / 2147483648.0f);
        helicopter.policeHeliNextShot = now + (random < .15f ? 400u : 150u);
    }
}

void UpdateGameWeapons(CGame& runtime, const CWorld& world, std::vector<CTrafficActor>& actors, CVector& player,
                       float& heading, float cameraYaw, bool targetHeld, bool fire, bool reloadPressed,
                       float seconds, const std::vector<CTrafficActor>* vehicles, int driveBySide) {
    CFrameTraceScope timer(VcsSubsystem(eSubsystem::Weapons));
    runtime.driveBySide = 0;
    runtime.lastDriveByWeapon = SIZE_MAX;
    if (runtime.paused || runtime.pauseMenu || !std::isfinite(seconds) || seconds <= 0)
        return;
    UpdateMilitaryResponse(runtime, &world, player);
    if (runtime.missionEnvironment && runtime.occupiedVehicle >= 0 &&
        size_t(runtime.occupiedVehicle) < runtime.vehicles.size() && runtime.playerVehicleSeat < 0) {
        auto& environment = *runtime.missionEnvironment;
        const auto& vehicle = runtime.vehicles[size_t(runtime.occupiedVehicle)];
        if (environment.inVehicle && vehicle.nativeDefinition.modelId == 275) {
            const auto weapon = std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                                             [](const auto& value) { return value.nativeId == 35; });
            const auto rocketWeapon = std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                                                   [](const auto& value) { return value.nativeId == 18; });
            const bool reactionOwnsHunterInput =
                (runtime.playerReaction.active() &&
                 runtime.playerReaction.action != ePlayerReaction::CarGesture) ||
                environment.playerWalkTask.active || environment.playerVehicleEntryTarget >= 0 ||
                environment.remoteVehicle >= 0;
            const bool trigger = runtime.playerControl && environment.control && runtime.health > 0 &&
                                 !reactionOwnsHunterInput && (fire || VcsPadState(environment, 16) != 0);
            const bool rocketTrigger = runtime.playerControl && environment.control && runtime.health > 0 &&
                                       !reactionOwnsHunterInput && VcsPadState(environment, 15) != 0;
            if ((trigger || rocketTrigger) && vehicle.scriptHandle < 0 && environment.acquireOccupiedVehicle) {
                const int32_t handle = environment.acquireOccupiedVehicle();
                if (handle >= 0 && vehicle.scriptHandle == handle)
                    environment.occupiedMissionVehicle = handle;
            }
            auto missionVehicle = environment.missionVehicles.find(vehicle.scriptHandle);
            if (missionVehicle != environment.missionVehicles.end() && !missionVehicle->second.deleted) {
                const bool rocketReady = VcsHunterRockets::ready(
                    rocketTrigger, environment.gameMilliseconds, missionVehicle->second.lastHunterShot);
                if (rocketReady) {
                    std::string error;
                    if (rocketWeapon != runtime.weapons.end() &&
                        VcsHunterRockets::fire(environment, vehicle.scriptHandle,
                                                        std::min(seconds, 0.1f), error))
                        missionVehicle->second.lastHunterShot = environment.gameMilliseconds;
                } else if (vehicles && weapon != runtime.weapons.end() &&
                           VcsHunterCannon::playerShotReady(trigger, environment.gameMilliseconds,
                                                                     missionVehicle->second.lastHunterShot)) {
                    std::string error;
                    if (FireHunterGun(runtime, world, *vehicles, actors, vehicle.scriptHandle, error, &*weapon))
                        missionVehicle->second.lastHunterShot = environment.gameMilliseconds;
                }
            }
            fire = false;
        }
    }
    if (runtime.missionEnvironment && runtime.occupiedVehicle >= 0 &&
        !runtime.missionEnvironment->playerCanDoDriveBy)
        fire = false;
    const bool scriptedTaskOwnsInput =
        runtime.missionEnvironment && (runtime.missionEnvironment->playerWalkTask.active ||
                                       runtime.missionEnvironment->playerVehicleEntryTarget >= 0);
    const bool reactionOwnsInput =
        (runtime.playerReaction.active() && runtime.playerReaction.action != ePlayerReaction::CarGesture) ||
        scriptedTaskOwnsInput || PlayerBulletReactionActive(runtime);
    if (reactionOwnsInput) {
        fire = false;
        reloadPressed = false;
    }
    if (scriptedTaskOwnsInput) {
        targetHeld = false;
        ClearGameTarget(runtime);
    }
    UpdateKillFrenzy(runtime);
    if (runtime.missionEnvironment && runtime.missionEnvironment->remoteVehicle >= 0) {
        fire = false;
        targetHeld = false;
        reloadPressed = false;
    }
    const float dt = std::min(seconds, 0.1f);
    runtime.sniperTraceActive = false;
    updateVcsSniperBullets(runtime, world, actors, player, dt);

    updateEffects(runtime, world, actors, player, dt, vehicles);
    if (runtime.missionEnvironment && runtime.missionEnvironment->createScriptParticles) {
        auto& environment = *runtime.missionEnvironment;
        std::array<float, 3> camera{}, target{};
        const bool cameraKnown =
            environment.activeCameraVectors && environment.activeCameraVectors(camera, target);
        const auto ambient = UpdateAmbientParticles(
            runtime.ambientParticles, environment.gameMilliseconds, camera, environment.weatherState.current,
            environment.weatherState.rain, environment.hour, runtime.occupiedVehicle >= 0,
            cameraKnown && runtime.visibleArea == 0, environment.cutscene.playing, runtime.crime.vcs);
        for (unsigned index = 0; index < ambient.count; ++index) {
            const auto& effect = ambient.particles[index];
            CScriptWorld::ScriptParticle request;
            request.type = effect.type;
            request.position = effect.position;
            request.velocity = effect.velocity;
            const size_t before = runtime.particles.size();
            std::string ignored;
            if (environment.createScriptParticles({request}, ignored) && runtime.particles.size() > before)
                runtime.particles.back().coopSent = true;
        }
    }
    if (runtime.weapons.empty()) {
        ClearGameTarget(runtime);
        return;
    }
    if (vehicles)
        UpdateVcsPoliceHeliWeapon(runtime, world, actors, *vehicles, player);
    if (runtime.missionEnvironment) {
        auto& environment = *runtime.missionEnvironment;
        const bool onPhone = environment.mobilePhones.count(0) != 0;
        const bool hidden =
            runtime.occupiedVehicle >= 0 || runtime.vehicleAction != CGame::VehicleAction::None || onPhone;
        if (hidden && environment.playerSavedWeapon == 48 &&
            runtime.persistentWeapon() < runtime.weapons.size()) {
            environment.playerSavedWeapon = runtime.weapons[runtime.persistentWeapon()].nativeId;
        } else if (!hidden && environment.playerSavedWeapon != 48) {
            for (size_t index = 0; index < runtime.weapons.size() && index < runtime.inventory.size();
                 ++index) {
                if (runtime.weapons[index].nativeId == environment.playerSavedWeapon &&
                    runtime.inventory[index].owned) {
                    if (runtime.usingRiderWeapon())
                        runtime.riderWeapon.previous = index;
                    else
                        runtime.equippedWeapon = index;
                    environment.currentWeapon = environment.playerSavedWeapon;
                    break;
                }
            }
            environment.playerSavedWeapon = 48;
        }
        if (onPhone) {
            fire = false;
            reloadPressed = false;
            targetHeld = false;
        }
    }
    const auto advanceMelee = [&](CMeleeAttack& attack, int owner) {
        const bool valid =
            owner < 0
                ? runtime.health > 0 && !runtime.playerWater.active && runtime.occupiedVehicle < 0 &&
                      runtime.vehicleAction == eVehicleAction::None && runtime.grounded && !reactionOwnsInput &&
                      !PlayerBulletReactionActive(runtime) && runtime.equippedWeapon == attack.weapon
                : size_t(owner) < actors.size() && runtime.pedestrians[size_t(owner)].health > 0 &&
                      !runtime.pedestrians[size_t(owner)].water.active &&
                      !runtime.pedestrians[size_t(owner)].psychicControlled &&
                      !runtime.pedestrians[size_t(owner)].ragdoll.active &&
                      !(runtime.pedestrians[size_t(owner)].ragdoll.requested &&
                        !runtime.pedestrians[size_t(owner)].ragdoll.failed) &&
                      runtime.pedestrians[size_t(owner)].weapon == attack.weapon &&
                      !runtime.pedestrians[size_t(owner)].bulletReaction.active(runtime.elapsed) &&
                      !runtime.pedestrians[size_t(owner)].fleeActive &&
                      !PlayerReactionHoldsTarget(runtime.playerReaction, eReactionTargetKind::Ambient, owner,
                                                 runtime.pedestrians[size_t(owner)].stats.modelId);
        if (!attack.active) {
            attack.recovery = std::min(1.0f, attack.recovery + dt);
            return;
        }
        if (!valid || attack.weapon >= runtime.weapons.size()) {
            CancelMelee(attack);
            return;
        }
        const float previous = attack.elapsed;
        const auto step =
            StepMeleeClock(attack.elapsed, attack.duration, attack.contactTime, attack.contactApplied, dt);
        unsigned contacts = step.contact ? 1u : 0u;
        if (owner >= 0 ? runtime.weaponAi : fire)
            contacts += ChainsawFollowUps(runtime.weapons[attack.weapon], attack, previous);
        for (unsigned contact = 0; contact < contacts && attack.active; ++contact) {
            const auto origin = owner < 0 ? player : actors[size_t(owner)].position;
            const float facing = owner < 0 ? heading : actors[size_t(owner)].yaw;
            shoot(runtime, world, actors, player, origin, facing, attack.weapon, owner, attack.target, true,
                  attack.missionTarget);
        }
        if (step.finished) {
            attack.active = false;
            attack.recovery = 0;
        }
    };
    advanceMelee(runtime.playerMelee, -1);
    for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
        auto& ped = runtime.pedestrians[index];
        advanceMelee(ped.melee, int(index));
    }
    if (runtime.equippedWeapon < runtime.weapons.size())
        AdvanceCrouchWeaponPose(runtime, 0, runtime.playerCrouchPose, runtime.weapons[runtime.equippedWeapon],
                                fire);
    runtime.inventory.resize(runtime.weapons.size());
    if (runtime.playerReloadWeapon != SIZE_MAX && runtime.playerReloadWeapon != runtime.equippedWeapon) {
        // # Cancelling a reload by swapping weapons must not leave the old weapon's reload association active when it is equipped again.
        if (runtime.playerReloadWeapon == runtime.riderWeapon.index)
            runtime.riderWeapon.rounds.reloading = 0.0f;
        else if (runtime.playerReloadWeapon < runtime.inventory.size())
            runtime.inventory[runtime.playerReloadWeapon].reloading = 0.0f;
        runtime.playerReloadWeapon = SIZE_MAX;
        runtime.playerReloadClipSeconds = runtime.playerReloadElapsed = 0.0f;
    }
    for (size_t index = 0; index < runtime.inventory.size(); ++index) {
        auto& inventory =
            index == runtime.riderWeapon.index ? runtime.riderWeapon.rounds : runtime.inventory[index];

        inventory.cooldown = std::max(0.0f, inventory.cooldown - dt);
        if (inventory.reloading > 0) {
            if (index == runtime.equippedWeapon && runtime.playerReloadWeapon == SIZE_MAX &&
                runtime.weapons[index].fireType) {
                // # A pre-update SC63 save may contain only the ammunition timer. Restore the visual clock without replaying the reload sound.
                const float clip = PlayerNativeReloadDuration(runtime, runtime.weapons[index]);
                runtime.playerReloadWeapon = index;
                runtime.playerReloadClipSeconds = clip;
                runtime.playerReloadElapsed = std::max(0.0f, clip - inventory.reloading);
                inventory.reloading = std::max(0.0f, clip - runtime.playerReloadElapsed);
            }
            const float previous = inventory.reloading;
            inventory.reloading = std::max(0.0f, previous - dt);
            if (index == runtime.playerReloadWeapon) {
                runtime.playerReloadElapsed =
                    std::min(runtime.playerReloadClipSeconds, runtime.playerReloadElapsed + dt);
                if (runtime.playerReloadElapsed >= runtime.playerReloadClipSeconds * 0.9f)
                    inventory.magazine = std::min(runtime.weapons[index].clipSize, inventory.ammunition);
            }
            if (!inventory.reloading)
                inventory.magazine = std::min(runtime.weapons[index].clipSize, inventory.ammunition);
        }
    }
    if (runtime.playerReloadWeapon != SIZE_MAX && (runtime.playerReloadWeapon >= runtime.inventory.size() ||
                                                   runtime.heldWeaponInventory().reloading <= 0)) {
        runtime.playerReloadWeapon = SIZE_MAX;
        runtime.playerReloadClipSeconds = runtime.playerReloadElapsed = 0.0f;
    }
    for (auto& trace : runtime.shotTraces)
        trace.remaining -= dt;
    runtime.shotTraces.erase(std::remove_if(runtime.shotTraces.begin(), runtime.shotTraces.end(),
                                            [](const auto& trace) { return trace.remaining <= 0; }),
                             runtime.shotTraces.end());
    if (runtime.pickupsEnabled) {
        refreshRandomStreetWeapons(runtime, world, player);
        for (auto& pickup : runtime.pickups) {
            pickup.respawn = std::max(0.0f, pickup.respawn - dt);
            if (pickup.ammunition > 0 && !pickup.respawn && runtime.health > 0 && runtime.occupiedVehicle < 0 &&
                separation(player, pickup.position) < 1.3f) {
                GiveWeapon(runtime, pickup.weapon, pickup.ammunition);
                pickup.ammunition = 0;
                sound(runtime, eSound::WeaponPickup, pickup.position, int(pickup.weapon));
            }
        }
    }
    UpdateMissionCombat(runtime, world, actors, player, dt);
    runtime.pickups.erase(std::remove_if(runtime.pickups.begin(), runtime.pickups.end(),
                                         [&](const auto& pickup) {
                                             return pickup.ammunition <= 0 ||
                                                    separation(player, pickup.position) > 220;
                                         }),
                          runtime.pickups.end());
    if (!runtime.playerReaction.holding())
        UpdateGameTarget(runtime, world, actors, player, heading, targetHeld);
    if (!turnPlayerToAim(runtime, player, heading, dt))
        fire = false;
    const bool playerHitReaction = PlayerBulletReactionActive(runtime);
    if (reloadPressed && runtime.occupiedVehicle < 0 && !playerHitReaction && PlayerWeaponInputAllowed(runtime))
        ReloadWeapon(runtime);
    const bool seatedFire = PlayerAimingDriveBy(runtime) && runtime.playerMuzzleValid;
    if (driveBySide && vehicles && runtime.occupiedVehicle >= 0 &&
        size_t(runtime.occupiedVehicle) < vehicles->size()) {
        runtime.lastDriveByWeapon = PlayerDriveByWeapon(runtime);
        if (runtime.lastDriveByWeapon != SIZE_MAX)
            runtime.driveBySide = driveBySide < 0 ? -1 : 1;
    }
    CVector sideMuzzle{};
    float sideYaw = 0;
    if (runtime.driveBySide && fire) {
        const auto& car = (*vehicles)[size_t(runtime.occupiedVehicle)];
        sideMuzzle = DriveByMuzzle(runtime, car);
        sideYaw = car.yaw - 90.f * float(runtime.driveBySide);
        if (!std::isfinite(sideYaw) || !finitePowerPosition(sideMuzzle))
            fire = false;
    }
    const size_t firingWeapon = runtime.driveBySide ? runtime.lastDriveByWeapon : runtime.equippedWeapon;
    if (fire && !playerHitReaction && !runtime.playerWater.active && runtime.entryTransition < 0 &&
        runtime.playerCoughTime <= 0 && runtime.playerControl && runtime.health > 0 &&
        (runtime.occupiedVehicle < 0 || seatedFire || runtime.driveBySide) &&
        firingWeapon < runtime.weapons.size()) {
        const auto& weapon = runtime.weapons[firingWeapon];
        auto& inventory = runtime.driveBySide ? runtime.inventory[firingWeapon] : runtime.heldWeaponInventory();
        const int32_t detonatorId = 36;
        if (inventory.cooldown <= 0 && inventory.reloading <= 0 &&
            (!runtime.usingRiderWeapon() || inventory.ammunition > 0) &&
            (weapon.fireType != 0 || !runtime.playerMelee.active) &&
            (weapon.fireType != 2 || weapon.nativeId == detonatorId || runtime.projectiles.size() < 64)) {
            if (weapon.nativeId == detonatorId && weapon.fireType != 4) {
                // # The retail detonator is a trigger, not a thrown projectile.
                if (runtime.missionEnvironment) {
                    auto& environment = *runtime.missionEnvironment;
                    for (auto& entry : environment.missionVehicles) {
                        auto& car = entry.second;
                        if (car.deleted || car.wrecked || car.bombType != 3 || car.bombOwner != 0)
                            continue;
                        std::string error;
                        ExplodeScriptVehicle(environment, entry.first, error, runtime.crime.vcs);
                    }
                }
                inventory.cooldown = std::max(.1f, weapon.interval);
                ++runtime.playerShotSerial;
                runtime.playerLastShotTime = runtime.elapsed;
            } else if (weapon.fireType == 4 && weapon.nativeId == (38)) {
                // # The native camera has a zero-sized clip, but consumes one film exposure from total ammunition and reloads between photographs.
                if (inventory.owned && inventory.ammunition > 0 && TakePhotograph(runtime, world)) {
                    --inventory.ammunition;
                    inventory.cooldown = std::max(.1f, weapon.interval);
                    runtime.playerLastShotTime = runtime.elapsed;
                    if (inventory.ammunition > 0)
                        inventory.reloading = weapon.reloadSeconds;
                    else {
                        runtime.manualAimActive = false;
                        runtime.manualAimMode = 0;
                        if (runtime.missionEnvironment) {
                            const bool resetRequested = runtime.missionEnvironment->manualAim.resetRequested;
                            runtime.missionEnvironment->manualAim = {};
                            runtime.missionEnvironment->manualAim.resetRequested = resetRequested;
                        }
                    }
                }
            } else if (weapon.fireType && inventory.magazine <= 0)
                StartPlayerReload(runtime, firingWeapon);
            else if (runtime.driveBySide ||
                     (!(runtime.manualAimActive &&
                        (runtime.manualAimMode == 46 || runtime.manualAimMode == 47)) &&
                      PrepareCrouchShot(runtime, 0, runtime.playerCrouchPose, weapon) == 1)) {
                if (runtime.driveBySide) {
                    shoot(runtime, world, actors, player, sideMuzzle, sideYaw, firingWeapon, -1, -1, false, -1,
                          &sideMuzzle);
                } else {
                    shoot(runtime, world, actors, player, player, heading, firingWeapon, -1,
                          runtime.targetedPed);
                }
                const bool gunshot = weapon.fireType != 0;
                if (gunshot)
                    for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size();
                         ++index) {
                        auto& witness = runtime.pedestrians[index];
                        if (witness.health > 0 && !witness.zombie.active && !witness.hostile &&
                            !witness.fortBaxterSoldier && !witness.isPolice(runtime.crime.vcs) &&
                            separation(player, actors[index].position) < 30 && !witness.fleeActive)
                            witness.startFlee(player, 4, true);
                    }
                if (weapon.fireType != 0 || runtime.playerMelee.active)
                    inventory.cooldown = weapon.nativeId == 11 && runtime.playerMelee.planted()
                                             ? runtime.playerMelee.duration
                                             : weapon.interval;
                if (weapon.fireType) {
                    --inventory.magazine;
                    if (inventory.ammunition > 0)
                        --inventory.ammunition;
                }
            }
        }
    }
    UpdatePoliceCrime(runtime, world, actors, player, dt);
    CVector arrestPosition = player;
    const bool playerKnockedDown =
        runtime.playerBulletReaction.knockdown && !runtime.playerBulletReaction.dying &&
        runtime.elapsed >= runtime.playerBulletReaction.startedAt &&
        (runtime.playerBulletReaction.fall.grounded || runtime.playerBulletReaction.fall.recovering);
    const bool resistingArrest = fire && !playerKnockedDown;
    bool arrestEligible = runtime.occupiedVehicle < 0 ? playerKnockedDown : false;
    const float groundArrestDistance = VcsLawTask::arrestDistance(world.paths.vcs);
    float arrestDistance = groundArrestDistance;
    bool nativeDoorArrest = false;
    if (runtime.occupiedVehicle >= 0 && size_t(runtime.occupiedVehicle) < runtime.movementCars.size() &&
        size_t(runtime.occupiedVehicle) < runtime.vehicles.size()) {
        const auto& vehicle = runtime.vehicles[size_t(runtime.occupiedVehicle)];
        const auto& obstacle = runtime.movementCars[size_t(runtime.occupiedVehicle)];
        const auto& native = vehicle.nativeDefinition;
        const unsigned seat = runtime.playerVehicleSeat < 0 ? 0u : unsigned(runtime.playerVehicleSeat + 1);
        const bool rear = seat >= 2, right = seat % 2 == 1;
        const auto frame = VehicleMatrixProduct(
            VehicleMeshFrame(native, {obstacle.position.x, obstacle.position.y, obstacle.position.z},
                                      obstacle.yaw, native.previewMinimumZ, vehicle.suspension,
                                      vehicle.bodyRoll - vehicle.roadRoll,
                                      vehicle.bodyPitch + vehicle.roadPitch),
            native.previewRoot);
        std::array<float, 3> door{};
        float originOffset = 0;
        nativeDoorArrest =
            native.nativeType == 0 && native.hasNativeDoorRoots && native.hasNativeDummies &&
            runtime.missionEnvironment && runtime.missionEnvironment->characterOriginOffset &&
            runtime.missionEnvironment->characterOriginOffset(0, originOffset) &&
            VcsHelicopterDoorPosition(
                frame, native.nativeDoorRoots[rear ? 1u : 0u],
                native.dummyPositions[(rear ? 5u : 4u)],
                native.vanVehicle() && rear ? 0 : native.seatOffset, right, door);
        if (nativeDoorArrest) {
            arrestPosition = {door[0], door[1], door[2] - originOffset};
            // # The recovered door-seek test uses 0.5 units. The carjack/drag callback is not represented by the host's arrest trigger yet.
            arrestDistance = .5f;
            CVehicleAccessState access;
            access.vcs = native.vcsModelLayout;
            access.doorLock = vehicle.doorLock;
            access.wrecked = vehicle.wrecked;
            access.carried = vehicle.craneCarried;
            access.visible = vehicle.visible;
            access.upZ = frame[10];
            access.velocity = {vehicle.speed, vehicle.lateralSpeed, vehicle.verticalSpeed};
            access.angularVelocity = vehicle.angularVelocity;
            access.driverProtected =
                runtime.missionEnvironment && runtime.missionEnvironment->playerCantBeDraggedOut;
            arrestEligible = obstacle.collisionEnabled && native.numberOfDoors > 0 &&
                             RetailVehicleCanEnter(access) &&
                             runtime.vehicleAction == CGame::VehicleAction::None;
        } else {
            // # Keep the pre-existing unsupported vehicle branch intact until its paired animation/door model has been recovered.
            const auto seatPosition = native.seatPosition(0);
            const float angle = obstacle.yaw * radians,
                        side = std::max(vehicle.halfWidth, std::fabs(seatPosition[0])) + .35f;
            arrestPosition = {obstacle.position.x + std::cos(angle) * seatPosition[1] - std::sin(angle) * side,
                              obstacle.position.y + std::sin(angle) * seatPosition[1] + std::cos(angle) * side,
                              obstacle.position.z};
            arrestDistance = 1.4f;
            arrestEligible = obstacle.collisionEnabled && native.numberOfDoors > 0 &&
                             std::fabs(vehicle.speed) < .35f &&
                             runtime.vehicleAction == CGame::VehicleAction::None;
        }
    }
    auto contactObstacles = PedContactObstacles(runtime, &world);
    const auto* gangGame = runtime.missionEnvironment;
    const bool policePursuing =
        gangGame && runtime.weaponAi &&
        VcsPoliceDispatch::mayPursue(runtime.wanted, PoliceIgnorePlayer(runtime), runtime.playerControl,
                                           runtime.busted, runtime.wastedActive, runtime.health,
                                           runtime.visibleArea) &&
        (std::any_of(runtime.pedestrians.begin(),
                     runtime.pedestrians.begin() + std::min(runtime.pedestrians.size(), actors.size()),
                     [&](const auto& officer) {
                         return officer.policePursuing && officer.isPolice(runtime.crime.vcs) &&
                                officer.health > 0 && officer.renderAlpha > 0;
                     }) ||
         std::any_of(runtime.vehicles.begin(), runtime.vehicles.end(), [](const auto& vehicle) {
             return vehicle.policePursuing && vehicle.hasDriver && vehicle.health > 0 && !vehicle.wrecked;
         }));
    const bool gangConflict = gangGame && runtime.extendedHaitianGang.available &&
                              VcsTurfUnlocked(world.paths.vcs, runtime.extendedAndSaFeatures,
                                              gangGame->passedMissions, gangGame->empireSites);
    for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
        auto& ped = runtime.pedestrians[index];
        // # Every early exit releases the autonomous stance. This includes lost targets, disabled weapon AI, and reactions that own the ped.
        struct AmbientCrouchGuard {
            CPed& ped;
            float dt;
            bool keep = false;
            ~AmbientCrouchGuard() {
                if (keep)
                    return;
                ped.extendedCrouch = false;
                ped.extendedCrouchBlend = std::max(0.0f, ped.extendedCrouchBlend - 4.0f * dt);
                if (ped.extendedCrouchBlend == 0)
                    ped.extendedCrouchTime = 0;
            }
        } crouchGuard{ped, dt};
        ped.gangRivalIdentity = 0;

        ped.combatSpeed = 0;
        ped.lawCombatAim = false;
        ped.lawCoverDuck = false;
        if (ped.psychicControlled || ped.ragdoll.active || (ped.ragdoll.requested && !ped.ragdoll.failed)) {
            ped.melee = {};
            ped.ranged = {};
            ped.fireFlash = 0;
            ped.lawTask = {};
            ped.lawCover = {};
            ped.contact.clear();
            continue;
        }
        if (runtime.busted && runtime.arrestOfficer == int(index) && ped.lawArrestTime >= 0 && ped.health > 0) {
            ped.melee = {};
            ped.ranged = {};
            ped.fireFlash = 0;
            ped.lawCover = {};
            actors[index].yaw =
                std::atan2(player.y - actors[index].position.y, player.x - actors[index].position.x) / radians;
            continue;
        }
        if (!runtime.busted)
            ped.lawArrestTime = -1;
        if (ped.health <= 0 || ped.water.active || ped.fleeActive) {
            ped.lawCover = {};
            ped.lawSeekNode = UINT32_MAX;
            ped.lawBlockedNode = UINT32_MAX;
            ped.lawSeekBlockedSeconds = 0;
            ped.lawTarget = {};
        }
        if (ped.renderAlpha == 0 || (ped.scriptHandle >= 0 && runtime.missionEnvironment &&
                                     runtime.missionEnvironment->missionCharacters.count(ped.scriptHandle)))
            continue;
        ped.fireFlash = std::max(0.0f, ped.fireFlash - dt);
        ped.weaponCooldown = std::max(0.0f, ped.weaponCooldown - dt);
        if (ped.health > 0 && !ped.water.active && ped.bulletReaction.knockdown) {
            ped.melee = {};
            ped.ranged = {};
            ped.lawTask = {};
            ped.lawCover = {};
            ped.lawSeekNode = UINT32_MAX;
            ped.lawBlockedNode = UINT32_MAX;
            ped.lawSeekBlockedSeconds = 0;
            ped.contact.clear();
            ped.fireFlash = 0;
            continue;
        }
        if (PlayerReactionHoldsTarget(runtime.playerReaction, eReactionTargetKind::Ambient, int32_t(index),
                                      ped.stats.modelId)) {
            ped.melee = {};
            ped.ranged = {};
            continue;
        }
        const bool nativeReload = ped.ranged.active && (ped.ranged.reloadPending || ped.ranged.reloading);
        if (ped.reloading > 0 || nativeReload) {
            if (nativeReload)
                ped.reloading -= dt;
            else {
                ped.reloading = std::max(0.0f, ped.reloading - dt);
                if (!ped.reloading && ped.weapon < runtime.weapons.size())
                    ped.magazine = std::min(runtime.weapons[ped.weapon].clipSize, ped.ammunition);
            }
        }
        const int faction = AmbientGangIdentity(ped);
        if (faction >= 0 || ped.gangPoliceSupport) {
            const bool configured = gangGame && faction >= 0 && size_t(faction) < gangGame->gangs.size() &&
                                    gangGame->gangs[size_t(faction)].attackWithPolice;
            const bool seesPlayer = configured && policePursuing && !ped.hostile &&
                                    separation(actors[index].position, player) <= float(ped.stats.view) &&
                                    visible(world, actors[index].position, player);
            UpdateGangPoliceSupport(ped, configured, policePursuing,
                                    GangPlayerProtected(runtime, ped.stats.pedType), seesPlayer);
        }
        int rival = VcsPoliceFindAssailant(runtime, index, actors.size());
        const int32_t missionRival = VcsPoliceFindMissionAssailant(runtime, index);
        constexpr int haitian = CExtendedHaitianGang::populationKind;
        if (rival < 0 && missionRival < 0 && gangConflict && (faction == 4 || faction == haitian) &&
            AmbientGangAvailable(ped) && !ped.personallyProvoked && !ped.gangPoliceSupport) {
            float nearest = 30.0f;
            for (size_t other = 0; other < actors.size() && other < runtime.pedestrians.size(); ++other) {
                const auto& target = runtime.pedestrians[other];
                const int targetFaction = AmbientGangIdentity(target);
                if (other == index || !AmbientGangAvailable(target) ||
                    !ExtendedGangRivals(true, faction == 4, faction == haitian, targetFaction == 4,
                                        targetFaction == haitian))
                    continue;
                const float distance = separation(actors[index].position, actors[other].position);
                if (distance < nearest && visible(world, actors[index].position, actors[other].position)) {
                    nearest = distance;
                    rival = int(other);
                }
            }
            if (rival >= 0) {
                auto& target = runtime.pedestrians[size_t(rival)];
                if (!target.speechIdentity)
                    target.speechIdentity = NewCharacterSpeechIdentity();
                ped.gangRivalIdentity = target.speechIdentity;
            }
        }
        const bool fleeingFire =
            rival >= 0 && ped.fleeActive &&
            std::any_of(runtime.effects.begin(), runtime.effects.end(), [&](const auto& effect) {
                return effect.kind == eParticleKind::Flame && effect.remaining > 0 && effect.damage > 0 &&
                       separation(ped.fleePosition, effect.position) < .01f;
            });
        if (rival >= 0 && ped.fleeActive && !ped.fleeFromPlayer && !fleeingFire &&
            separation(ped.fleePosition, actors[size_t(rival)].position) < 2.0f)
            ped.clearFlee();
        if (ped.health > 0 && !ped.water.active) {
            if ((rival >= 0 || missionRival >= 0 || ped.gangPoliceSupport) && !ped.fleeActive) {
                if (faction >= 0) {
                    LeaveGangPatrol(ped);
                    if (ped.routine.active())
                        InterruptAmbientRoutine(runtime, index);
                }
                ped.state = ePedState::Combat;
            } else if (!ped.hostile && ped.state == ePedState::Combat && !ped.melee.active &&
                       !ped.ranged.active)
                ped.state = ePedState::Walk;
        }
        if (ped.serviceVehicleIdentity || ped.water.active || ped.health <= 0 || ped.coughTime > 0 ||
            !runtime.weaponAi || (!ped.hostile && rival < 0 && missionRival < 0) || ped.fleeActive ||
            ped.threatWaiting || ped.weapon >= runtime.weapons.size() ||
            (runtime.health <= 0 && rival < 0 && missionRival < 0)) {
            cancelNpcRangedAttack(runtime, ped, dt);
            ped.lawTask = {};
            ped.lawTarget = {};
            continue;
        }
        const auto& weapon = runtime.weapons[ped.weapon];
        const bool law = ped.isPolice(world.paths.vcs);
        if (ped.melee.active) {
            ped.combatSpeed = 0;
            actors[index].yaw = ped.melee.heading;
            continue;
        }
        if (ped.ranged.active && ped.ranged.weapon != ped.weapon)
            ped.ranged = {};
        const bool pursuingPlayer = rival < 0 && missionRival < 0 && ped.policePursuing;
        const bool playerTarget = rival < 0 && missionRival < 0;
        int targetVehicleSlot = playerTarget ? runtime.occupiedVehicle : -1;
        if (rival >= 0 && runtime.pedestrians[size_t(rival)].serviceVehicleIdentity) {
            const uint64_t identity = runtime.pedestrians[size_t(rival)].serviceVehicleIdentity;
            for (size_t slot = 0; slot < runtime.vehicles.size(); ++slot)
                if (runtime.vehicles[slot].serviceCrewIdentity == identity) {
                    targetVehicleSlot = int(slot);
                    break;
                }
        } else if (missionRival >= 0 && runtime.missionEnvironment) {
            const auto target = runtime.missionEnvironment->missionCharacters.find(missionRival);
            if (target != runtime.missionEnvironment->missionCharacters.end() && target->second.vehicle >= 0 &&
                !target->second.attached) {
                const auto vehicle = runtime.missionEnvironment->missionVehicles.find(target->second.vehicle);
                if (vehicle != runtime.missionEnvironment->missionVehicles.end())
                    targetVehicleSlot = vehicle->second.spawnedSlot;
            }
        }
        const bool nativeArmedLaw = law && weapon.fireType != 0 && targetVehicleSlot < 0;
        if (!nativeArmedLaw) {
            ped.lawTask = {};
            ped.lawCover = {};
        }
        if (!law) {
            ped.lawSeekNode = UINT32_MAX;
            ped.lawBlockedNode = UINT32_MAX;
            ped.lawTarget = {};
        }
        const bool arrestApproach = pursuingPlayer && arrestEligible && !resistingArrest &&
                                    (weapon.fireType == 0 || playerKnockedDown || runtime.occupiedVehicle >= 0);
        if (arrestApproach) {
            ped.melee = {};
            ped.ranged = {};
            ped.fireFlash = 0;
            ped.lawTask.phase = VcsLawTask::Phase::Arrest;
            if (separation(actors[index].position, arrestPosition) < arrestDistance)
                continue;
        }
        CVector pursuitPosition = rival >= 0       ? actors[size_t(rival)].position
                                  : arrestApproach ? arrestPosition
                                                   : player;
        if (missionRival >= 0 && runtime.missionEnvironment) {
            const auto found = runtime.missionEnvironment->missionCharacters.find(missionRival);
            if (found != runtime.missionEnvironment->missionCharacters.end())
                pursuitPosition = {found->second.x, found->second.y, found->second.z};
        }
        if (law) {
            auto kind = ePoliceTargetKind::Player;
            uint64_t identity = 0;
            if (rival >= 0) {
                auto& target = runtime.pedestrians[size_t(rival)];
                if (!target.speechIdentity)
                    target.speechIdentity = NewCharacterSpeechIdentity();
                kind = ePoliceTargetKind::Ambient;
                identity = target.speechIdentity;
            } else if (missionRival >= 0 && runtime.missionEnvironment) {
                auto& target = runtime.missionEnvironment->missionCharacters.at(missionRival);
                if (!target.speechIdentity)
                    target.speechIdentity = NewCharacterSpeechIdentity();
                kind = ePoliceTargetKind::Mission;
                identity = target.speechIdentity;
            }
            if (ped.lawTarget.select(kind, identity, missionRival)) {
                ped.lawTask = {};
                ped.lawCover = {};
                ped.ranged = {};
                ped.fireFlash = 0;
                ped.lawSeekNode = UINT32_MAX;
                ped.lawBlockedNode = UINT32_MAX;
                ped.lawSeekBlockedSeconds = 0;
            }
        }
        bool canSee = (!pursuingPlayer || ped.policeCanSeePlayer) &&
                      (law ? PoliceLineOfSight(runtime, world, chest(actors[index].position),
                                               chest(pursuitPosition), targetVehicleSlot)
                           : visible(world, actors[index].position, pursuitPosition));
        if (pursuingPlayer && !canSee) {
            if (!ped.policeLastKnownPositionValid) {
                ped.ranged = {};
                ped.fireFlash = 0;
                ped.lawTask.phase = VcsLawTask::Phase::Seek;
                continue;
            }
            pursuitPosition = ped.policeLastKnownPosition;
        }
        if (law) {
            if (canSee)
                ped.lawTarget.observe(pursuitPosition, runtime.elapsed);
            else if (!pursuingPlayer) {
                const float memory = VcsPoliceResponse::OfficerPursuitMemory;
                if (!ped.lawTarget.remembered(runtime.elapsed, memory)) {
                    cancelNpcRangedAttack(runtime, ped, dt);
                    ped.fireFlash = 0;
                    ped.lawTask.phase = VcsLawTask::Phase::Seek;
                    continue;
                }
                pursuitPosition = ped.lawTarget.position;
            }
        }
        float distance = separation(actors[index].position, pursuitPosition);
        const bool arrivedAtSearch = law && !canSee && distance <= 1.0f;
        CVector chasePosition = pursuitPosition;
        uint32_t chaseNode = UINT32_MAX;
        if (law && !arrivedAtSearch) {
            const auto& current = actors[index];
            const uint16_t seed = uint16_t(current.routeSeed);
            // # A visible target still has the exact chest ray tested above. Lost targets may have switched to a last-known position.
            if (canSee || PoliceLineOfSight(runtime, world, chest(current.position), chest(pursuitPosition),
                                            targetVehicleSlot)) {
                ped.lawSeekNode = UINT32_MAX;
                ped.lawBlockedNode = UINT32_MAX;
            } else if (ped.lawSeekNode >= world.paths.nodes.size() ||
                       world.paths.nodes[ped.lawSeekNode].disabled ||
                       world.paths.nodes[ped.lawSeekNode].vehicle || world.paths.nodes[ped.lawSeekNode].water)
                ped.lawSeekNode = VcsLawNavigation::seekNode(world.paths, current.position,
                                                                   pursuitPosition, seed, ped.lawBlockedNode);
            if (ped.lawSeekNode < world.paths.nodes.size()) {
                chaseNode = ped.lawSeekNode;
                chasePosition = VcsLawNavigation::widthAdjusted(world.paths.nodes[chaseNode], seed);
            }
        }
        bool seekingCover = false, holdingCover = false;
        ped.lawCover = {};
        auto& actor = actors[index];
        const auto chaseStart = actor.position;
        VcsLawTask::Input lawInput;
        if (nativeArmedLaw) {
            if (ped.lawTask.weapon != ped.weapon) {
                ped.lawTask = {};
                ped.lawTask.weapon = ped.weapon;
            }
            lawInput.now = runtime.missionEnvironment ? runtime.missionEnvironment->gameMilliseconds
                                                      : uint32_t(runtime.elapsed * 1000.0f);
            lawInput.distance = distance;
            lawInput.range = weapon.range;
            lawInput.visible = canSee;
            lawInput.targetGettingUp = playerTarget && playerKnockedDown;
            lawInput.targetEntering = playerTarget && (runtime.vehicleAction == eVehicleAction::Enter ||
                                                       runtime.vehicleAction == eVehicleAction::Hijack);
            lawInput.arrest = arrestApproach;
            VcsLawTask::update(ped.lawTask, lawInput, [&](uint32_t limit) {
                if (runtime.missionEnvironment)
                    return NativeRandomRangeFromValue(runtime.missionEnvironment->nextNativeRandom(), limit);
                return NativeRandomRange(runtime.combatRandom, limit);
            });
        }
        const bool nativeAim =
            nativeArmedLaw && !seekingCover && ped.lawTask.phase == VcsLawTask::Phase::Aim;
        const bool nativeFire =
            nativeArmedLaw && !seekingCover && ped.lawTask.phase == VcsLawTask::Phase::Fire;
        const float stopDistance = arrestApproach   ? arrestDistance
                                   : nativeArmedLaw ? VcsLawTask::seekRange(lawInput)
                                                    : std::min(weapon.range * .65f, 12.0f);
        const bool reloadInPlace =
            (ped.reloading > 0 || (ped.ranged.active && (ped.ranged.reloading || ped.ranged.reloadPending))) &&
            canSee && distance < weapon.range;
        // # Navigation stops on planar distance. A slope can leave 3D distance above that same radius and suppress both turning and a planted counterattack.
        const float planarDistance =
            std::hypot(chasePosition.x - actors[index].position.x, chasePosition.y - actors[index].position.y);
        const float approachDistance = weapon.fireType == 0 || law ? planarDistance : distance;
        const bool chase =
            !reloadInPlace &&
            (seekingCover ||
             (!holdingCover && !arrivedAtSearch &&
              (nativeArmedLaw ? (ped.lawTask.phase == VcsLawTask::Phase::Seek || arrestApproach) &&
                                    (chaseNode != UINT32_MAX || approachDistance > stopDistance || !canSee)
                              : distance < 90 && (approachDistance > stopDistance || !canSee))));
        const auto face = [&](float desired) {
            if (nativeArmedLaw && !chase)
                actor.yaw = VcsPoliceDispatch::turnBody(actor.yaw, desired, dt, world.paths.vcs,
                                                              nativeAim || nativeFire);
            else if (!chase)
                actor.yaw = VcsLawCombat::turn(actor.yaw, desired,
                                                     ped.stats.valid ? ped.stats.headingChangeRate : 7.5f, dt);
            else if (!law && !chase)
                actor.yaw = desired;
        };
        if (nativeArmedLaw || distance < 90)
            face(std::atan2(chasePosition.y - actor.position.y, chasePosition.x - actor.position.x) / radians);
        float requestedTravel = 0;
        if (chase) {
            const auto previous = actor.position;
            const bool run = nativeArmedLaw || (law && (!canSee || distance > 4.5f));
            const bool swat = ped.serviceRole == eServiceRole::Swat;
            const bool pursuitSprint =
                law && !seekingCover && !holdingCover && run &&
                VcsLawCombat::sprintToTarget(
                    swat, !canSee, arrestApproach,
                    planarDistance - (chaseNode == UINT32_MAX && canSee ? stopDistance : 0.f));
            const bool sprint = pursuitSprint;
            float movementSpeed = sprint ? runtime.sprintSpeed
                                  : run  ? runtime.pedestrianRunSpeed
                                         : (law ? runtime.pedestrianWalkSpeed : 1.25f);
            if (ped.stats.valid && runtime.missionEnvironment &&
                runtime.missionEnvironment->animationMovementSpeed) {
                const int32_t group =
                    NativePedWeaponLocomotionGroup(world.paths.vcs, weapon.nativeId, ped.stats.animationGroup);
                const float nativeSpeed = runtime.missionEnvironment->animationMovementSpeed(group, sprint ? 2
                                                                                                    : run  ? 1
                                                                                                           : 0);
                if (std::isfinite(nativeSpeed) && nativeSpeed > 0)
                    movementSpeed = nativeSpeed;
            }

            // # Stand-off applies to the actual target, not to an intermediate pedestrian path node or the last known search position.
            const float goalRadius = seekingCover              ? 1.0f
                                     : chaseNode != UINT32_MAX ? 0.0f
                                     : canSee                  ? stopDistance
                                                               : 0.0f;
            CPedContactGoal goal{chasePosition, goalRadius};
            if (canSee && !seekingCover && chaseNode == UINT32_MAX && targetVehicleSlot < 0) {
                goal.pursuitTarget = rival >= 0          ? uint64_t(rival) + 1
                                     : missionRival >= 0 ? (UINT64_C(0x100000000) | uint32_t(missionRival))
                                                         : UINT64_MAX;
            }
            const float remaining = std::hypot(chasePosition.x - previous.x, chasePosition.y - previous.y);
            const float rate =
                (ped.stats.valid ? ped.stats.headingChangeRate : 7.5f) * NativePhysicsRate;
            const float startYaw = actor.yaw;
            const float bearing = std::atan2(chasePosition.y - previous.y, chasePosition.x - previous.x);
            for (unsigned attempt = 0; attempt < 3; ++attempt) {
                if (law && attempt && ped.lawSeekBlockedSeconds <= 0)
                    break;
                const float offset = VcsLawCombat::pursuitOffset(
                    attempt, law, swat, unsigned(actor.routeSeed) ^ unsigned(index), ped.lawSeekBlockedSeconds);
                const auto step = VcsPedNavigation::step(
                    {previous.x, previous.y, previous.z}, startYaw,
                    {previous.x + std::cos(bearing + offset) * remaining,
                     previous.y + std::sin(bearing + offset) * remaining, chasePosition.z},
                    movementSpeed, rate, dt, goalRadius);
                if (offset == 0) {
                    actor.yaw = step.heading;
                    requestedTravel = step.travelled;
                    if (requestedTravel <= 0)
                        break;
                }
                if (step.travelled <= 0)
                    continue;
                const float travelHeading = step.heading;
                const CVector candidate{step.position[0], step.position[1], previous.z};
                if (TraceNativeSegment(world, chest(previous), chest(candidate)) < 1)
                    continue;
                const CVector top{candidate.x, candidate.y, candidate.z + (law ? .36f : .7f)},
                    bottom{candidate.x, candidate.y, candidate.z - (law ? .45f : 1.5f)};
                uint8_t surface = 0;
                CVector groundNormal{};
                const float floor = TraceNativeGround(world, top, bottom, surface, &groundNormal);
                if (floor >= 1 || (law && groundNormal.z < (.5f)))
                    continue;
                const CVector grounded{candidate.x, candidate.y, top.z + (bottom.z - top.z) * floor};
                const auto movement = MoveAmbientPedestrian(runtime, world, index, previous, grounded,
                                                            travelHeading, dt, contactObstacles, &goal);
                if (!movement.clear ||
                    std::hypot(movement.position.x - previous.x, movement.position.y - previous.y) < .00001f)
                    continue;
                actor.position = movement.position;
                if (index < runtime.movementPedestrians.size())
                    runtime.movementPedestrians[index] = movement.position;
                const float travelled =
                    std::hypot(actor.position.x - previous.x, actor.position.y - previous.y);
                const float resolvedHeading =
                    std::atan2(actor.position.y - previous.y, actor.position.x - previous.x) / radians;
                actor.yaw = ped.contact.active()
                                ? travelHeading
                                : VcsPedNavigation::turn(startYaw, resolvedHeading, rate, dt);
                ped.combatSpeed = dt > 0 ? travelled / dt : 0;
                if (chaseNode < world.paths.nodes.size() &&
                    separation(actor.position, chasePosition) <= std::max(requestedTravel, 0.01f)) {
                    actor.previousNode = actor.node;
                    actor.node = chaseNode;
                    actor.nextNode = chaseNode;
                    ped.lawSeekNode = UINT32_MAX;
                }
                break;
            }
            if (law && requestedTravel > .00001f) {
                if (ped.combatSpeed * dt < requestedTravel * .2f)
                    ped.lawSeekBlockedSeconds += dt;
                else
                    ped.lawSeekBlockedSeconds = 0;
                if (ped.lawSeekBlockedSeconds > .75f) {
                    ped.lawBlockedNode = ped.lawSeekNode;
                    ped.lawSeekNode = UINT32_MAX;
                    ped.lawSeekBlockedSeconds = 0;
                }
            }
        } else
            ped.lawSeekBlockedSeconds = 0;
        if (seekingCover && ped.combatSpeed <= 0 &&
            (runtime.missionEnvironment ? runtime.missionEnvironment->gameMilliseconds
                                        : uint32_t(runtime.elapsed * 1000)) > ped.lawCover.leaveAt) {
            ped.lawCover.vehicle = -1;
            ped.lawCover.holding = false;
        }
        RecordPedContactFrame(ped.contact, requestedTravel, separation(chaseStart, actor.position), dt,
                              runtime.missionEnvironment ? runtime.missionEnvironment->nativeFrameCounter
                                                         : runtime.fallenWorldFrame);
        PublishPedContact(contactObstacles, uint64_t(index) + 1, actor.position, ped.contact);
        const float travelled = std::hypot(actor.position.x - chaseStart.x, actor.position.y - chaseStart.y);
        const float aimYaw =
            std::atan2(pursuitPosition.y - actor.position.y, pursuitPosition.x - actor.position.x) / radians;
        const float facingError = std::remainder(aimYaw - actor.yaw, 360.0f);
        distance = separation(actor.position, pursuitPosition);
        bool lawCanAttack = false;
        if (law) {
            if (canSee && (actor.position.x != chaseStart.x || actor.position.y != chaseStart.y ||
                           actor.position.z != chaseStart.z))
                canSee = PoliceLineOfSight(runtime, world, chest(actor.position), chest(pursuitPosition),
                                           targetVehicleSlot);
            bool muzzleClear = canSee;
            const bool testingAttack = !nativeArmedLaw || (nativeFire && !chase && distance < weapon.range);
            if (testingAttack && muzzleClear && weapon.fireType != 0) {
                const auto from = chest(actor.position), to = chest(pursuitPosition);
                const auto muzzle = ped.weaponMuzzleValid ? ped.weaponMuzzle : from;
                auto target = to;
                if (rival >= 0 && runtime.pedestrians[size_t(rival)].torsoValid)
                    target = runtime.pedestrians[size_t(rival)].torso;
                else if (playerTarget && runtime.playerTorsoValid)
                    target = runtime.playerTorso;
                else if (missionRival >= 0) {
                    const auto pose = runtime.missionCombat.find(missionRival);
                    if (pose != runtime.missionCombat.end() && pose->second.anchorsValid)
                        target = pose->second.torso;
                }
                if (muzzle.x != from.x || muzzle.y != from.y || muzzle.z != from.z || target.x != to.x ||
                    target.y != to.y || target.z != to.z)
                    muzzleClear = PoliceLineOfSight(runtime, world, muzzle, target, targetVehicleSlot);
            }
            if (nativeArmedLaw) {
                lawCanAttack =
                    testingAttack && VcsLawCombat::canAim(muzzleClear, arrestApproach, travelled, dt,
                                                                distance, weapon.range, facingError);
                ped.lawCombatAim = (nativeAim || nativeFire) && canSee && !chase;
            } else {
                lawCanAttack = VcsLawCombat::canAim(muzzleClear, arrestApproach, travelled, dt, distance,
                                                          std::min(weapon.range, 65.0f), facingError);
                ped.lawCombatAim = weapon.fireType != 0 && lawCanAttack;
            }
        }

        const float attackReach = std::min(weapon.range, 65.0f);
        const bool targetInReach =
            !arrestApproach && !seekingCover && canSee &&
            (nativeArmedLaw ? lawCanAttack : distance <= attackReach && (!law || lawCanAttack));
        const bool reacting = ped.bulletReaction.active(runtime.elapsed);
        // # An NPC standing swing never owns a travelling step. The contact marker runs from the heading committed when the feet have stopped.
        const bool planted = travelled == 0 && std::fabs(facingError) <= 12.f;
        const bool canAttack = targetInReach && !reacting &&
                               ((weapon.fireType == 0 ? planted : law || std::fabs(facingError) <= 12.f));

        const float duckDuration = (0);
        const float shotDuration = (0);
        const bool holdCrouch = ped.extendedCrouch && !chase && canSee &&
                                (reacting || (weapon.vcsPsp && (nativeAim || reloadInPlace)));
        ped.extendedCrouch =
            runtime.extendedAndSaFeatures && ped.isPolice(world.paths.vcs) &&
            (canAttack || holdCrouch) && ped.health > 0 && !ped.water.active && !ped.serviceVehicleIdentity &&
            !ped.fleeActive && !ped.threatWaiting && ped.coughTime <= 0 && ped.state == ePedState::Combat &&
            weapon.fireType != 0 && (weapon.nativeFlags & 0x20000u) != 0 && ped.combatSpeed < .15f &&
            distance > 5.0f && distance < 20.0f && std::isfinite(duckDuration) && duckDuration > 0 &&
            duckDuration < 60 && std::isfinite(shotDuration) && shotDuration > 0 && shotDuration < 60 &&
            std::isfinite(weapon.crouchLoopStart) && std::isfinite(weapon.crouchFireTime) &&
            weapon.crouchLoopStart >= 0 && weapon.crouchLoopStart < shotDuration &&
            weapon.crouchFireTime >= weapon.crouchLoopStart && weapon.crouchFireTime < shotDuration;
        if (ped.extendedCrouch) {
            crouchGuard.keep = true;
            ped.extendedCrouchBlend = std::min(1.0f, ped.extendedCrouchBlend + 4.0f * dt);
            ped.extendedCrouchTime += dt;
        }
        CNpcRangedTiming timing;
        // # Armed VCS civilians and gang members use the weapon's fire marker too; only the optional third-action association is police-specific.
        const bool nativeRanged =
            (!ped.extendedCrouch || weapon.vcsPsp) && npcRangedAnimation(runtime, ped, weapon, timing);
        if (nativeRanged) {
            auto& attack = ped.ranged;
            if (attack.active && attack.animationId != (attack.reloading ? timing.reloadId : timing.fireId)) {
                // # Finish a reload even if the officer leaves his crouch mid-cycle.
                if (attack.reloading && timing.reloadDuration > 0) {
                    attack.animationId = timing.reloadId;
                    attack.time = std::min(attack.time, timing.reloadDuration);
                } else
                    attack = {};
            }
            if (!canAttack && !attack.reloading) {
                cancelNpcRangedAttack(runtime, ped, dt);
                continue;
            }
            if (!attack.active && ped.weaponCooldown > 0)
                continue;
            if (!attack.active)
                ped.burstShots = 0;
            const auto events = stepNpcRangedAssociation(
                attack, timing, weapon, ped.weapon, ped.magazine, ped.ammunition, ped.reloading, dt, canAttack,
                ped.ammunition >= 25000, weapon.nativeId == (35));
            if (events.reloadSound)
                sound(runtime, eSound::WeaponReload, actors[index].position, int(ped.weapon), int(index));
            if (events.shot) {
                const float aimError =
                    ped.isPolice(world.paths.vcs)
                        ? 0.0f
                        : (randomUnit(runtime) - 0.5f) * std::clamp(distance * 0.2f, 1.0f, 12.0f) *
                              SaCrouchSpreadScale(runtime.extendedAndSaFeatures,
                                                  ped.extendedCrouch);
                shoot(runtime, world, actors, player, actors[index].position, actors[index].yaw + aimError,
                      ped.weapon, int(index), rival, false, missionRival);
                ped.fireFlash = .12f;
            }
            if (!attack.active && ped.ammunition <= 0)
                ped.weapon = 0;
            continue;
        }
        ped.ranged = {};
        if (!canAttack)
            continue;

        if (ped.reloading > 0)
            continue;
        if (ped.weaponCooldown > 0)
            continue;
        if (weapon.fireType && ped.magazine <= 0) {
            if (ped.ammunition <= 0) {
                ped.weapon = 0;
                continue;
            }
            ped.reloading = weapon.reloadSeconds;
            continue;
        }
        const float error = weapon.fireType == 0 || ped.isPolice(world.paths.vcs)
                                ? 0.0f
                                : (randomUnit(runtime) - 0.5f) * std::clamp(distance * 0.2f, 1.0f, 12.0f) *
                                      SaCrouchSpreadScale(runtime.extendedAndSaFeatures,
                                                          ped.extendedCrouch);
        shoot(runtime, world, actors, player, actors[index].position, actors[index].yaw + error, ped.weapon,
              int(index), rival, false, missionRival);
        if (nativeArmedLaw) {
            ped.burstShots = 0;
            ped.weaponCooldown = weapon.interval;
        } else {
            ++ped.burstShots;
            const bool automatic = weapon.fireType == 1 && weapon.clipSize > 8;
            if (automatic && ped.burstShots < 3)
                ped.weaponCooldown = weapon.interval;
            else {
                ped.burstShots = 0;
                ped.weaponCooldown = weapon.interval + 0.15f + randomUnit(runtime) * 0.35f;
            }
        }
        if (gangGame)
            ped.weaponCooldown /= ExtendedEmpireFireRate(world.paths.vcs, runtime.extendedAndSaFeatures,
                                                         *gangGame, ped.stats.pedType, actors[index].position.x,
                                                         actors[index].position.y, player.x, player.y);
        ped.fireFlash = 0.12f;
        if (weapon.fireType) {
            --ped.magazine;
            --ped.ammunition;
        }
    }
    UpdateVcsVehicleSeaMines(runtime, world);
    RestoreScriptProjectiles(runtime, dt);
    for (auto& projectile : runtime.projectiles) {
        const bool mine = ProjectileIsMine(projectile.kind);
        projectile.age += dt;
        projectile.trailTime += dt;
        if (!mine)
            projectile.remaining -= dt;
        if (mine && projectile.settled) {
            float surface = 0;
            const bool afloat =
                projectile.kind == eProjectileKind::SeaMine &&
                NativeWaterHeight(world, projectile.position.x, projectile.position.y, surface) &&
                std::abs(projectile.position.z - surface) < .2f;
            uint8_t material = 0;
            const CVector top{projectile.position.x, projectile.position.y, projectile.position.z + .05f};
            const CVector bottom{top.x, top.y, projectile.position.z - .2f};
            const bool supported = afloat || TraceNativeGround(world, top, bottom, material) < 1;
            if (!supported) {
                projectile.settled = false;
                projectile.gravity = true;
            } else {
                if ((afloat || projectile.kind == eProjectileKind::LandMine) &&
                    mineTouchesActor(runtime, world, actors, player, projectile)) {
                    explode(runtime, actors, world, player, projectile);
                    projectile.remaining = 0;
                }
                continue;
            }
        }
        const auto previous = projectile.position;
        float movementSeconds = dt, rocketGrowth = 1;
        if (projectile.scriptSlot >= 0 && projectile.kind == eProjectileKind::Rocket)
            movementSeconds = VcsRocketStep(dt, rocketGrowth);
        const CVector next{previous.x + projectile.velocity.x * movementSeconds,
                           previous.y + projectile.velocity.y * movementSeconds,
                           previous.z + projectile.velocity.z * movementSeconds -
                               0.5f * (projectile.gravity ? runtime.gravity : 0.0f) * dt * dt};
        projectile.velocity.x *= rocketGrowth;
        projectile.velocity.y *= rocketGrowth;
        projectile.velocity.z *= rocketGrowth;
        if (projectile.gravity)
            projectile.velocity.z -= runtime.gravity * dt;
        uint8_t surface = 0;
        CVector contactNormal{};
        float hit = TraceNativeGround(world, previous, next, surface, &contactNormal);

        const auto contact = [&](const CVector& center, float radius = 0.5f) {
            const float dx = next.x - previous.x, dy = next.y - previous.y, dz = next.z - previous.z;
            const float length = dx * dx + dy * dy + dz * dz;
            const float ox = previous.x - center.x, oy = previous.y - center.y, oz = previous.z - center.z;
            const float c = ox * ox + oy * oy + oz * oz - radius * radius;
            float fraction = 0;
            if (c > 0) {
                if (length < 1e-8f)
                    return;
                const float b = ox * dx + oy * dy + oz * dz, discriminant = b * b - length * c;
                if (discriminant < 0)
                    return;
                fraction = (-b - std::sqrt(discriminant)) / length;
            }
            if (fraction < 0 || fraction >= hit)
                return;
            const CVector radial{ox + dx * fraction, oy + dy * fraction, oz + dz * fraction};
            const float radiusAtHit = std::hypot(radial.x, radial.y, radial.z);
            if (c <= 0 && radial.x * dx + radial.y * dy + radial.z * dz >= 0 &&
                projectile.kind != eProjectileKind::Rocket && projectile.kind != eProjectileKind::Molotov)
                return;
            hit = fraction;
            if (radiusAtHit > 1e-5f)
                contactNormal = {radial.x / radiusAtHit, radial.y / radiusAtHit, radial.z / radiusAtHit};
            else if (length > 1e-8f) {
                const float inverse = -1.f / std::sqrt(length);
                contactNormal = {dx * inverse, dy * inverse, dz * inverse};
            } else
                contactNormal = {0, 0, 1};
        };
        if (projectile.owner >= 0 && runtime.health > 0)
            contact(runtime.playerTorsoValid ? runtime.playerTorso : chest(player));
        for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index)
            if (int(index) != projectile.owner && runtime.pedestrians[index].health > 0)
                contact(chest(actors[index].position));
        if (runtime.missionEnvironment) {
            for (const auto& entry : runtime.missionEnvironment->missionCharacters) {
                const auto& character = entry.second;
                if (projectile.owner == int(runtime.pedestrians.size()) + entry.first || !character.alive ||
                    !character.visible || character.health <= 0)
                    continue;
                const auto pose = runtime.missionCombat.find(entry.first);
                if (character.crouch.active &&
                    (pose == runtime.missionCombat.end() || !pose->second.anchorsValid))
                    continue;
                contact(pose != runtime.missionCombat.end() && pose->second.anchorsValid
                            ? pose->second.torso
                            : chest({character.x, character.y, character.z}));
            }
            for (const auto& object : runtime.missionEnvironment->objects)
                TraceScriptObject(world, object, previous, next, hit, contactNormal);
        }
        const int projectileSourceVehicle =
            runtime.missionEnvironment ? VcsProjectileSourceVehicle(*runtime.missionEnvironment,
                                                                    projectile.scriptSlot, runtime.vehicles)
                                       : -1;
        traceMissionVehicles(runtime, previous, next, hit, contactNormal, projectileSourceVehicle);
        for (size_t index = 0; index < runtime.vehiclePositions.size() && index < runtime.vehicles.size();
             ++index) {
            const auto& vehicle = runtime.vehicles[index];
            if (int(index) != projectileSourceVehicle && !vehicle.craneCarried && vehicle.collisionEnabled &&
                !vehicle.nativeDefinition.collision)
                contact(chest(runtime.vehiclePositions[index]), std::clamp(vehicle.halfWidth, 0.5f, 2.0f));
        }
        const float segmentLength = separation(previous, next);
        const float safeHit = hit < 1 ? std::max(0.0f, hit - 0.025f / std::max(0.025f, segmentLength)) : hit;
        projectile.position = {previous.x + (next.x - previous.x) * safeHit,
                               previous.y + (next.y - previous.y) * safeHit,
                               previous.z + (next.z - previous.z) * safeHit};
        float water = 0;
        if (NativeWaterHeight(world, projectile.position.x, projectile.position.y, water) &&
            projectile.position.z <= water) {
            if (projectile.kind == eProjectileKind::SeaMine) {
                projectile.position.z = water;
                projectile.velocity = {};
                projectile.gravity = false;
                projectile.settled = true;
                if (mineTouchesActor(runtime, world, actors, player, projectile)) {
                    explode(runtime, actors, world, player, projectile);
                    projectile.remaining = 0;
                }
                continue;
            }
            if (projectile.kind == eProjectileKind::Rocket)
                explode(runtime, actors, world, player, projectile);
            for (int index = 0; index < 8; ++index)
                particle(runtime, eParticleKind::Water, {projectile.position.x, projectile.position.y, water},
                         {randomUnit(runtime) - 0.5f, randomUnit(runtime) - 0.5f, 1 + randomUnit(runtime) * 2},
                         0.12f, 0.8f);
            projectile.remaining = 0;
            continue;
        }
        if (nativeTearGas(runtime, projectile) && projectile.age >= .5f && projectile.remaining > 0 &&
            std::none_of(runtime.effects.begin(), runtime.effects.end(),
                         [&](const auto& effect) { return effect.sourceProjectile == projectile.sequence; }) &&
            runtime.effects.size() < 256) {
            CEffect effect;
            effect.position = projectile.position;
            effect.position.z += .08f;
            effect.kind = eParticleKind::Gas;
            effect.remaining = projectile.remaining;
            effect.radius = 6;
            effect.damage = 50;
            effect.owner = projectile.owner;
            effect.nativeWeapon = 16;
            effect.betaFeature = projectile.betaFeature;
            effect.sourceProjectile = projectile.sequence;
            runtime.effects.push_back(effect);
        }
        if (projectile.trailTime >= 0.025f) {
            const int count = std::clamp(int(projectile.trailTime / 0.025f), 1, 6);
            projectile.trailTime = 0;
            for (int index = 0; index < count; ++index) {
                const float fraction = float(index + 1) / count;
                CVector point{previous.x + (projectile.position.x - previous.x) * fraction,
                              previous.y + (projectile.position.y - previous.y) * fraction,
                              previous.z + (projectile.position.z - previous.z) * fraction};
                if (projectile.kind == eProjectileKind::Rocket) {
                    particle(runtime, eParticleKind::Smoke, point, {0, 0, 0.2f}, 0.18f, 1.5f);
                    particle(runtime, eParticleKind::Flame, point, {0, 0, 0}, 0.12f, 0.12f);
                } else if (projectile.kind == eProjectileKind::Molotov)
                    particle(runtime, eParticleKind::Flame, point, {0, 0, 0.4f}, 0.15f, 0.35f);
            }
        }
        const bool impact = hit < 1;
        if (!mine && ((projectile.kind == eProjectileKind::Rocket && impact) ||
                      (projectile.kind == eProjectileKind::Molotov && impact && projectile.age >= 0.1f) ||
                      projectile.remaining <= 0)) {
            if (projectile.kind == eProjectileKind::Molotov && runtime.missionEnvironment &&
                runtime.missionEnvironment->createScriptExplosion)
                explode(runtime, actors, world, player, projectile);
            else if (projectile.kind == eProjectileKind::Molotov ||
                     (projectile.kind == eProjectileKind::TearGas && !nativeTearGas(runtime, projectile))) {
                if (runtime.effects.size() < 256) {
                    CEffect effect;
                    effect.position = projectile.position;
                    effect.position.z += 0.08f;
                    const bool gas = projectile.kind == eProjectileKind::TearGas;
                    effect.kind = gas ? eParticleKind::Gas : eParticleKind::Flame;
                    effect.remaining = gas ? 18.0f : 8.0f;
                    effect.radius = std::clamp(projectile.radius, 1.5f, 5.0f);
                    effect.damage = gas ? 2.0f : 12.0f;
                    effect.owner = projectile.owner;
                    effect.nativeWeapon = projectile.weapon < runtime.weapons.size()
                                              ? runtime.weapons[projectile.weapon].nativeId
                                              : 17;
                    effect.betaFeature = projectile.betaFeature;
                    runtime.effects.push_back(effect);
                }
            } else if (projectile.kind != eProjectileKind::TearGas)
                explode(runtime, actors, world, player, projectile);
            projectile.remaining = 0;
        } else if (impact) {
            // # Resolve along the actual hit face. A glancing throw keeps its motion along a van panel, and an overhead face returns it downward.
            auto& velocity = projectile.velocity;
            const float normalSpeed =
                velocity.x * contactNormal.x + velocity.y * contactNormal.y + velocity.z * contactNormal.z;
            if (normalSpeed < 0) {
                const float rebound = -normalSpeed * .45f;
                const float outward = rebound >= .35f ? rebound : 0.f;
                velocity = {.8f * (velocity.x - normalSpeed * contactNormal.x) + outward * contactNormal.x,
                            .8f * (velocity.y - normalSpeed * contactNormal.y) + outward * contactNormal.y,
                            .8f * (velocity.z - normalSpeed * contactNormal.z) + outward * contactNormal.z};
            }
            projectile.position = {previous.x + (next.x - previous.x) * hit + .025f * contactNormal.x,
                                   previous.y + (next.y - previous.y) * hit + .025f * contactNormal.y,
                                   previous.z + (next.z - previous.z) * hit + .025f * contactNormal.z};
            if (mine && std::hypot(velocity.x, std::hypot(velocity.y, velocity.z)) < 1) {
                uint8_t material = 0;
                CVector normal{};
                const CVector top{projectile.position.x, projectile.position.y, projectile.position.z + .1f};
                const CVector bottom{top.x, top.y, projectile.position.z - .2f};
                const float ground = TraceNativeGround(world, top, bottom, material, &normal);
                if (ground < 1 && normal.z > .4f) {
                    projectile.position.z = top.z + (bottom.z - top.z) * ground + .025f;
                    projectile.velocity = {};
                    projectile.gravity = false;
                    projectile.settled = true;
                    if (projectile.kind == eProjectileKind::LandMine &&
                        mineTouchesActor(runtime, world, actors, player, projectile)) {
                        explode(runtime, actors, world, player, projectile);
                        projectile.remaining = 0;
                    }
                }
            }
        }
    }
    StoreScriptProjectiles(runtime);
    runtime.projectiles.erase(std::remove_if(runtime.projectiles.begin(), runtime.projectiles.end(),
                                             [](const auto& projectile) { return projectile.remaining <= 0; }),
                              runtime.projectiles.end());
    int arrestOfficer = -1;
    if (runtime.wanted > 0 && !PoliceIgnorePlayer(runtime) && runtime.health > 0 && runtime.playerControl &&
        arrestEligible && !runtime.playerWater.active && !runtime.playerMelee.active && !resistingArrest) {
        for (size_t index = 0; index < actors.size() && index < runtime.pedestrians.size(); ++index) {
            if (PoliceOfficerCanArrest(runtime, index) &&
                separation(arrestPosition, actors[index].position) < arrestDistance &&
                visible(world, arrestPosition, actors[index].position)) {
                arrestOfficer = int(index);
                break;
            }
        }
    }
    if (!runtime.busted) {
        if (arrestOfficer != runtime.arrestOfficer)
            runtime.arrestProgress = 0;
        runtime.arrestOfficer = arrestOfficer;
        runtime.arrestProgress = arrestOfficer >= 0 ? runtime.arrestProgress + dt : 0.0f;
        // # SetArrestPlayer immediately commits a valid on-foot arrest. The unsupported vehicle drag callback retains the existing host delay.
        if (arrestOfficer >= 0 && (runtime.occupiedVehicle < 0 || runtime.arrestProgress >= 1.0f)) {
            auto& officer = runtime.pedestrians[size_t(arrestOfficer)];
            auto& actor = actors[size_t(arrestOfficer)];
            officer.lawArrestTime = runtime.elapsed;
            officer.lawTask.phase = VcsLawTask::Phase::Arrest;
            officer.melee = {};
            officer.ranged = {};
            officer.lawCover = {};
            officer.fireFlash = 0;
            officer.combatSpeed = 0;
            actor.yaw = std::atan2(player.y - actor.position.y, player.x - actor.position.x) / radians;
            const int pistol = 19;
            for (size_t index = 0; index < runtime.weapons.size(); ++index)
                if (runtime.weapons[index].nativeId == pistol) {
                    officer.weapon = index;
                    officer.magazine = runtime.weapons[index].clipSize;
                    officer.ammunition = 1000;
                    break;
                }
            if (runtime.occupiedVehicle >= 0 && size_t(runtime.occupiedVehicle) < runtime.vehicles.size()) {
                auto& car = runtime.vehicles[size_t(runtime.occupiedVehicle)];
                car.handbrake = true;
                car.braking = true;
                car.throttle = 0;
            }
            runtime.arrestWanted = runtime.wanted;
            runtime.busted = true;
            runtime.playerControl = false;
            runtime.arrestProgress = 0;
        }
    }
    UpdateKillFrenzy(runtime);
}

bool FireHunterGun(CGame& runtime, const CWorld& native, const std::vector<CTrafficActor>& cars,
                   const std::vector<CTrafficActor>& pedestrians, int32_t handle, std::string& error,
                   const CWeaponDefinition* nativeWeapon) {
    if (!runtime.missionEnvironment) {
        error = "Hunter cannon requires a live mission environment.";
        return false;
    }
    auto& world = *runtime.missionEnvironment;
    const auto vehicle = world.missionVehicles.find(handle);
    const int nativeId = nativeWeapon ? nativeWeapon->nativeId : 37;
    const auto loadedWeapon =
        std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                     [nativeId](const auto& value) { return value.nativeId == nativeId; });
    const auto* weapon = nativeWeapon                            ? nativeWeapon
                         : loadedWeapon == runtime.weapons.end() ? nullptr
                                                                 : &*loadedWeapon;
    std::array<float, 16> matrix{};
    if (vehicle == world.missionVehicles.end() || vehicle->second.deleted || !weapon ||
        (weapon->nativeId != 35 && weapon->nativeId != 37) || !world.vehicleWorldMatrix ||
        !world.vehicleWorldMatrix(handle, matrix) || !std::isfinite(weapon->range) || weapon->range <= 0 ||
        !std::isfinite(weapon->damage) || weapon->damage <= 0) {
        error = "Hunter cannon requires native weapon37 and the firing vehicle's live matrix.";
        return false;
    }
    // # CHeli initialization0x2EBA4C: local muzzle(0,4.8,-1.3). Script handler0x3D63AC adds one native step of vehicle motion.
    std::array<float, 3> velocity = vehicle->second.velocity;
    if (world.vehicleWorldVelocity)
        world.vehicleWorldVelocity(handle, velocity);
    const float lead = std::max(0.0f, world.nativeScriptTimeStep) / 50.0f;
    const CVector start{matrix[12] + matrix[4] * 4.8f - matrix[8] * 1.3f + velocity[0] * lead,
                        matrix[13] + matrix[5] * 4.8f - matrix[9] * 1.3f + velocity[1] * lead,
                        matrix[14] + matrix[6] * 4.8f - matrix[10] * 1.3f + velocity[2] * lead};
    const float length = std::hypot(matrix[4], matrix[5], matrix[6]);
    if (length < 1e-6f) {
        error = "Hunter cannon has a degenerate forward vector.";
        return false;
    }
    const CVector end{start.x + matrix[4] * weapon->range / length,
                      start.y + matrix[5] * weapon->range / length,
                      start.z + matrix[6] * weapon->range / length};
    const bool playerFiring = world.inVehicle && world.occupiedMissionVehicle == handle;
    uint32_t hitInstance = UINT32_MAX;
    const float scenery =
        TraceWeaponScenery(native, start, end, false, false, native.scriptEnvironment == &world, hitInstance);
    float nearest = scenery;
    int32_t pedHit = -1, characterHit = -1, objectHit = -1, vehicleHit = -1;
    bool playerHit = false;
    const auto sphere = [&](const CVector& center, float radius) {
        const float dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z;
        const float ox = start.x - center.x, oy = start.y - center.y, oz = start.z - center.z;
        const float a = dx * dx + dy * dy + dz * dz, b = ox * dx + oy * dy + oz * dz,
                    c = ox * ox + oy * oy + oz * oz - radius * radius;
        const float discriminant = b * b - a * c;
        if (c <= 0)
            return 0.0f;
        return discriminant < 0 || a < 1e-6f ? 2.0f : (-b - std::sqrt(discriminant)) / a;
    };
    for (size_t slot = 0; slot < pedestrians.size() && slot < runtime.pedestrians.size(); ++slot) {
        if (runtime.pedestrians[slot].health <= 0 || runtime.pedestrians[slot].scriptHandle >= 0)
            continue;
        const auto& victim = runtime.pedestrians[slot];
        const float fraction = sphere(ambientChest(victim, pedestrians[slot].position), .4f);
        if (fraction >= 0 && fraction < nearest) {
            nearest = fraction;
            pedHit = int32_t(slot);
        }
    }
    for (const auto& entry : world.missionCharacters) {
        const auto& ped = entry.second;
        if (!ped.alive || ped.vehicle == handle)
            continue;
        const auto pose = runtime.missionCombat.find(entry.first);
        const auto center = pose != runtime.missionCombat.end() && pose->second.anchorsValid
                                ? pose->second.torso
                                : chest({ped.x, ped.y, ped.z});
        const float fraction = sphere(center, .4f);
        if (fraction >= 0 && fraction < nearest) {
            nearest = fraction;
            characterHit = entry.first;
            pedHit = -1;
        }
    }
    if (runtime.health > 0 && (!world.inVehicle || world.occupiedMissionVehicle != handle)) {
        const float fraction =
            sphere(runtime.playerTorsoValid ? runtime.playerTorso : chest(runtime.playerPosition), .4f);
        if (fraction >= 0 && fraction < nearest) {
            nearest = fraction;
            playerHit = true;
            characterHit = pedHit = -1;
        }
    }
    CVector normal{};
    for (const auto& object : world.objects)
        if (TraceScriptObject(native, object, start, end, nearest, normal)) {
            objectHit = object.handle;
            playerHit = false;
            characterHit = pedHit = -1;
        }
    const auto firingCar = world.missionVehicles.find(handle);
    const int ignoredCar = firingCar == world.missionVehicles.end() ? -1 : firingCar->second.spawnedSlot;
    int tyreHit = -1;
    vehicleHit = traceMissionVehicles(runtime, start, end, nearest, normal, ignoredCar, -1, &tyreHit);
    if (vehicleHit >= 0) {
        objectHit = characterHit = pedHit = -1;
        playerHit = false;
    }
    const CScriptWorld::DamageSource source{CScriptWorld::DamageSourceKind::Vehicle, handle};
    if (characterHit >= 0) {
        const auto victim = world.missionCharacters.find(characterHit);
        if (victim != world.missionCharacters.end())
            RequestWeaponHitSpeech(runtime, int(runtime.pedestrians.size()) + characterHit,
                                            {victim->second.x, victim->second.y, victim->second.z}, nativeId);
        hurtMissionCharacter(
            runtime, characterHit, weapon->damage, false, 1, nativeId, source, false, false, false, true, 0,
            victim == world.missionCharacters.end()
                ? 0
                : NativeHitDirection(victim->second.heading + 90, start.x - victim->second.x,
                                              start.y - victim->second.y),
            &start);
    }
    if (pedHit >= 0) {
        const CVector wound{start.x + (end.x - start.x) * nearest, start.y + (end.y - start.y) * nearest,
                            start.z + (end.z - start.z) * nearest};
        hurtPed(runtime, size_t(pedHit), weapon->damage, pedestrians[size_t(pedHit)].position, false, true,
                eCrime::Shooting, &*weapon, &start, true, false, nativeId, 0,
                NativeHitDirection(pedestrians[size_t(pedHit)].yaw,
                                            start.x - pedestrians[size_t(pedHit)].position.x,
                                            start.y - pedestrians[size_t(pedHit)].position.y),
                1, pedestrians[size_t(pedHit)].yaw,
                std::hypot(runtime.pedestrians[size_t(pedHit)].contact.velocity.x,
                           runtime.pedestrians[size_t(pedHit)].contact.velocity.y),
                false, &wound);
    }
    if (vehicleHit >= 0) {
        const CVector impact{start.x + (end.x - start.x) * nearest, start.y + (end.y - start.y) * nearest,
                             start.z + (end.z - start.z) * nearest};
        if (tyreHit >= 0)
            HitGameTyre(runtime, size_t(vehicleHit), size_t(tyreHit), impact, normal);
        else
            revcsDamageVehicle(runtime, size_t(vehicleHit), weapon->damage, 1, nativeId, source,
                                           &impact);
    }
    if (nearest == scenery && hitInstance != UINT32_MAX && !playerHit && pedHit < 0 && characterHit < 0 &&
        vehicleHit < 0 && objectHit < 0)
        TriggerNativeExplosive(world, native, hitInstance);
    if (objectHit >= 0)
        HitScriptObject(world, objectHit, nativeId, 50, false, false, normal);
    if (playerHit)
        RequestWeaponHitSpeech(runtime, -1, runtime.playerPosition, nativeId);
    if (playerHit && runtime.inflictDamage(weapon->damage, 1, nativeId, true, 0,
                                           NativeHitDirection(world.heading + 90,
                                                                       start.x - runtime.playerPosition.x,
                                                                       start.y - runtime.playerPosition.y),
                                           false, &start)) {
        world.playerLastWeaponDamage = nativeId;
        world.playerDamageSource = source;
    }
    const CVector impact{start.x + (end.x - start.x) * nearest, start.y + (end.y - start.y) * nearest,
                         start.z + (end.z - start.z) * nearest};
    weaponTrace(runtime, start, impact, nativeId, playerFiring);
    bulletWaterEffect(runtime, native, start, end, nearest);
    queueVcsBulletPass(runtime, native, start, impact, false);
    muzzleFlash(runtime, start, nativeId, eMuzzleOwner::Vehicle, handle);
    if (nearest < 1)
        particle(runtime, eParticleKind::Spark, impact, normal, .04f, .15f);
    sound(runtime, eSound::WeaponShot, start,
          loadedWeapon == runtime.weapons.end() ? -1 : int(loadedWeapon - runtime.weapons.begin()));
    error.clear();
    return true;
}
