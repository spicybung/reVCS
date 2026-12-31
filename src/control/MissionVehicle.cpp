// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MissionVehicle.h"
#include "src/streaming/DtzArchive.h"
#include "src/audio/Radio.h"
#include "MissionVehicleTransform.h"
#include "ScriptGame.h"
#include "CarGenerators.h"

#include <algorithm>
#include <utility>

namespace revcs {

bool MissionVehicles::construct(int32_t handle, std::string& error) {
    const auto found = environment.missionVehicles.find(handle);
    if (found == environment.missionVehicles.end() || found->second.deleted || found->second.model < 0) {
        error = "The mission vehicle is missing or has been deleted.";
        return false;
    }

    auto& state = found->second;
    const size_t count = std::min(actors.size(), runtime.vehicles.size());
    if (state.spawnedSlot >= 0 && size_t(state.spawnedSlot) < count &&
        runtime.vehicles[state.spawnedSlot].scriptHandle == handle) return true;
    for (size_t i = 0; i < count; ++i) {
        if (runtime.vehicles[i].scriptHandle == handle) {
            state.spawnedSlot = int32_t(i);
            return true;
        }
    }

    state.spawnedSlot = -1;
    const auto model = uint32_t(state.model);
    if (!loadModel(model, error)) return false;
    const bool create = spawn == VehicleSpawn::Create;
    const auto definition = std::find_if(runtime.modelDefinitions.begin(), runtime.modelDefinitions.end(),
        [&](const auto& item) {
            if (item.modelId != model) return false;
            return !create || item.domain == eVehicleDomain::Road ||
                item.domain == eVehicleDomain::Water || (item.domain == eVehicleDomain::Air);
        });
    if (definition == runtime.modelDefinitions.end()) {
        error = "Could not read the mission vehicle settings.";
        return false;
    }

    size_t slot = 0;
    int32_t generator = -1;
    auto reserveSlot = [&]() {
        actors.reserve(runtime.vehicles.size());
        {
            const size_t previous = actors.size();
            ClearMissionVehicleSpace(runtime, actors, environment, archive.nativeWorld(), handle);
            if (spaceCleared) spaceCleared(previous);
        }
        // # VCS sets the heading after CREATE_CAR.
        slot = FindMissionGeneratorVehicle(runtime, actors, environment, state, generator, false);
        if (slot >= runtime.vehicles.size())
            slot = MissionVehicleSlot(runtime, actors, environment, player);
        if (slot >= runtime.vehicles.size()) {
            error = "The game has reached its vehicle limit.";
            return false;
        }
        BindMissionCarGenerator(runtime, actors, environment, generator, slot);
        return true;
    };
    if (create && !reserveSlot()) return false;

    CTrafficActor actor;
    actor.vehicle = true;
    actor.water = definition->domain == eVehicleDomain::Water;
    actor.position = {state.x, state.y, state.z};
    actor.yaw = state.heading + 90.0f;
    CVehicle vehicle;
    vehicle.model = size_t(definition - runtime.modelDefinitions.begin());
    vehicle.scriptHandle = handle;
    vehicle.parked = state.scriptStatus < 0 || state.scriptStatus == 4 || state.scriptStatus == 5;
    vehicle.hasDriver = !create && state.driver >= 0 && state.aiActive;
    vehicle.health = create && state.scriptStatus == 5 ? 0 : state.health;
    if (create) {
        vehicle.generator = generator;
        vehicle.heavy = state.heavy;
        vehicle.primaryColor = state.primaryColor;
        vehicle.secondaryColor = state.secondaryColor;
        vehicle.damageProofs = state.damageProofs;
        vehicle.canBeDamaged = state.canBeDamaged;
        vehicle.onlyDamagedByPlayer = state.onlyDamagedByPlayer;
        state.extinguishFireRequested = false;
    }
    ApplyVehicleDefinition(vehicle, *definition);
    // # SLUS_215.90 0x133A10 picks the station before ATTACH_PED_TO_CAR.
    if (!archive.isPsp())
        vehicle.initialRadioChannel = VcsRadio::vehicleStation(int32_t(model),
            definition->nativeRadioStation, [&] { return environment.nextNativeRandom(); });
    ChooseInitialVcsVehiclePaint(runtime, vehicle);
    if (create)
        vehicle.mass = vehicle.nativeDefinition.mass * vehicle.massMultiplier * (vehicle.heavy ? 3.0f : 1.0f);
    auto setExtents = [&]() {
        if (vehicle.model >= runtime.modelExtents.size()) return;
        const auto& extents = runtime.modelExtents[vehicle.model];
        vehicle.halfWidth = extents[0];
        vehicle.halfLength = extents[1];
        vehicle.bodyHeight = extents[2];
    };
    if (!create) setExtents();
    ApplyMissionVehicleOverrides(vehicle, actor, environment, handle);
    if (!create) ApplyMissionVehicleTransform(vehicle, actor, state, environment);
    vehicle.positionFrozen = state.positionFrozen;
    vehicle.collisionEnabled = state.collisionEnabled;
    vehicle.loadCollision = state.loadCollision;
    vehicle.canBeDamaged = state.canBeDamaged;
    vehicle.onlyDamagedByPlayer = state.onlyDamagedByPlayer;
    vehicle.visible = state.visible;
    vehicle.renderAlpha = state.renderAlpha;
    vehicle.siren = state.siren;
    vehicle.doorLock = state.doorLock;
    vehicle.wrecked = state.wrecked;
    if (create) {
        vehicle.speed = state.speed;
        ApplyMissionVehicleTransform(vehicle, actor, state, environment);
        state.headingChangedByScript = state.velocityChangedByScript = false;
        setExtents();
        if (!vehicle.nativeDefinition.hasNativeWheelDimensions && vehicle.model < runtime.modelWheelRadii.size())
            vehicle.wheelRadius = std::max(0.12f, runtime.modelWheelRadii[vehicle.model]);
    } else {
        vehicle.damageProofs = state.damageProofs;
        if (state.primaryColor >= 0) vehicle.primaryColor = state.primaryColor;
        if (state.secondaryColor >= 0) vehicle.secondaryColor = state.secondaryColor;
        if (!reserveSlot()) return false;
        vehicle.generator = generator;
    }
    InitializeVcsVehicleComponents(vehicle, environment);
    if (slot == actors.size()) actors.push_back(actor);
    else actors[slot] = actor;
    runtime.vehicles[slot] = std::move(vehicle);
    state.spawnedSlot = int32_t(slot);

    // # A reused slot must lose contacts with its previous occupant.
    for (auto& contact : runtime.vehicles) {
        if (contact.lastCollidedSlot == int32_t(slot)) contact.lastCollidedSlot = -1;
        if (contact.pendingContactSlot == int32_t(slot)) {
            contact.pendingContactSlot = -1;
            contact.pendingBodyImpact = false;
        }
    }
    if (create) state.healthChangedByScript = false;
    error.clear();
    return true;
}

}
