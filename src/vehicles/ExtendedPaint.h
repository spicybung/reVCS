// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Game.h"
#include "src/control/RunningScript.h"
#include <array>
#include <cstdint>

namespace VcsExtendedPaint {

using Color = std::array<uint8_t,3>;
struct Finish {
    Color body;
    Color trim;

    const Color& channel(int slot) const { return slot == 0 ? body : trim; }
};

inline constexpr Finish finishes[] = {
    {{ 25, 82, 75}, {185,190,166}}, // Cypress green and pewter
    {{ 29, 68,114}, { 20, 37, 58}}, // Atlantic blue
    {{137, 46, 49}, {233,215,182}}, // Cranberry and ivory
    {{165,184,195}, { 41, 65, 82}}, // Ice blue
    {{175,111, 57}, { 71, 44, 33}}, // Copper
    {{183,169,134}, { 76, 62, 51}}, // Champagne
    {{ 79, 38, 69}, {160,147,160}}, // Aubergine
    {{ 48, 54, 65}, {132,143,148}}, // Gunmetal
    {{103,165,149}, {239,231,209}}, // Seafoam
    {{220,207,184}, { 91, 41, 37}}, // Pearl and oxblood
    {{ 93,112, 74}, { 44, 54, 39}}, // Laurel
    {{ 25,116,133}, { 29, 44, 52}}, // Lagoon
    {{199, 74, 42}, { 53, 45, 43}}, // Burnt orange
    {{143,143,174}, { 72, 67, 89}}, // Heather
    {{217,151,121}, {115, 56, 44}}, // Coral
    {{ 91,104,118}, {183,199,202}}, // Slate
    {{ 26, 72,191}, {230,235,238}}, // Cobalt
    {{230,165, 32}, { 40, 38, 35}}, // Amber
    {{196, 30, 57}, { 37, 30, 36}}, // Candy red
    {{ 10,163,155}, { 29, 41, 53}}, // Turquoise
    {{119, 61,172}, {205,191,224}}, // Ultraviolet
    {{145,191, 46}, { 35, 43, 33}}, // Lime
    {{225, 87, 23}, { 26, 32, 40}}, // Tangerine
    {{197, 47,119}, { 59, 26, 53}}  // Raspberry
};

inline const Finish* select(const CGame& runtime, const CVehicle& vehicle) {
    if (!runtime.extendedAndSaFeatures || vehicle.driverModel == SIZE_MAX || vehicle.coopControlled ||
        vehicle.generator >= 0 || vehicle.scriptColorSet >= 0 || vehicle.missionDriver ||
        vehicle.serviceRole != eServiceRole::Civilian || vehicle.vcsViceUnit ||
        vehicle.serviceAutopilot || vehicle.fortBaxterResponder || vehicle.charred) return nullptr;
    const auto& model = vehicle.nativeDefinition;
    const bool bike = model.motorcycle();
    if (model.domain != eVehicleDomain::Road || (!bike && model.nativeType != 0) ||
        model.vehicleClass < 0 || model.vehicleClass > 8 || model.vehicleClass == 6 ||
        model.busVehicle() || vehicle.taxiLight) return nullptr;
    if (vehicle.model < runtime.modelServiceRoles.size() &&
        runtime.modelServiceRoles[vehicle.model] != eServiceRole::Civilian) return nullptr;
    if (vehicle.model < runtime.modelNames.size()) {
        const auto& name = runtime.modelNames[vehicle.model];
        if (name == "taxi" || name == "cabbie" || name == "borgnine" || name == "securica" ||
            name == "trash" || name == "mrwhoo" || name == "topfun" || name == "coach") return nullptr;
    }
    if (vehicle.scriptHandle >= 0) {
        if (!runtime.missionEnvironment) return nullptr;
        const auto& cars = runtime.missionEnvironment->missionVehicles;
        const auto found = cars.find(vehicle.scriptHandle);
        if (found == cars.end() || !found->second.ambientOrigin || found->second.persistent ||
            found->second.scriptColorSet >= 0) return nullptr;
    }
    if (vehicle.colorSet >= 0 && size_t(vehicle.colorSet) < model.colors.size()) {
        const auto& pair = model.colors[size_t(vehicle.colorSet)];
        if (pair[0] != vehicle.primaryColor || pair[1] != vehicle.secondaryColor) return nullptr;
    } else if (vehicle.primaryColor >= 0 || vehicle.secondaryColor >= 0) {
        return nullptr;
    }

    uint32_t value = model.modelId * 0x9e3779b9u + uint32_t(vehicle.driverModel);
    value ^= uint32_t(vehicle.primaryColor) * 0x85ebca6bu;
    value ^= uint32_t(vehicle.secondaryColor) * 0xc2b2ae35u;
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    // # Leave most traffic in retail colours. Bikes get a stronger mix.
    if (value % (bike ? 2u : 3u)) return nullptr;
    return &finishes[(value >> 8) % std::size(finishes)];
}

} // namespace VcsExtendedPaint
