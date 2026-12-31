// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>

struct CAeroMaterialLights {
    static constexpr unsigned Maximum=8;
    unsigned count=0;
    std::array<std::array<float,4>,Maximum> positionsAndRadii{},colorsAndCutoffs{},directionsAndWet{};
};
