// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

enum class eWeaponIconColor : uint8_t { Original, Gray, Blue, Orange, White };

struct CWeaponIconPalette {
    const char* label;
    const char* key;
    std::array<uint8_t, 3> rgb;
};

// # Palette reference: Santiago (santiago046), PPSSPP - GTA Stories Weapon Icons Pack.
inline constexpr std::array<CWeaponIconPalette, 5> WeaponIconPalettes{{
    {"Original", "original", {255, 255, 255}},
    {"Gray", "gray", {177, 177, 177}},
    {"Beta blue", "blue", {93, 134, 178}},
    {"Orange", "orange", {217, 125, 18}},
    {"White", "white", {255, 255, 255}},
}};

inline constexpr size_t WeaponIconColorIndex(eWeaponIconColor color) {
    const auto index = static_cast<size_t>(color);
    return index < WeaponIconPalettes.size() ? index : 0;
}

inline constexpr eWeaponIconColor WeaponIconColorFromKey(std::string_view key) {
    for (size_t i = 0; i < WeaponIconPalettes.size(); ++i)
        if (key == WeaponIconPalettes[i].key) return static_cast<eWeaponIconColor>(i);
    return eWeaponIconColor::Original;
}

inline constexpr eWeaponIconColor EffectiveWeaponIconColor(
    eWeaponIconColor preference, bool vcs, bool betaFeatures) {
    return preference;
}

inline bool WeaponIconNeutral(const uint8_t* pixel) {
    const auto bounds = std::minmax({pixel[0], pixel[1], pixel[2]});
    return bounds.second - bounds.first <= 8;
}

inline unsigned WeaponIconValue(const uint8_t* pixel) {
    return (unsigned(pixel[0]) + unsigned(pixel[1]) + unsigned(pixel[2]) + 1u) / 3u;
}

inline unsigned WeaponIconInk(const std::vector<uint8_t>& rgba) {
    std::array<size_t, 256> levels{};
    size_t count = 0;
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        const auto* pixel = rgba.data() + i;
        if (pixel[3] < 96 || !WeaponIconNeutral(pixel)) continue;
        const auto value = WeaponIconValue(pixel);
        if (value < 48) continue;
        ++levels[value];
        ++count;
    }
    if (!count) return 177;
    const auto rank = count - count / 10;
    size_t seen = 0;
    for (unsigned value = 48; value < levels.size(); ++value)
        if ((seen += levels[value]) >= rank) return value;
    return 255;
}

inline void ColorWeaponIcon(std::vector<uint8_t>& rgba,
    eWeaponIconColor color, unsigned ink) {
    const auto index = WeaponIconColorIndex(color);
    if (!index) return;
    const auto& rgb = WeaponIconPalettes[index].rgb;
    constexpr unsigned outline = 16;
    ink = std::clamp(ink, 48u, 255u);
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        auto* pixel = rgba.data() + i;
        if (!WeaponIconNeutral(pixel)) continue;
        const unsigned value = WeaponIconValue(pixel);
        if (value <= outline) continue;
        for (size_t channel = 0; channel < rgb.size(); ++channel) {
            const unsigned target = rgb[channel];
            const unsigned level = value <= ink
                ? outline + ((value - outline) * (target - outline) + (ink - outline) / 2u) / (ink - outline)
                : target + ((value - ink) * (255u - target) + (255u - ink) / 2u) / (255u - ink);
            pixel[channel] = static_cast<uint8_t>(level);
        }
    }
}
