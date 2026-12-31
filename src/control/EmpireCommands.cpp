// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EmpireCommands.h"
#include "ScriptOperand.h"
#include "Empire.h"
#include "RunningScript.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace reVCS {
namespace {

using revcs::Operand;
using revcs::readOperand;
using revcs::writeOperand;

// # MAIN.SCM reads the same six fields in the order used to write them.
int propertyCommand(CRunningScript& vm, uint16_t command, std::string& error) {
    Operand index, value;
    if (!vm.environment || !readOperand(vm, index) || !readOperand(vm, value) ||
        index.bits < 0 || size_t(index.bits) >= vm.environment->empireSites.size()) {
        error = "Empire property command requires site 0..29 and a value or output.";
        return -1;
    }
    auto& site = vm.environment->empireSites[size_t(index.bits)];
    int32_t result;
    switch (command) {
    case 0x045F: site.owner = value.bits; return 1;
    case 0x0460: site.type = value.bits; return 1;
    case 0x0461: site.scale = value.bits; return 1;
    case 0x0462: site.condition = value.bits; return 1;
    case 0x0463: site.damaged = value.bits != 0; return 1;
    case 0x0464: site.state = value.bits; return 1;
    case 0x0466: result = site.owner; break;
    case 0x0467: result = site.type; break;
    case 0x0468: result = site.scale; break;
    case 0x0469: result = site.condition; break;
    case 0x046A: result = int32_t(site.damaged); break;
    case 0x046B: result = site.state; break;
    default: return 0;
    }
    if (!writeOperand(vm, value, result)) {
        error = "Empire property output is not writable.";
        return -1;
    }
    return 1;
}

int transformCommand(CRunningScript& vm, uint16_t command, std::string& error) {
    Operand site;
    if (!readOperand(vm, site) || site.bits < 0 || size_t(site.bits) >= VcsEmpireSites.size()) {
        error = "Empire transform query requires a retail site index 0..29.";
        return -1;
    }
    std::array<Operand, 3> outputs{};
    const size_t count = command == 0x0465 ? 3 : 1;
    for (size_t i = 0; i < count; ++i) {
        if (!readOperand(vm, outputs[i]) || !outputs[i].reference) {
            error = "Empire transform query requires writable outputs.";
            return -1;
        }
    }
    const auto& transform = VcsEmpireSites[size_t(site.bits)];
    for (size_t i = 0; i < count; ++i) {
        const float value = command == 0x0465 ? transform[i] : transform[3] * 57.2957763671875f;
        int32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        if (!writeOperand(vm, outputs[i], bits)) {
            error = "Empire transform output is invalid.";
            return -1;
        }
    }
    return 1;
}

int buildingCommand(CRunningScript& vm, std::string& error) {
    Operand site, output;
    if (!vm.environment || !vm.environment->empireBuildingHandle) {
        error = "Empire building query requires the live animated-building pool.";
        return -1;
    }
    if (!readOperand(vm, site) || !readOperand(vm, output) || !output.reference) {
        error = "Empire building query requires a site and a writable output.";
        return -1;
    }
    auto& world = *vm.environment;
    world.lastEmpireQuery = site.bits;
    if (!writeOperand(vm, output, world.empireBuildingHandle(site.bits))) {
        error = "Empire building handle could not be written.";
        return -1;
    }
    return 1;
}

// # Native handler 0x1862E0 stores the low byte for each gang.
int ownershipCommand(CRunningScript& vm, std::string& error) {
    if (!vm.environment) {
        error = "Empire ownership totals require a live world.";
        return -1;
    }
    auto totals = vm.environment->empireSitesOwned;
    for (auto& total : totals) {
        Operand value;
        if (!readOperand(vm, value)) {
            error = "Empire ownership totals have truncated operands.";
            return -1;
        }
        total = uint8_t(value.bits);
    }
    vm.environment->empireSitesOwned = totals;
    return 1;
}

// # Retail uses unsigned 32-bit counters. Keep the highest single payout.
int statisticsCommand(CRunningScript& vm, uint16_t command, std::string& error) {
    if (!vm.environment) {
        error = "Empire statistics require a live environment.";
        return -1;
    }
    const bool attackOrDefense = command >= 0x050A && command <= 0x050D;
    const bool businessCount = command == 0x04E5;
    const bool completedJob = command == 0x0546;
    const size_t count = attackOrDefense ? 0 : businessCount ? 2 : 1;
    std::array<Operand, 2> values{};
    for (size_t i = 0; i < count; ++i) {
        if (!readOperand(vm, values[i])) {
            error = "Empire statistics command has a truncated operand.";
            return -1;
        }
    }
    auto& statistics = vm.environment->statistics;
    std::string key;
    uint32_t amount = 1;
    if (businessCount || completedJob) {
        const int32_t business = values[0].bits;
        if (business < 1 || business > 6) {
            error = "Empire business type must be from 1 through 6.";
            return -1;
        }
        key = businessCount ? "EmpireBusinessesOwnedType" : "EmpireJobsCompletedType";
        key += std::to_string(business);
        if (businessCount) {
            statistics[key] = uint8_t(values[1].bits);
            return 1;
        }
    } else if (attackOrDefense) {
        static constexpr const char* keys[] = {
            "EmpireAttacksSuccessful", "EmpireAttacksUnsuccessful",
            "EmpireDefensesSuccessful", "EmpireDefensesUnsuccessful"
        };
        key = keys[command - 0x050A];
    } else {
        static constexpr const char* keys[] = {
            "EmpireMoneySpentOnDevelopment", "EmpireMoneySpentOnRepair",
            "EmpireLargestBuildingEarning", "EmpireMoneyEarnedFromBuildings"
        };
        key = keys[command - 0x0550];
        amount = uint32_t(values[0].bits);
    }

    auto found = statistics.find(key);
    // # Older saves wrote these two counters under different names.
    if (found == statistics.end() && (command == 0x050B || command == 0x050C)) {
        found = statistics.find(command == 0x050B ?
            "EmpireAttackUnsuccessful" : "EmpireSiteDefendedSuccessfully");
    }
    const double stored = found == statistics.end() ? 0.0 : found->second;
    if (!std::isfinite(stored) || stored < 0.0 || stored > double(UINT32_MAX)) {
        error = "Empire statistic is outside its native unsigned 32-bit range.";
        return -1;
    }
    const uint32_t previous = uint32_t(stored);
    statistics[key] = command == 0x0552 ? std::max(previous, amount) : uint32_t(previous + amount);
    return 1;
}

} // namespace

int executeEmpireCommand(CRunningScript& vm, uint16_t command, std::string& error) {
    if (command == 0x0465 || command == 0x046C) return transformCommand(vm, command, error);
    if (command >= 0x045F && command <= 0x046B) return propertyCommand(vm, command, error);
    if (command == 0x047B) return buildingCommand(vm, error);
    if (command == 0x0489) {
        if (!vm.environment) {
            error = "Empire HUD requires a live world.";
            return -1;
        }
        vm.environment->empireHudRequested = true;
        return 1;
    }
    if (command == 0x04F6) {
        Operand enabled;
        if (!vm.environment || !readOperand(vm, enabled)) {
            error = "ENABLE_EMPIRE_STATS requires a live world and a boolean operand.";
            return -1;
        }
        vm.environment->empireStatsEnabled = enabled.bits != 0;
        return 1;
    }
    if (command == 0x0554) return ownershipCommand(vm, error);
    if (command == 0x04E5 || command == 0x0546 ||
        (command >= 0x050A && command <= 0x050D) ||
        (command >= 0x0550 && command <= 0x0553))
        return statisticsCommand(vm, command, error);
    return 0;
}

} // namespace reVCS
