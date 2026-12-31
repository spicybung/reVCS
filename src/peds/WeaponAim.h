// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>

// # Longitudinal barrel edges in the retail VCS PSP weapon MDLs, in the right-hand attachment frame. Grip orientation is independent of arm IK.
inline std::array<float,3> VcsPspBarrelDirection(int weapon) {
    if(weapon==19||weapon==20||(weapon>=24&&weapon<=27)||weapon==32||weapon==35)
        return {1,.05701f,.17511f};
    if((weapon>=21&&weapon<=23)||(weapon>=28&&weapon<=31)||weapon==34||weapon==37)
        return {1,-.12084f,.17914f};
    if(weapon==33)return {1,.06887f,.17161f};
    return {};
}
