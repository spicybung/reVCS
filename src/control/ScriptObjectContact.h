// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/entities/Physical.h"
#include "ScriptObject.h"
#include "src/vehicles/VehicleOccupants.h"

bool ScriptObjectModelsTouch(const CColModel& first,
    const std::array<float,16>& firstMatrix,const CColModel& second,
    const std::array<float,16>& secondMatrix);
bool CollisionModelsPenetrate(const CColModel& first,
    const std::array<float,16>& firstMatrix,const CColModel& second,
    const std::array<float,16>& secondMatrix,float sphereInset);

inline float ScriptCollisionReach(const CColModel& model) {
    float reach = ScriptBoxReach(model.minimum, model.maximum);
    for (const auto& sphere : model.spheres) {
        if (!(sphere.radius > 0.0f)) continue;
        const auto& p = sphere.center;
        reach = std::max(reach, std::fabs(p.x) + std::fabs(p.y) + std::fabs(p.z) + sphere.radius);
    }
    return reach;
}

struct CScriptVehicleContactQuery {
    const CColModel& model;
    std::array<float,16> frame;
    float reach;

    CScriptVehicleContactQuery(const CScriptWorld::Object& object,
        const std::array<float,3>& position, const CColModel& collision)
        : model(collision), frame(ScriptObjectMatrix(position[0], position[1], position[2],
            object.rotationX, object.rotationY, object.heading)), reach(ScriptCollisionReach(collision)) {}

    template<class Vehicle,class Actor>
    bool touches(const Vehicle& vehicle, const Actor& actor) const {
        const auto& definition = vehicle.nativeDefinition;
        if (!definition.collision) return false;
        const auto& target = *definition.collision;
        if (model.spheres.empty() && target.spheres.empty()) return false;
        const bool water = definition.domain == eVehicleDomain::Water;
        if (!water) {
            const auto& root = definition.previewRoot;
            float scale = 1.0f;
            for (size_t column = 0; column < 3; ++column) {
                const auto offset = column * 4;
                scale = std::max(scale, std::fabs(root[offset]) + std::fabs(root[offset+1]) +
                    std::fabs(root[offset+2]));
            }
            // # Suspension lift is vertical. The ground correction cancels a native preview-root translation before the vehicle's roll, pitch and yaw.
            const float rootOffset = std::fabs(root[12]) + std::fabs(root[13]) + std::fabs(root[14]);
            const float shift = definition.hasNativeSuspension ? 0.0f :
                rootOffset + std::fabs(definition.previewMinimumZ);
            const float rounding = 32.0f * std::numeric_limits<float>::epsilon() * rootOffset;
            const float distance = reach + scale * ScriptCollisionReach(target) + shift + rounding;
            if (ScriptBoundsSeparated(frame[12], actor.position.x, distance) ||
                ScriptBoundsSeparated(frame[13], actor.position.y, distance)) return false;
        }
        const auto carFrame = VehicleMatrixProduct(VehicleMeshFrame(definition,
            {actor.position.x,actor.position.y,actor.position.z},actor.yaw,definition.previewMinimumZ,
            vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
            water),definition.previewRoot);
        return ScriptObjectModelsTouch(model,frame,target,carFrame);
    }
};

inline bool VcsScriptObjectContact(CScriptWorld& world,
    const std::map<uint32_t, CColModel>& models,
    CScriptWorld::Object& moving,
    const std::array<float, 3>& position) {
    if (!moving.collisionEnabled || moving.model < 0 ||
        !std::all_of(position.begin(), position.end(), [](float value) { return std::isfinite(value); }))
        return false;
    const auto movingModel = models.find(uint32_t(moving.model));
    if (movingModel == models.end())
        return false;
    const auto movingMatrix = ScriptObjectMatrix(position[0], position[1], position[2],
        moving.rotationX, moving.rotationY, moving.heading);
    const CScriptObjectBox movingBounds{movingModel->second.minimum, movingModel->second.maximum,
        {position[0], position[1], position[2]}, moving.heading, moving.rotationX, moving.rotationY};
    bool collided = false;
    for (auto& target : world.objects) {
        if (target.handle == moving.handle || !target.collisionEnabled ||
            target.area != moving.area || target.model < 0)
            continue;
        const auto targetModel = models.find(uint32_t(target.model));
        if (targetModel == models.end())
            continue;
        // # Supported dynamic pairs are handled by the impulse solver. Leave the fallback for box-only pairs and frozen or attached objects.
        if (moving.dynamic && target.dynamic && !target.positionFrozen &&
            !target.damage.disableMoveForce && moving.attachedCharacter < 0 &&
            moving.attachedVehicle < 0 && target.attachedCharacter < 0 && target.attachedVehicle < 0 &&
            (!movingModel->second.spheres.empty() || !targetModel->second.spheres.empty()))
            continue;
        const CScriptObjectBox targetBounds{targetModel->second.minimum, targetModel->second.maximum,
            {target.x, target.y, target.z}, target.heading, target.rotationX, target.rotationY};
        if (!ScriptBoxesOverlap(movingBounds, targetBounds))
            continue;
        const auto targetMatrix = ScriptObjectMatrix(target.x, target.y, target.z,
            target.rotationX, target.rotationY, target.heading);
        if (!ScriptObjectModelsTouch(movingModel->second, movingMatrix,
            targetModel->second, targetMatrix))
            continue;
        collided = true;
        if (moving.recordsCollisions)
            moving.collided = true;
        if (target.recordsCollisions)
            target.collided = true;
    }
    return collided;
}
