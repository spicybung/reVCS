// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/weapons/WeaponTypes.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

struct CHalloweenFlyEmitter {
    uint32_t randomState = 0x981dbb29u;
    float pending = 0.0f;
    bool active = false;
};

inline float HalloweenFlyRandom(CHalloweenFlyEmitter& emitter) {
    emitter.randomState = emitter.randomState * 1664525u + 1013904223u;
    return float(emitter.randomState >> 8) * (1.0f / 16777216.0f);
}

inline void UpdateHalloweenFlies(CHalloweenFlyEmitter& emitter,
    std::vector<CParticle>& particles, const CVector& player,
    float seconds, bool enabled) {
    if (!enabled || !std::isfinite(player.x) || !std::isfinite(player.y) ||
        !std::isfinite(player.z)) {
        emitter.pending = 0.0f;
        if (emitter.active) {
            particles.erase(std::remove_if(particles.begin(), particles.end(),
                [](const auto& particle) { return particle.kind == eParticleKind::Fly; }),
                particles.end());
            emitter.active = false;
        }
        return;
    }
    emitter.active = true;
    if (!std::isfinite(seconds) || seconds <= 0.0f) return;
    emitter.pending += std::min(seconds, 0.1f) * 12.0f;
    const unsigned wanted = static_cast<unsigned>(emitter.pending);
    emitter.pending -= float(wanted);
    size_t active = 0;
    for (auto& particle : particles) {
        if (particle.kind != eParticleKind::Fly) continue;
        if (std::hypot(particle.position.x - player.x, particle.position.y - player.y) > 30.0f)
            particle.remaining = 0.0f;
        else if (particle.remaining > 0.0f)
            ++active;
    }
    for (unsigned index = 0; index < wanted && active < 48 && particles.size() < 2048; ++index, ++active) {
        const float angle = HalloweenFlyRandom(emitter) * 6.28318530718f;
        const float radius = 1.5f + HalloweenFlyRandom(emitter) * 8.5f;
        CParticle particle;
        particle.kind = eParticleKind::Fly;
        particle.position = {player.x + std::cos(angle) * radius,
            player.y + std::sin(angle) * radius,
            player.z + 0.4f + HalloweenFlyRandom(emitter) * 2.1f};
        particle.velocity = {HalloweenFlyRandom(emitter) - 0.5f,
            HalloweenFlyRandom(emitter) - 0.5f,
            (HalloweenFlyRandom(emitter) - 0.5f) * 0.2f};
        particle.remaining = particle.lifetime = 3.0f + HalloweenFlyRandom(emitter) * 2.0f;
        particle.size = 0.025f + HalloweenFlyRandom(emitter) * 0.02f;
        particle.nativeFrame = uint8_t(HalloweenFlyRandom(emitter) * 256.0f);
        particle.coopSent = true;
        particles.push_back(particle);
    }
}

inline void AdvanceHalloweenFly(CParticle& particle,
    const CVector& wind, float seconds) {
    if (!std::isfinite(seconds) || seconds <= 0.0f) return;
    const float age = particle.lifetime - particle.remaining;
    const float phase = float(particle.nativeFrame) * (6.28318530718f / 256.0f);
    particle.position.x += (particle.velocity.x + wind.x * 0.06f +
        std::sin(age * 9.0f + phase) * 0.35f) * seconds;
    particle.position.y += (particle.velocity.y + wind.y * 0.06f +
        std::cos(age * 11.0f + phase) * 0.35f) * seconds;
    particle.position.z += (particle.velocity.z + std::sin(age * 7.0f + phase) * 0.18f) * seconds;
}
