// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cmath>
#include <cstddef>

struct CVcsFireSelectionEntry {
    bool active = false;
    bool reserved = false;
    bool attached = false;
    float x = 0;
    float y = 0;
};

struct CVcsFireSelectionResult {
    int index = -1;
    float distance = 999999.0f;
};

inline CVcsFireSelectionResult SelectVcsFire(
    const std::array<CVcsFireSelectionEntry, 40>& fires,
    float x, float y, bool requireAttached = false) {
    CVcsFireSelectionResult result;
    for (std::size_t index = 0; index < fires.size(); ++index) {
        const auto& fire = fires[index];
        if (!fire.active || fire.reserved || (requireAttached && !fire.attached)) continue;
        const float dx = fire.x - x;
        const float dy = fire.y - y;
        const float distance = std::sqrt(dx * dx + dy * dy);
        if (distance < result.distance) {
            result.distance = distance;
            result.index = int(index);
        }
    }
    return result;
}
