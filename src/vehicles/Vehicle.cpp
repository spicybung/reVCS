// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Vehicle.h"

void ApplyVehicleDefinition(CVehicle& vehicle, const CVehicleDefinition& definition) {
    vehicle.originalDrivingSettings = {};
    vehicle.riderWall = {};
    vehicle.nativeRest = {};
    vehicle.nativeVerticalDrift = 0;
    vehicle.suspensionAnchorValid = false;
    vehicle.contactsValid = false;
    vehicle.springPitchVelocity = vehicle.springRollVelocity = 0;
    vehicle.ivContactSlip = {};
    vehicle.wheelTyreStates = {};
    vehicle.wheelTyreSlip = {};
    vehicle.tyreForcesApplied = false;
    vehicle.bikeTyreAcceleration = 0;
    vehicle.bikeTyreAccelerationWorld = {};
    vehicle.bikeVisualLean = 0;
    vehicle.bikeRawSteeringAngle = 0;
    vehicle.bikeBeingPickedUp = false;
    const bool newDefinition = vehicle.nativeDefinition.modelId != definition.modelId ||
                               vehicle.nativeDefinition.vcsModelLayout != definition.vcsModelLayout;
    if (newDefinition) {
        vehicle.streetMods = {};
        vehicle.hydraulics = {};
        if (VcsPspRoadHandling(definition)) {
            vehicle.transmission = {};
            // # PSP CAutomobile constructor clears both inertia fields at 0x030CA0.
            if (definition.nativeType == 0)
                vehicle.transmission.inertiaFactor = 0;
        }
        vehicle.tyres = {};
        vehicle.tyres.random = definition.modelId == UINT32_MAX ? 1u : definition.modelId + 1u;
        vehicle.wheelContactHistoryValid = {};
        vehicle.wheelContactTimers = {};
        vehicle.bikeLeanInput = 0;
        vehicle.forklift = {};
        vehicle.steeringInput = 0;
        vehicle.steeringInputValid = false;
        vehicle.waterCannonYaw = 0;
        vehicle.waterCannonPitch = .05f;
        vehicle.vcsPlaneControlAxes = {};
        vehicle.vcsJetSkiAxes = {};
        vehicle.vcsJetSkiPose = {};
        vehicle.vcsJetSkiBrake = 0;
        vehicle.vcsJetSkiContactImpulse = 0;
        vehicle.vcsJetSkiContactNormal = {};
        vehicle.bikeLastCollisionAt = 0;
        vehicle.bikeCollisionTimeValid = false;
        if (definition.vcsHovercraft() && (definition.modelFlags & 0x100u) != 0)
            for (size_t door = 2; door < vehicle.doorDamage.size(); ++door)
                vehicle.doorDamage[door] = 3;
    }
    vehicle.nativeDefinition = definition;
    vehicle.nativeHandling = definition.hasNativeHandling;
    for (size_t i = 0; i < definition.wheels.size() && i < vehicle.wheelPositions.size(); ++i)
        vehicle.wheelPositions[i] = definition.wheels[i].restZ;
    vehicle.wheelSpringRatios = {1, 1, 1, 1};
    vehicle.wheelContacts = {};
    vehicle.wheelRadius = definition.wheelRadius(false, vehicle.wheelRadius);
    vehicle.bodyHeight = definition.bodyRoofHeight(vehicle.bodyHeight);
    vehicle.mass = definition.mass;
    vehicle.traction = definition.traction;
    if (vehicle.primaryColor < 0 && vehicle.secondaryColor < 0 && !definition.colors.empty()) {
        vehicle.colorSet = 0;
        vehicle.scriptColorSet = -1;
        vehicle.primaryColor = definition.colors.front()[0];
        vehicle.secondaryColor = definition.colors.front()[1];
    }
    if (!definition.hasNativeHandling)
        return;
    const float accelerationScale = definition.driveType == '4' ? 25000.0f : 12500.0f;
    const float nativeMaximum = definition.gears[std::clamp<unsigned>(definition.numberOfGears, 1, 5)].maximum;
    vehicle.handlingTopSpeed = std::clamp(nativeMaximum > .001f ? nativeMaximum * VehicleStepsPerSecond
                                                                : definition.maximumVelocity / 3.6f,
                                          4.0f, 65.0f);
    vehicle.handlingReverse =
        std::clamp(std::fabs(definition.reverseVelocity) * VehicleStepsPerSecond, 2.0f, 15.0f);
    vehicle.handlingEngine = std::clamp(definition.engineAcceleration * accelerationScale, 1.0f, 28.0f);
    vehicle.handlingBrake = std::clamp(definition.brakeDeceleration * 2500.0f, 2.0f, 35.0f);
    vehicle.handlingSteerLock = std::clamp(definition.steeringLock, 5.0f, 65.0f);
    vehicle.handlingDrag = std::clamp(definition.dragMultiplier / 2.0f, 0.2f, 5.0f);
    vehicle.handlingTractionLoss = std::clamp(definition.tractionLoss, 0.2f, 2.0f);
    vehicle.handlingSuspensionForce = std::clamp(definition.suspensionForce, 0.25f, 5.0f);
    vehicle.handlingSuspensionDamping = std::clamp(definition.suspensionDamping, 0.05f, 2.0f);
}

