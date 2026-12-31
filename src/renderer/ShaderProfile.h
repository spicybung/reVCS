// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>

inline constexpr int Ps2ShaderProfile = 2;
inline constexpr int PspShaderProfile = 3;
inline constexpr int NeoShaderProfile = 4;
inline constexpr int AeroShaderProfile = 6;

inline constexpr std::array<int, 4> ShaderProfiles{{
    PspShaderProfile, Ps2ShaderProfile,
    NeoShaderProfile, AeroShaderProfile
}};
inline constexpr std::array<const char*, 4> ShaderNames{{"PSP", "PS2", "Neo", "Aero"}};

inline constexpr bool VcsSelectableShaderProfile(int profile) {
    for (int choice : ShaderProfiles)
        if (profile == choice)
            return true;
    return false;
}

inline constexpr bool StoriesPspShaderProfile(int profile) {
    return profile == PspShaderProfile;
}

inline constexpr int AeroQualityCount = 5;

inline constexpr bool Dx11AeroQualityAvailable(int quality) {
    return quality >= 0 && quality < AeroQualityCount;
}

inline constexpr float Dx11AeroSurfaceProfile(bool enabled, int quality) {
    return enabled && Dx11AeroQualityAvailable(quality) ? float(quality + 1) : 0.0f;
}
