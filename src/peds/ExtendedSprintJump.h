// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cmath>

inline bool ExtendedSprintJumpEligible(bool vcs, bool extended, bool sprinting,
    float sprintBlend, float movementSpeed, float runSpeed) {
    return extended && sprinting && std::isfinite(sprintBlend) && sprintBlend >= .25f &&
        std::isfinite(movementSpeed) && std::isfinite(runSpeed) && runSpeed > 0 &&
        movementSpeed >= runSpeed * .8f;
}

inline float ExtendedSprintJumpImpulse(float nativeImpulse, bool eligible) {
    return eligible && std::isfinite(nativeImpulse) && nativeImpulse > 0 ? nativeImpulse * 1.2f : nativeImpulse;
}
