// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace VcsPoliceDispatch {

// # CWanted::NumOfHelisRequired and VCS SLUS_215.90 0x3AAE58.
inline unsigned helicopters(int wanted, bool ignored, bool exterior) {
    return exterior && !ignored && wanted >= 3 && wanted <= 6 ? 1u : 0u;
}

inline uint32_t helicopterModel(bool vcs) {
    return 261u;
}

inline bool timePassed(uint32_t now, uint32_t deadline) {
    const uint32_t elapsed = now - deadline;
    return elapsed != 0 && elapsed < 0x80000000u;
}

inline bool mayPursue(int wanted, bool ignored, bool controlled, bool arrested, bool wasted,
    float health, int area) {
    return wanted > 0 && wanted <= 6 && !ignored && controlled && !arrested &&
        !wasted && health > 0 && area == 0;
}

// # CCarCtrl::GenerateOneRandomCar and VCS SLUS_215.90 0x430460.
inline bool roadUnitDue(bool vcs, int wanted, uint32_t now, uint32_t lastDispatch,
    unsigned pursuing, unsigned officerLimit, uint32_t random) {
    if (wanted < 2 || wanted > 6 || pursuing >= officerLimit) return false;
    return wanted > 2 || (random & 0xffffu) % 31u >= 16u;
}


inline float crimeSensitivity(float multiplier, bool frenzy) {
    if (!std::isfinite(multiplier) || multiplier < 0) return 0;
    return frenzy ? multiplier * .3f : multiplier;
}

inline float turnBody(float current, float target, float seconds, bool vcs, bool aiming) {
    if (!std::isfinite(current) || !std::isfinite(target) || !std::isfinite(seconds) || seconds <= 0)
        return current;
    const float difference = std::remainder(target - current, 360.0f);
    if (std::fabs(difference) <= .05f * 57.295779513f) return current;
    const float amount = aiming ? 1.f : 1.f - std::pow(.8f, seconds * 50.f);
    return std::remainder(current + difference * amount, 360.f);
}

}
