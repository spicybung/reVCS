// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>

inline float VcsHelicopterEntryHeight(float proposedHeight, float doorHeight,
    bool vcsHelicopter, bool grounded) {
    if (!vcsHelicopter || !grounded) return proposedHeight;
    return std::max(proposedHeight, doorHeight);
}
