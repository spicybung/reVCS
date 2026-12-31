// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/modelinfo/VehicleModelInfo.h"
#include <array>
#include <cstdint>

namespace VcsVehiclePaint {

// # The native chooser emits a literal RGBA, outside both indexed paint tables.
inline constexpr std::array<uint8_t,3> defaultDarkColor{5,5,5};

template<class Vehicle, class MatchesPlayer>
inline void choose(CVehicleDefinition& model, Vehicle& target, MatchesPlayer matchesPlayer) {
    target.scriptColorSet = -1;
    if (model.colors.empty()) {
        target.colorSet = 100;
        target.primaryColor = target.secondaryColor = -1;
        return;
    }
    // # PSP 0x29DE08. The cursor belongs to the model and advances once before selection.
    const auto advance = [&] {
        model.paintCursor = uint8_t((uint32_t(model.paintCursor) + 1) % model.colors.size());
        target.colorSet = model.paintCursor;
        const auto& paint = model.colors[model.paintCursor];
        target.primaryColor = paint[0];
        target.secondaryColor = paint[1];
    };
    advance();
    if (model.colors.size() >= 2 && matchesPlayer(target)) advance();
}

template<class Vehicle>
inline bool respray(CVehicleDefinition& model, Vehicle& target) {
    const int32_t previous = target.colorSet;
    for (unsigned retry = 0; retry <= 10; ++retry) {
        // # At 0x2FBE10 both outputs alias the occupied car's paint fields. The RGB comparisons at 0x29DEDC therefore read the pair just written.
        choose(model, target, [](const auto&) { return true; });
        if (target.colorSet != previous) return retry < 10;
    }
    return false;
}

} // namespace VcsVehiclePaint
