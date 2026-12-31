// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>
#include <cstdint>

namespace reVCS {
inline constexpr std::array<const char*, 25> skinBones = {
    "root",
    "pelvis",
    "spine",
    "spine1",
    "neck",
    "head",
    "jaw",
    "bip01_l_clavicle",
    "l_upperarm",
    "l_forearm",
    "l_hand",
    "l_finger",
    "bip01_r_clavicle",
    "r_upperarm",
    "r_forearm",
    "r_hand",
    "r_finger",
    "l_thigh",
    "l_calf",
    "l_foot",
    "l_toe0",
    "r_thigh",
    "r_calf",
    "r_foot",
    "r_toe0",
};
inline constexpr const char* skinBoneName(std::uint32_t index) {
    return index < skinBones.size() ? skinBones[index] : nullptr;
}
}
