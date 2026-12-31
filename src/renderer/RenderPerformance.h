// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <chrono>
#include <cstddef>

struct CRenderPerformance {
    enum Stage : size_t {
        Prepare, Selection, Lights, Reflections, ShadowMap, World, Water,
        Actors, ProjectedShadows, CoronasMarkers, Hud, Particles, PostEffects,
        ScreenEffects, Count
    };
    inline static constexpr std::array<const char*, Count> names{{
        "prepare", "selection", "lights", "reflections", "shadow_map", "world",
        "water", "actors", "projected_shadows", "coronas_markers", "hud",
        "particles", "post_effects", "screen_effects"
    }};
    inline static constexpr std::array<const char*, Count> displayNames{{
        "Prepare", "Visibility selection", "Lights", "Reflections", "Shadow map", "World",
        "Water", "Actors", "Projected shadows", "Coronas and markers", "HUD", "Particles",
        "Post effects", "Screen effects"
    }};
    bool enabled = false;
    std::array<double, Count> milliseconds{};
    size_t placements = 0;
    size_t actors = 0;
};

class CRenderPerformanceFrame {
public:
    explicit CRenderPerformanceFrame(CRenderPerformance& output)
        : report(output), enabled(output.enabled) {
        if (enabled) {
            report.milliseconds.fill(0);
            report.placements = report.actors = 0;
            previous = Clock::now();
        }
    }
    ~CRenderPerformanceFrame() { next(stage); }
    void next(CRenderPerformance::Stage nextStage) {
        if (!enabled) return;
        const auto now = Clock::now();
        report.milliseconds[stage] +=
            std::chrono::duration<double, std::milli>(now - previous).count();
        previous = now;
        stage = nextStage;
    }

private:
    using Clock = std::chrono::steady_clock;
    CRenderPerformance& report;
    bool enabled;
    CRenderPerformance::Stage stage = CRenderPerformance::Prepare;
    Clock::time_point previous{};
};
