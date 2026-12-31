// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Visibility.h"
#include <string_view>

class CViewerDetail {
public:
    CViewerDetail(const double* projection, const double* view, int width, int height)
        : viewport{double(width), double(height)} {
        for (size_t row = 0; row < rows.size(); ++row) {
            const size_t component = row == 2 ? 3 : row;
            for (size_t column = 0; column < 4; ++column)
                for (size_t inner = 0; inner < 4; ++inner)
                    rows[row][column] += projection[inner * 4 + component] * view[column * 4 + inner];
        }
    }

    bool visible(const CMeshBounds& bounds, std::string_view pass) const {
        if (!bounds.valid || viewport[0] <= 0 || viewport[1] <= 0) return true;
        // Keep the authored skyline, road network, terrain and light shells.
        if (pass != "NORMAL" && pass != "TRANSPARENT") return true;
        std::array<double, 3> center{}, radius{};
        for (size_t axis = 0; axis < 3; ++axis) {
            const double half = (bounds.maximum[axis] - bounds.minimum[axis]) * 0.5;
            if (!(half >= 0.0)) return true;
            for (size_t row = 0; row < rows.size(); ++row) {
                center[row] += rows[row][axis] * (bounds.minimum[axis] + half);
                radius[row] += std::abs(rows[row][axis]) * half;
            }
        }
        for (size_t row = 0; row < rows.size(); ++row) center[row] += rows[row][3];
        const double nearestW = center[2] - radius[2];
        if (!(nearestW > 1.0e-8) || !std::isfinite(nearestW)) return true;
        // # Bound the projected span including perspective variation across the box. Keep anything crossing the eye or large enough on either axis.
        for (size_t axis = 0; axis < 2; ++axis) {
            const double extent = radius[axis] + std::abs(center[axis] / center[2]) * radius[2];
            if (!(viewport[axis] * extent < 3.0 * nearestW)) return true;
        }
        return false;
    }

private:
    std::array<std::array<double, 4>, 3> rows{};
    std::array<double, 2> viewport;
};
