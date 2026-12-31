// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/modelinfo/Frontend.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

// # Keep each PS2 tab inside its own row and stop at the next tab.
inline void VcsFitPauseTabs(CFrontendPage& master) {
    for (auto& tab : master.elements) {
        if (tab.triggers.empty()) continue;
        float right = master.width;
        float bottom = master.height;
        for (const auto& next : master.elements) {
            if (next.triggers.empty()) continue;
            if (next.y == tab.y && next.x > tab.x) right = std::min(right, next.x);
            if (next.y > tab.y) bottom = std::min(bottom, next.y);
        }
        tab.width = std::max(0.f, std::min(tab.width, right - tab.x - 3.f));
        tab.height = std::max(0.f, std::min(tab.height, bottom - tab.y - 2.f));
    }
}

struct CVcsPauseFooterLayout {
    std::vector<float> offsets;
    float scale = 0.0f;
};

inline CVcsPauseFooterLayout VcsPauseFooterLayout(
    float availableWidth, const std::vector<float>& widths, float preferredSpacing) {
    CVcsPauseFooterLayout result;
    result.offsets.resize(widths.size());
    if (!std::isfinite(availableWidth) || availableWidth <= 0.0f || widths.empty()) return result;
    if (!std::isfinite(preferredSpacing) || preferredSpacing < 0.0f) preferredSpacing = 0.0f;
    float contentWidth = preferredSpacing * float(widths.size() - 1);
    for (const float width : widths) {
        if (!std::isfinite(width) || width < 0.0f) return result;
        contentWidth += width;
    }
    if (!std::isfinite(contentWidth) || contentWidth <= 0.0f) return result;
    result.scale = std::min(1.0f, availableWidth / contentWidth);
    float position = (availableWidth - contentWidth * result.scale) * 0.5f;
    for (std::size_t index = 0; index < widths.size(); ++index) {
        result.offsets[index] = position;
        position += (widths[index] + preferredSpacing) * result.scale;
    }
    return result;
}
