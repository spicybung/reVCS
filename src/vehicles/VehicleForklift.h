// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Game.h"
#include "src/control/ScriptObject.h"
#include "VehicleOccupants.h"
#include "src/core/Pad.h"
#include <algorithm>
#include <cmath>

inline int32_t ForkliftVehicleReference(CGame& runtime,
    const CTrafficActor& actor, size_t slot) {
    auto& world = *runtime.missionEnvironment;
    auto& vehicle = runtime.vehicles[slot];
    if (vehicle.scriptHandle >= 0) {
        const auto existing = world.missionVehicles.find(vehicle.scriptHandle);
        return existing != world.missionVehicles.end() && !existing->second.deleted &&
            existing->second.spawnedSlot == int32_t(slot) ? vehicle.scriptHandle : -1;
    }
    if (world.nextMissionVehicleHandle == INT32_MAX) return -1;
    const int32_t handle = world.nextMissionVehicleHandle++;
    CScriptWorld::VehicleScriptState scripted;
    scripted.model = int32_t(vehicle.nativeDefinition.modelId);
    scripted.spawnedSlot = int32_t(slot);
    scripted.x = actor.position.x;
    scripted.y = actor.position.y;
    scripted.z = actor.position.z;
    scripted.heading = actor.yaw - 90;
    scripted.health = vehicle.health;
    scripted.alive = vehicle.health > 0;
    scripted.speed = vehicle.speed;
    scripted.ambientOrigin = true;
    scripted.persistent = false;
    scripted.scriptStatus = runtime.playerVehicleSeat < 0 ? 0 : 3;
    scripted.driver = runtime.playerVehicleSeat < 0 ? 0 : -1;
    world.missionVehicles.emplace(handle, scripted);
    vehicle.scriptHandle = handle;
    CaptureMissionVehicleOverrides(vehicle, actor, world, handle);
    world.occupiedMissionVehicle = handle;
    return handle;
}

inline void AdvanceForklift(CGame& runtime,
    const std::vector<CTrafficActor>& actors, float seconds) {
    if (!runtime.missionEnvironment || !std::isfinite(seconds) || seconds <= 0) return;
    auto& world = *runtime.missionEnvironment;
    for (auto& vehicle : runtime.vehicles) {
        auto& fork = vehicle.forklift;
        fork.moving = false;
        if (fork.carriedObject < 0) continue;
        const auto object = std::find_if(world.objects.begin(), world.objects.end(),
            [&](const auto& candidate) { return candidate.handle == fork.carriedObject; });
        if (object == world.objects.end() || object->attachedVehicle != vehicle.scriptHandle ||
            object->attachedCharacter >= 0) {
            fork.carriedObject = -1;
            fork.heightOffset = 0;
        }
    }
    const int32_t occupied = runtime.occupiedVehicle;
    if (occupied < 0 || size_t(occupied) >= runtime.vehicles.size() || size_t(occupied) >= actors.size()) return;
    auto& vehicle = runtime.vehicles[size_t(occupied)];
    const auto& definition = vehicle.nativeDefinition;
    if ((definition.modelId != 251) || !definition.hasNativeForklift) return;
    const auto& actor = actors[size_t(occupied)];
    auto& fork = vehicle.forklift;
    // # ProcessForklift150078 applies the old height to the frame before reading the pad.
    const float previousOffset = fork.visualOffset;
    fork.visualOffset = ForkliftHeightOffset(fork.height);
    const auto frame = VehicleMatrixProduct(VehicleMeshFrame(definition,
        {actor.position.x, actor.position.y, actor.position.z}, actor.yaw,
        definition.previewMinimumZ, vehicle.suspension, vehicle.bodyRoll - vehicle.roadRoll,
        vehicle.bodyPitch + vehicle.roadPitch, actor.water), definition.previewRoot);
    auto localFork = definition.forkliftFramePosition;
    localFork[2] += fork.visualOffset;
    const auto forkPosition = VehicleTransformPoint(frame, localFork);
    constexpr float pickupRadius = .3f;
    constexpr float raiseClearance = .75f;
    float nearestDistance = 9999.0f;
    bool pickedUp = false;
    if (fork.carriedObject < 0 && world.modelIdByName) {
        const int32_t crateModel = world.modelIdByName("GD_CRATEPILE");
        CScriptWorld::Object* selected = nullptr;
        if (crateModel >= 0) for (auto& object : world.objects) {
            if (object.model != crateModel || !ScriptObjectInCollisionArea(world, object.area) ||
                object.attachedCharacter >= 0 ||
                (object.attachedVehicle >= 0 && object.attachedVehicle != vehicle.scriptHandle)) continue;
            HydrateScriptObject(world, object);
            if (!object.damage.visible) continue;
            const float distance = std::hypot(object.x - forkPosition[0], object.y - forkPosition[1]);
            if (distance > raiseClearance || distance > nearestDistance) continue;
            if (object.attachedVehicle < 0) {
                const auto crateFrame = ScriptObjectMatrix(object.x, object.y, object.z,
                    object.rotationX, object.rotationY, object.heading);
                const auto localContact = VehicleInversePoint(crateFrame, forkPosition);
                if (std::fabs(localContact[2]) > pickupRadius) continue;
            }
            if (distance < nearestDistance || (selected && distance == nearestDistance &&
                object.nativePoolIndex >= 0 && object.nativePoolIndex < selected->nativePoolIndex)) {
                nearestDistance = distance;
                selected = &object;
            }
        }
        if (selected && nearestDistance < pickupRadius) {
            const int32_t handle = ForkliftVehicleReference(runtime, actor, size_t(occupied));
            if (handle >= 0) {
                auto& object = *selected;
                object.attachmentOffset = VehicleInversePoint(frame, {object.x, object.y, object.z});
                constexpr float degrees = 57.29577951308232f;
                const float vehicleHeading = std::atan2(-frame[4], frame[5]) * degrees;
                object.attachmentRotation = {0, 0, object.heading - vehicleHeading};
                object.attachedVehicle = handle;
                object.attachedCharacter = -1;
                object.attachedBone = -1;
                fork.carriedObject = object.handle;
                pickedUp = true;
            }
        }
    }
    if (fork.carriedObject >= 0) {
        const auto object = std::find_if(world.objects.begin(), world.objects.end(),
            [&](const auto& candidate) { return candidate.handle == fork.carriedObject; });
        if (object != world.objects.end()) {
            // # The vehicle frame already supplies chassis motion and suspension.
            if (!pickedUp) object->attachmentOffset[2] += fork.visualOffset - previousOffset;
            // # Older checkpoints store local attachment Z relative to the world-space fork.
            fork.heightOffset = object->attachmentOffset[2] - forkPosition[2];
            ApplyScriptObjectAttachment(*object, frame, object->attachmentOffset, object->attachmentRotation);
        }
    }
    const int16_t input = world.control ? VcsPad::directionalAxis(world.padState, true) : 0;
    if (input == 0 || (input < 0 && nearestDistance <= raiseClearance)) return;
    const float speed = input < 0 ? -10.0f : -20.0f;
    const float nativeStep = seconds * 50.0f;
    const int16_t delta = VcsPad::scaledAxis(input, speed * nativeStep / 128.0f);
    const int32_t height = std::max(0, int32_t(fork.height) + delta);
    fork.height = uint16_t(std::min(2500, height));
    fork.moving = height <= 2500;
}
