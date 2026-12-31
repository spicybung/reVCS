// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "PauseMapGame.h"

struct CPauseMap {
    // # The pause map has its own centre and scale. The radar tiles cover a larger area.
    static constexpr float West = -425.61f;
    static constexpr float South = -116.60f;
    static constexpr float Radius = 1000.0f / .56f;
    static constexpr float MinZoom = 100.0f / 110.0f;
    static constexpr float MaxZoom = 580.0f / 110.0f;

    float centreX, centreY, width, height, direction;

    CPauseMap(float zoom, float panX, float panY, bool inverted, bool wide) {
        centreX = West + panX;
        centreY = South + panY;
        height = 110.0f * std::clamp(zoom, MinZoom, MaxZoom);
        width = wide ? height : height * (4.0f / 3.0f);
        direction = inverted ? -1.0f : 1.0f;
    }

    std::array<float, 2> screen(float x, float y) const {
        return {240.0f + (x - centreX) * direction * width / Radius,
                115.0f - (y - centreY) * height / Radius};
    }

    std::array<float, 2> world(float x, float y) const {
        return {centreX + (x - 240.0f) * direction * Radius / width,
                centreY - (y - 115.0f) * Radius / height};
    }

    std::array<float, 2> cursor(const CPauseMapWaypoint& target) const {
        return world(240.0f + target.cursorX * 240.0f, 112.0f + target.cursorY * 112.0f);
    }

    void target(CPauseMapWaypoint& waypoint) const {
        const auto point = cursor(waypoint);
        if (std::abs(point[0] - West) > Radius || std::abs(point[1] - South) > Radius) return;
        const float distance = std::hypot(waypoint.x - point[0], waypoint.y - point[1]);
        if (waypoint.active && distance * height / Radius <= 8.0f) {
            waypoint.active = false;
            return;
        }
        waypoint.x = point[0];
        waypoint.y = point[1];
        waypoint.active = true;
    }

    // # Arrow 00 points up, then each one turns 45 degrees clockwise.
    static int arrow(float heading, bool inverted) {
        if (!std::isfinite(heading)) return 0;
        const float angle = (90.0f - std::fmod(heading, 360.0f)) * (inverted ? -1.0f : 1.0f);
        return (int(std::floor(angle / 45.0f + .5f)) + 16) % 8;
    }

    static bool flash(uint64_t milliseconds) {
        return milliseconds % 700 < 351;
    }
};