const CIvHandlingRecord* SelectIvHandlingProfile(const CVehicleDefinition& definition, bool& exact) {
    const auto* profile = IvHandlingRecord(definition.modelNameHash);
    exact = profile != nullptr;
    if (profile)
        return profile;
    uint32_t hash = 0xC1FA8DFCu; // SENTINEL: ordinary road car
    if (definition.modelNameHash == 0x51D990B9u)
        hash = 0x0A5D47CDu; // # Mesa uses Rancher gearing and 4WD, keeping its own mass.
    else if (definition.motorcycle())
        hash = definition.mass < 220 ? 0xA2F1C44Bu : 0x215FBC15u;
    else if (definition.busVehicle())
        hash = 0x460ED61Cu;
    else if (definition.mass >= 5500)
        hash = 0x87C8F94Eu;
    else if (definition.vanVehicle())
        hash = 0x896CF409u;
    else if (definition.mass >= 2500)
        hash = 0x4D79CEB5u;
    else if (definition.lowVehicle())
        hash = 0xBE49095Bu;
    return IvHandlingRecord(hash);
}

void UpdateDrivingProfile(CVehicle& vehicle, eDrivingProfile mode) {
    auto& definition = vehicle.nativeDefinition;
    auto& original = vehicle.originalDrivingSettings;
    if (original.active() && (original.mode != mode || original.modelId != definition.modelId ||
                              original.modelNameHash != definition.modelNameHash)) {
        if (original.modelId == definition.modelId && original.modelNameHash == definition.modelNameHash) {
            if (std::isfinite(definition.mass) && definition.mass > 0)
                vehicle.mass *= original.mass / definition.mass;
            definition.mass = original.mass;
            definition.turnMass = original.turnMass;
            definition.centerOfMass = original.centerOfMass;
            definition.gears = original.gears;
            definition.numberOfGears = original.gearCount;
            vehicle.transmission.gear = std::min<unsigned>(vehicle.transmission.gear, definition.numberOfGears);
            definition.maximumVelocity = original.maximumVelocity;
            definition.maximumTransmissionVelocity = original.maximumTransmissionVelocity;
            definition.maximumAiVelocity = original.maximumAiVelocity;
            definition.steeringLock = original.steeringLock;
            vehicle.handlingTopSpeed = original.runtimeTopSpeed;
            vehicle.handlingSteerLock = original.runtimeSteering;
            definition.dragMultiplier = original.drag;
            definition.engineAcceleration = original.engine;
            definition.engineInertia = original.inertia;
            definition.brakeDeceleration = original.brake;
            definition.brakeBias = original.brakeBias;
            definition.traction = original.traction;
            definition.tractionLoss = original.tractionLoss;
            definition.tractionBias = original.tractionBias;
            definition.suspensionForce = original.suspensionForce;
            definition.suspensionDamping = original.suspensionDamping;
            definition.suspensionBias = original.suspensionBias;
            definition.collisionDamage = original.collisionDamage;
            definition.driveType = original.driveType;
            vehicle.traction = original.runtimeTraction;
            vehicle.handlingEngine = original.runtimeEngine;
            vehicle.handlingBrake = original.runtimeBrake;
            vehicle.handlingDrag = original.runtimeDrag;
            vehicle.handlingTractionLoss = original.runtimeTractionLoss;
            vehicle.handlingSuspensionForce = original.runtimeSuspensionForce;
            vehicle.handlingSuspensionDamping = original.runtimeSuspensionDamping;
        }
        original = {};
        // # Let the next input step reconstruct its starting angle using the new lock.
        vehicle.steeringInputValid = false;
    }
    const bool localRoadTune =
        (definition.bicycle() || definition.nativeType == 9 || !definition.hasNativeHandling);
    if ((mode != eDrivingProfile::IV && mode != eDrivingProfile::VI) || original.active() ||
        (!definition.hasNativeHandling && !localRoadTune) || definition.domain != eVehicleDomain::Road ||
        !std::isfinite(definition.mass) || definition.mass <= 0)
        return;
    bool exact = false;
    const auto* record =
        mode == eDrivingProfile::IV && !localRoadTune ? SelectIvHandlingProfile(definition, exact) : nullptr;
    if (mode == eDrivingProfile::IV && !localRoadTune &&
        (!record || record->mass <= 0 || record->maximumKmh <= 0 || record->steeringDegrees <= 0))
        return;
    if (mode == eDrivingProfile::IV && VcsPspRoadHandling(definition) && definition.nativeType == 0 &&
        vehicle.transmission.engineSpeed == 0 && vehicle.transmission.inertiaFactor == 0)
        vehicle.transmission.inertiaFactor = 1;
    vehicle.ivContactSlip = {};
    original.mode = mode;
    original.modelId = definition.modelId;
    original.modelNameHash = definition.modelNameHash;
    vehicle.steeringInputValid = false;
    original.mass = definition.mass;
    original.turnMass = definition.turnMass;
    original.centerOfMass = definition.centerOfMass;
    original.gearCount = definition.numberOfGears;
    original.gears = definition.gears;
    original.maximumVelocity = definition.maximumVelocity;
    original.maximumTransmissionVelocity = definition.maximumTransmissionVelocity;
    original.maximumAiVelocity = definition.maximumAiVelocity;
    original.steeringLock = definition.steeringLock;
    original.runtimeTopSpeed = vehicle.handlingTopSpeed;
    original.runtimeSteering = vehicle.handlingSteerLock;
    original.drag = definition.dragMultiplier;
    original.engine = definition.engineAcceleration;
    original.inertia = definition.engineInertia;
    original.brake = definition.brakeDeceleration;
    original.brakeBias = definition.brakeBias;
    original.traction = definition.traction;
    original.tractionLoss = definition.tractionLoss;
    original.tractionBias = definition.tractionBias;
    original.suspensionForce = definition.suspensionForce;
    original.suspensionDamping = definition.suspensionDamping;
    original.suspensionBias = definition.suspensionBias;
    original.collisionDamage = definition.collisionDamage;
    original.driveType = definition.driveType;
    original.runtimeTraction = vehicle.traction;
    original.runtimeEngine = vehicle.handlingEngine;
    original.runtimeBrake = vehicle.handlingBrake;
    original.runtimeDrag = vehicle.handlingDrag;
    original.runtimeTractionLoss = vehicle.handlingTractionLoss;
    original.runtimeSuspensionForce = vehicle.handlingSuspensionForce;
    original.runtimeSuspensionDamping = vehicle.handlingSuspensionDamping;
    // # The Mesa uses a fallback IV record. Keep the truck's own ride height and balance.
    const bool tallTruck = definition.modelNameHash == 0x51D990B9u || definition.modelNameHash == 0x4D79CEB5u;
    const float compressionFloor = tallTruck ? 1.06f : .90f;
    const float reboundFloor = tallTruck ? 1.25f : 1.05f;
    const float axleTransfer = tallTruck ? .18f : .07f;
    if (localRoadTune) {
        original.preserveTransmissionCadence = true;
        const auto tuning = VcsVehicleControlTuning(mode, definition);
        definition.engineAcceleration *= tuning.drive;
        definition.brakeDeceleration *= tuning.brake;
        definition.steeringLock *= tuning.steering;
        vehicle.handlingEngine *= tuning.drive;
        vehicle.handlingBrake *= tuning.brake;
        vehicle.handlingSteerLock *= tuning.steering;
        if (!definition.twoWheels()) {
            original.compressionScale = mode == eDrivingProfile::IV ? compressionFloor : 1.03f;
            original.reboundScale = mode == eDrivingProfile::IV ? reboundFloor : 1.30f;
            original.antiRoll = mode == eDrivingProfile::VI ? .25f : axleTransfer;
        }
        return;
    }
    if (mode == eDrivingProfile::VI) {
        const auto tuning = ViVehicleTuning(definition);
        definition.engineAcceleration *= tuning.power;
        definition.brakeDeceleration *= tuning.braking;
        definition.traction *= tuning.grip;
        definition.tractionLoss *= tuning.slidingGrip;
        definition.suspensionForce *= tuning.spring;
        definition.centerOfMass[2] += tuning.centerHeight;
        original.compressionScale = tuning.compression;
        original.reboundScale = tuning.rebound;
        original.antiRoll = tuning.antiRoll;
        vehicle.handlingEngine = std::clamp(original.runtimeEngine * tuning.power, 1.0f, 28.0f);
        vehicle.handlingBrake = std::clamp(original.runtimeBrake * tuning.braking, 2.0f, 35.0f);
        vehicle.traction = original.runtimeTraction * tuning.grip;
        vehicle.handlingTractionLoss = std::clamp(original.runtimeTractionLoss * tuning.slidingGrip, .2f, 2.0f);
        vehicle.handlingSuspensionForce =
            std::clamp(original.runtimeSuspensionForce * tuning.spring, .25f, 5.0f);
        return;
    }
    const float targetMass = exact ? record->mass : definition.mass;
    const float ratio = targetMass / definition.mass;
    definition.mass = targetMass;
    if (std::isfinite(definition.turnMass) && definition.turnMass > 0)
        definition.turnMass *= ratio;
    if (exact)
        definition.centerOfMass = {record->centerX, record->centerY, record->centerZ};
    if (!definition.twoWheels())
        definition.centerOfMass[2] = std::min(original.centerOfMass[2], definition.centerOfMass[2]);
    definition.steeringLock = record->steeringDegrees;
    // # IV 1.2.0.59, C72DB0 and C2F880. The gearbox works from 120% of the road speed.
    const float roadSpeed = record->maximumKmh / (3.6f * VehicleStepsPerSecond);
    const float gearLimit = 1.2f * roadSpeed;
    const unsigned count = std::clamp<unsigned>(unsigned(record->gearCount), 1, 7);
    definition.numberOfGears = uint8_t(count);
    definition.maximumTransmissionVelocity = gearLimit;
    definition.maximumAiVelocity = roadSpeed;
    vehicle.transmission.gear = std::min(vehicle.transmission.gear, count);
    // # Keep the Stories reverse gate. Give adjacent forward gears separate shift points.
    const float firstDown = definition.gears[1].downshift;
    for (unsigned gear = 1; gear <= count; ++gear) {
        const float exponent = count == 1 ? 0.f : float(count - gear) / float(count - 1);
        const float limit = gearLimit / std::pow(10.f / 3.f, exponent);
        const float down = gear == 1 ? firstDown : definition.gears[gear - 1].upshift * .76f;
        definition.gears[gear] = {limit, gear == count ? limit : limit * .95f, down};
    }
    definition.maximumVelocity = record->maximumKmh;
    // # Relative factors preserve the native engine's units and limit cross-engine extremes.
    const auto factor = [](float value, float reference) { return std::clamp(value / reference, 0.5f, 2.0f); };
    // # The IV loader converts drag once. The Stories resistance function accepts this small coefficient directly.
    definition.dragMultiplier = record->drag * .0001f;
    definition.engineAcceleration *= factor(record->driveForce, 0.20f);
    definition.engineInertia *= factor(record->driveInertia, 1.0f);
    definition.brakeDeceleration *= factor(record->brakeForce, 0.26f);
    definition.brakeBias = std::clamp(record->brakeBias, 0.1f, 0.9f);
    definition.traction *= factor(record->tractionMax, 1.45f);
    definition.tractionLoss *= factor(record->tractionMin, 1.15f);
    definition.tractionBias = std::clamp(record->tractionBias, 0.1f, 0.9f);
    const float springScale = std::max(tallTruck ? .90f : .50f, factor(record->suspensionForce, 2.0f));
    definition.suspensionForce *= springScale;
    const float damping = factor((record->suspensionCompression + record->suspensionRebound) * 0.5f, 1.3f);
    definition.suspensionDamping *= damping;
    original.compressionScale = factor(record->suspensionCompression, 1.3f) / damping;
    original.reboundScale = factor(record->suspensionRebound, 1.3f) / damping;
    if (!definition.twoWheels()) {
        original.compressionScale = std::max(original.compressionScale, compressionFloor / damping);
        original.reboundScale = std::max(original.reboundScale, reboundFloor / damping);
        original.antiRoll = axleTransfer;
    }
    definition.suspensionBias = std::clamp(record->suspensionBias, 0.1f, 0.9f);
    definition.collisionDamage *= factor(record->collisionDamage, 0.8f);
    if (!definition.twoWheels()) {
        definition.driveType = record->driveBias >= .999f ? 'F' : record->driveBias <= .001f ? 'R' : '4';
        // # Native engine acceleration is already expressed per driven wheel.
        const float oldPowered = original.driveType == '4' ? 4.f : 2.f;
        const float newPowered = definition.driveType == '4' ? 4.f : 2.f;
        definition.engineAcceleration *= oldPowered / newPowered;
    }
    vehicle.traction = original.runtimeTraction * factor(record->tractionMax, 1.45f);
    vehicle.handlingEngine =
        std::clamp(original.runtimeEngine * factor(record->driveForce, 0.20f), 1.0f, 28.0f);
    vehicle.handlingBrake = std::clamp(original.runtimeBrake * factor(record->brakeForce, 0.26f), 2.0f, 35.0f);
    vehicle.handlingDrag = std::clamp(original.runtimeDrag * factor(record->drag, 6.5f), 0.2f, 5.0f);
    vehicle.handlingTractionLoss =
        std::clamp(original.runtimeTractionLoss * factor(record->tractionMin, 1.15f), 0.2f, 2.0f);
    vehicle.handlingSuspensionForce = std::clamp(original.runtimeSuspensionForce * springScale, 0.25f, 5.0f);
    vehicle.handlingSuspensionDamping =
        std::clamp(original.runtimeSuspensionDamping *
                       (definition.twoWheels() ? damping : std::max(damping, reboundFloor)),
                   0.05f, 2.0f);
    vehicle.mass *= ratio;
    vehicle.handlingTopSpeed = record->maximumKmh / 3.6f;
    vehicle.handlingSteerLock = record->steeringDegrees;
}
