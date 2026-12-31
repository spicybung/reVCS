// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ScriptHost.h"
#include "src/peds/PlayerPed.h"
#include "src/weapons/Weapon.h"
#include "Restart.h"
#include "src/vehicles/VehiclePassengers.h"
#include "src/vehicles/VehicleOccupants.h"
#include "MissionVehicleTransform.h"
#include "src/renderer/Renderer.h"

namespace revcs {

void bindVehicleCommands(const ScriptHost& host) {
    auto& environment = host.environment;
    auto& runtime = host.runtime;
    auto& archive = host.archive;
    const bool vcs = host.vcs;
    auto& vehicles = host.vehicles;

    BindVehicleAutopilotCallbacks(runtime, vehicles, archive.nativeWorld());
    environment.findAmbientVehicleNoSave = [&environment, &runtime, &vehicles](const std::array<float, 4>& bounds,
        int32_t model, bool aliveOnly) {
        return FindAmbientVehicleNoSave(runtime, vehicles,
            environment, bounds, model, aliveOnly);
    };
    environment.vehicleIsTaxi = [&environment, &runtime](int32_t handle) {
        const auto found = environment.missionVehicles.find(handle);
        if (found == environment.missionVehicles.end() || found->second.deleted) return false;
        const int slot = found->second.spawnedSlot;
        if (slot < 0 || size_t(slot) >= runtime.vehicles.size()) return false;
        const auto model = runtime.vehicles[size_t(slot)].model;
        if (model >= runtime.modelNames.size()) return false;
        const auto& name = runtime.modelNames[model];
        return name == "taxi" || name == "cabbie" || name == "borgnine";
    };
    environment.clearRestartTaxi = [&environment, &runtime] {
        ClearRestartTaxi(runtime, environment, runtime.restartTaxi);
    };
    environment.wreckMissionVehicleWithoutExplosion = [&runtime, &vehicles](int32_t handle) {
        return WreckMissionVehicleWithoutExplosion(runtime, vehicles, handle);
    };
    environment.vehiclePassengerCapacity = [&environment, &archive, vcs](int32_t handle) {
        const auto found = environment.missionVehicles.find(handle);
        if (found == environment.missionVehicles.end() || found->second.deleted) return 0;
        return NativePassengerCapacity(DecodeVehicleDefinition(archive.unpackedBytes(),
            uint32_t(found->second.model), vcs));
    };
    environment.vehicleMaximumAiSpeed = [&environment, &archive, vcs](int32_t handle) {
        const auto found = environment.missionVehicles.find(handle);
        if (found == environment.missionVehicles.end()) return -1.0f;
        const auto definition = DecodeVehicleDefinition(archive.unpackedBytes(),
            uint32_t(found->second.model), vcs);
        return definition.hasNativeHandling ? definition.maximumAiVelocity : -1.0f;
    };
    environment.vehiclePaintRgb = [&runtime, &archive, vcs](
        int32_t model, int32_t index, std::array<uint8_t, 3>& color) {
        if (VcsBonusCar(uint32_t(model)) && index >= 240 && index < 256) {
            for (const auto& definition : runtime.modelDefinitions) {
                if (definition.modelId != uint32_t(model)) continue;
                color = definition.customPaintColors[size_t(index - 240)];
                return true;
            }
        }
        return VehiclePaintRgb(archive.unpackedBytes(), vcs, model, index, color);
    };
    environment.vehicleColorSetCount = [&environment, &archive, vcs](int32_t handle, bool script) -> int32_t {
        const auto found = environment.missionVehicles.find(handle);
        if (found == environment.missionVehicles.end()) return -1;
        const auto definition = DecodeVehicleDefinition(archive.unpackedBytes(),
            uint32_t(found->second.model), vcs);
        if (definition.domain == eVehicleDomain::Unknown) return -1;
        return int32_t(script ? definition.scriptColors.size() : definition.colors.size());
    };
    environment.vehicleColorSet = [&environment, &archive, vcs](int32_t handle, bool script, int32_t selected,
        std::array<int32_t, 2>& colors) {
        const auto found = environment.missionVehicles.find(handle);
        if (found == environment.missionVehicles.end()) return false;
        const auto definition = DecodeVehicleDefinition(archive.unpackedBytes(),
            uint32_t(found->second.model), vcs);
        const auto& sets = script ? definition.scriptColors : definition.colors;
        if (selected < 0 || size_t(selected) >= sets.size()) return false;
        colors = {sets[size_t(selected)][0], sets[size_t(selected)][1]};
        return true;
    };
    environment.vehicleExitPosition = [&environment, &archive, vcs](
        int32_t handle, int32_t seat, std::array<float, 3>& result) {
        const auto found = environment.missionVehicles.find(handle);
        if (found == environment.missionVehicles.end()) return false;
        const auto& car = found->second;
        const auto definition = DecodeVehicleDefinition(archive.unpackedBytes(), uint32_t(car.model), vcs);
        if (!definition.hasNativeDummies) return false;
        const auto nativeSeat = definition.seatPosition(seat < 0 ? 0u : unsigned(seat + 1));
        const float width = definition.collision ?
            std::max(std::fabs(definition.collision->minimum.x), std::fabs(definition.collision->maximum.x)) : .8f;
        const float angle = car.heading * .0174532925199433f;
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        const float preferred = seat >= 0 && seat % 2 == 0 ? 1.0f : -1.0f;
        for (float side : {preferred, -preferred}) {
            CVector exit{car.x + c * side * (width + .5f) - s * nativeSeat[1],
                car.y + s * side * (width + .5f) + c * nativeSeat[1], car.z};
            float ground = 0;
            if (environment.groundHeightAt &&
                environment.groundHeightAt({exit.x, exit.y, exit.z+1.2f}, ground) &&
                std::fabs(ground-exit.z) < 2.0f) exit.z = ground;
            if (!NativeBodyClear(archive.nativeWorld(), exit, NativeCharacterBody())) continue;
            result = {exit.x, exit.y, exit.z};
            return true;
        }
        return false;
    };
    environment.vehicleWorldMatrix = [&environment, &runtime, &vehicles](
        int32_t handle, std::array<float, 16>& matrix) {
        const auto found = environment.missionVehicles.find(handle);
        if (found == environment.missionVehicles.end() || found->second.deleted) return false;
        const auto& scripted = found->second;
        const int32_t slot = scripted.spawnedSlot;
        if (slot >= 0 && size_t(slot) < runtime.vehicles.size() && size_t(slot) < vehicles.size() &&
            runtime.vehicles[size_t(slot)].scriptHandle == handle) {
            const auto& vehicle = runtime.vehicles[size_t(slot)];
            const auto& actor = vehicles[size_t(slot)];
            matrix = MissionVehicleWorldMatrix(vehicle, actor, scripted);
        } else matrix = VehicleMeshFrame(CVehicleDefinition{},
            {scripted.x, scripted.y, scripted.z}, scripted.heading+90.0f, 0, 0,
            scripted.rotation[0], scripted.rotation[1]);
        return true;
    };
    environment.vehicleBasis = [&environment](int32_t handle, std::array<float, 9>& basis) {
        VehicleMatrix frame;
        if (!environment.vehicleWorldMatrix(handle, frame)) return false;
        basis = {frame[0], frame[1], frame[2], frame[4], frame[5], frame[6], frame[8], frame[9], frame[10]};
        return true;
    };
    environment.vehicleWorldVelocity = [&environment, &runtime, &vehicles](
        int32_t handle, std::array<float, 3>& velocity) {
        const auto found = environment.missionVehicles.find(handle);
        if (found == environment.missionVehicles.end() || found->second.deleted) return false;
        const auto& scripted = found->second;
        const int32_t slot = scripted.spawnedSlot;
        velocity = scripted.velocity;
        if (!scripted.velocityChangedByScript && slot >= 0 && size_t(slot) < runtime.vehicles.size() &&
            size_t(slot) < vehicles.size() && runtime.vehicles[size_t(slot)].scriptHandle == handle) {
            const auto& vehicle = runtime.vehicles[size_t(slot)];
            const float yaw = vehicles[size_t(slot)].yaw*.0174532925199433f;
            velocity = {std::cos(yaw) * vehicle.speed-std::sin(yaw) * vehicle.lateralSpeed,
                std::sin(yaw) * vehicle.speed+std::cos(yaw) * vehicle.lateralSpeed, vehicle.verticalSpeed};
        }
        return true;
    };
    environment.vehicleContacts = [&environment, &runtime, &vehicles](int32_t handle) {
        CScriptWorld::VehicleContacts result;
        const auto found = environment.missionVehicles.find(handle);
        if (found == environment.missionVehicles.end() || found->second.deleted) return result;
        const int32_t slot = found->second.spawnedSlot;
        if (slot < 0 || size_t(slot) >= vehicles.size() || size_t(slot) >= runtime.vehicles.size()) return result;
        const auto& vehicle = runtime.vehicles[size_t(slot)];
        if (vehicle.scriptHandle != handle) return result;
        // # CPhysical initializes an empty contact list before suspension runs.
        result.valid = true;
        result.twoWheels = vehicle.nativeDefinition.twoWheels();
        result.wheels = vehicle.wheelContacts;
        result.bodyContact = vehicle.bodyContact;
        result.speed = std::hypot(vehicle.speed, vehicle.lateralSpeed, vehicle.verticalSpeed);
        std::array<float, 9> basis{};
        if (environment.vehicleBasis(handle, basis)) {
            result.forwardZ = basis[5];
            result.rightZ = basis[2];
        }
        return result;
    };
}

}
