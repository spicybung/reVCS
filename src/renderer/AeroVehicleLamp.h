// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>

struct CAeroVehicleVolumeLamp {
    std::array<float,3> position{},direction{},color{};
    float range=0,halfAngleTan=0,intensity=0;
};
