// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/RunningScript.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace VcsWardrobe {

inline constexpr std::array<const char*,14> models = {
    "PLR", "PLR2", "PLR3", "PLR4", "PLR5", "PLR6", "PLR7",
    "PLR8", "PLR9", "PLR10", "PLR11", "PLR12", "PLR13", "PLR14"
};

inline int32_t shirtHandle(const std::vector<int32_t>& globals, bool psp) {
    // SAFEHOU publishes the active CLOTHESP pickup handle in this MAIN global.
    const size_t index = psp ? 3921u : 3377u;
    return index < globals.size() ? globals[index] : -1;
}

inline bool safehouseThread(const std::string& name) {
    return name == "SAFEHOU" || name == "safehou";
}

inline bool armyFatigues(std::string_view model) {
    return model.size() == 3 && (model[0] == 'P' || model[0] == 'p') &&
        (model[1] == 'L' || model[1] == 'l') && (model[2] == 'R' || model[2] == 'r');
}

inline bool readPspSavedSelection(const std::map<size_t,int32_t>& globals, int& slot) {
    // MAIN's chooser stores the confirmed slot in g372. g344..357 are the unlock flags
    // for its fourteen entries (zero means available). A discharge locks the first entry.
    const auto selected = globals.find(372);
    if (selected == globals.end() || selected->second < 0 ||
        size_t(selected->second) >= models.size()) return false;
    slot = selected->second;
    if (slot == 0) {
        const auto army = globals.find(344);
        const auto casuals = globals.find(345);
        if (army != globals.end() && casuals != globals.end() &&
            army->second == 1 && casuals->second == 0) slot = 1;
    }
    return true;
}

template<class State>
inline void repairDischargedCheckpoint(State& state, bool psp, bool extended) {
    auto& world = state.environment;
    if (!extended || !world.passedMissions.count("JER_A03") ||
        world.cutscene.playing || !world.undressedCharacters.empty()) return;
    const int flag = world.declaredMissionFlag;
    const bool onMission = flag >= 0 && size_t(flag) < state.mission.globals.size() &&
        state.mission.globals[size_t(flag)] != 0;
    const bool liveMission = state.mission.isMissionThread &&
        (state.mission.state == eMissionState::Running || state.mission.state == eMissionState::Waiting);
    if (onMission || liveMission) return;
    state.armyFatigues = false;
    const size_t selected = psp ? 372u : 262u;
    const size_t locks = psp ? 344u : 234u;
    const auto& globals = state.program.persistentSaveGlobals();
    const bool hasWardrobe = selected < globals.size() && globals[locks] == 1 && globals[locks + 1] == 0;
    int slot = 1;
    if (hasWardrobe && globals[selected] > 0 && size_t(globals[selected]) < models.size() &&
        globals[locks + size_t(globals[selected])] == 0)
        slot = globals[selected];
    if (armyFatigues(world.storedPlayerOutfit)) world.storedPlayerOutfit = models[size_t(slot)];
    if (!armyFatigues(world.playerOutfit)) return;
    world.playerOutfit = models[size_t(slot)];
    world.characterSkins[0] = world.playerOutfit;
    if (world.storedPlayerOutfit.empty()) world.storedPlayerOutfit = world.playerOutfit;
    if (hasWardrobe && globals[selected] == 0)
        state.program.seedPersistentGlobals({{selected,slot}},state.mission);
}

}
