// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

constexpr int32_t VcsPedFootDustParticle = 51;
constexpr int32_t VcsWheelDirtParticle = 3;
constexpr int32_t VcsTreeLeavesParticle = 60;

inline int32_t RetailFootfallParticle(bool vcs, uint8_t surface,
    bool grounded, float movementSpeed) {
    if (!grounded || surface != 2 || movementSpeed <= 0.5f)
        return -1;
    return VcsPedFootDustParticle;
}

inline int32_t RetailGrassTyreParticle(bool vcs) {
    return VcsWheelDirtParticle;
}
