// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Camera.h"
#include "src/core/Sky.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

struct CIvRainPreset {
    float fallSpeed;
    float blur;
    float alpha;
    float minLife;
    float maxLife;
    unsigned maxDrops;
};

inline CIvRainPreset IvRainPreset(bool storm) {
    return storm ? CIvRainPreset{40.0f, .09f, .08f, .05f, .6f, 480} :
        CIvRainPreset{25.0f, .08f, .06f, .3f, .6f, 360};
}

inline float IvRainRandom(uint32_t n) {
    n ^= n >> 16; n *= 0x7feb352du; n ^= n >> 15; n *= 0x846ca68bu; n ^= n >> 16;
    return float(n & 0x00ffffffu) / 16777216.0f;
}

inline bool IvRainAllowed(bool active, unsigned visibleArea, unsigned sceneArea,
    bool underwater, bool snow, float intensity, float roofFraction) {
    return active && visibleArea == 0 && sceneArea == 0 && !underwater && !snow &&
        std::isfinite(intensity) && intensity > 0.0f && std::isfinite(roofFraction) && roofFraction >= 1.0f;
}

template<class Emit>
inline unsigned ForEachIvRainDrop(const CVector& eye,
    float forwardX, float forwardY, const CSkyState& sky, uint32_t milliseconds,
    bool storm, Emit emit) {
    if (!std::isfinite(eye.x) || !std::isfinite(eye.y) || !std::isfinite(eye.z) ||
        !std::isfinite(sky.rainIntensity) || sky.rainIntensity <= 0.0f) return 0;
    const float forwardLength = std::hypot(forwardX, forwardY);
    if (!std::isfinite(forwardLength) || forwardLength < .0001f) { forwardX = 0; forwardY = 1; }
    else { forwardX /= forwardLength; forwardY /= forwardLength; }
    const auto preset = IvRainPreset(storm);
    const float intensity = std::clamp(sky.rainIntensity, 0.0f, 1.0f);
    const unsigned count = unsigned(float(preset.maxDrops) * intensity);
    const float windX = std::isfinite(sky.windX) ? std::clamp(sky.windX, -8.0f, 8.0f) : 0.0f;
    const float windY = std::isfinite(sky.windY) ? std::clamp(sky.windY, -8.0f, 8.0f) : 0.0f;
    const float time = float(milliseconds % 600000u) * .001f;
    for (unsigned i = 0; i < count; ++i) {
        const uint32_t seed = i * 11u + 1u;
        const float sideways = (IvRainRandom(seed) * 2.0f - 1.0f) * 28.0f;
        const float forward = IvRainRandom(seed + 1u) * 56.0f;
        const float height = IvRainRandom(seed + 2u) * 20.0f;
        const float life = preset.minLife + (preset.maxLife - preset.minLife) * IvRainRandom(seed + 3u);
        const float age = std::fmod(time + IvRainRandom(seed + 4u) * life, life);
        const float speed = preset.fallSpeed + (IvRainRandom(seed + 5u) * 4.0f - 2.0f);
        const CVector tip{eye.x + forwardX * forward - forwardY * sideways + windX * age,
            eye.y + forwardY * forward + forwardX * sideways + windY * age,
            eye.z + height - speed * age};
        const CVector tail{tip.x - windX * preset.blur,
            tip.y - windY * preset.blur, tip.z + speed * preset.blur};
        emit(tip, tail, preset.alpha * intensity);
    }
    return count;
}

inline void VcsDrawIvRain(const CWorld& world, const CVector& eye,
    unsigned visibleArea, unsigned sceneArea, bool underwater, bool snow,
    const CSkyState& sky, uint32_t milliseconds, bool storm, float forwardX, float forwardY) {
    if (!IvRainAllowed(true, visibleArea, sceneArea, underwater, snow, sky.rainIntensity, 1.0f)) return;
    const CVector above{eye.x, eye.y, eye.z + 1000.0f};
    const float roof = TraceNativeSegment(world, eye, above);
    if (!IvRainAllowed(true, visibleArea, sceneArea, underwater, snow, sky.rainIntensity, roof)) return;
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT |
        GL_LINE_BIT | GL_TEXTURE_BIT | GL_LIGHTING_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_FOG);
    glShadeModel(GL_SMOOTH);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(1.0f);
    glBegin(GL_LINES);
    ForEachIvRainDrop(eye, forwardX, forwardY, sky, milliseconds, storm,
        [](const CVector& tip, const CVector& tail, float alpha) {
            glColor4f(.82f, .87f, .94f, alpha);
            glVertex3f(tip.x, tip.y, tip.z);
            glColor4f(.82f, .87f, .94f, alpha * .25f);
            glVertex3f(tail.x, tail.y, tail.z);
        });
    glEnd();
    glPopAttrib();
}
