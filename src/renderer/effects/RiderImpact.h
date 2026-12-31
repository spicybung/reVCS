// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/audio/RiderLanding.h"
#include "src/control/RunningScript.h"
#include "src/peds/Fall.h"
#include <algorithm>
#include <cmath>

namespace VcsRiderImpact {

// # Convert downward speed at support into an equivalent time in free fall. This excludes the ascent of a jump, time on a wall and horizontal travel.
inline float strength(float speed, float gravity) {
    if (!std::isfinite(speed) || !std::isfinite(gravity) || gravity <= 0 || speed >= 0) return 0;
    const float descent = -speed / gravity;
    if (descent < .62f) return 0;
    return .12f + .88f * std::clamp((descent - .62f) / .93f, 0.f, 1.f);
}

inline void burst(CGame& runtime, CVector feet, float power) {
    const int count = 12 + int(20 * power);
    for (int i = 0; i < count && runtime.particles.size() < 2048; ++i) {
        const float angle = i * (6.28318530718f / count);
        const float x = std::cos(angle), y = std::sin(angle);
        const bool spark = (i % 3) == 0;
        const float speed = 3.f + power * (spark ? 9.f : 5.f);
        auto& particle = runtime.particles.emplace_back();
        particle.kind = spark ? eParticleKind::Spark : eParticleKind::Flame;
        particle.position = {feet.x + .16f*x, feet.y + .16f*y, feet.z + .075f};
        particle.velocity = {x*speed, y*speed, spark ? 3.f + .5f*(i % 5) : .32f};
        particle.size = spark ? .035f : .13f + .20f * power;
        particle.remaining = particle.lifetime = spark ? .27f : .15f + .19f * power;
        particle.riderFire = true;
    }
}

inline float contact(CGame& runtime, const CWorld& world,
    CVector feet, float horizontal, float damageVelocity, float contactVelocity,
    uint8_t surface) {
    const float ordinary = VcsFallImpactDamage(horizontal, damageVelocity, surface);
    if (!runtime.riderVicActive() || runtime.health <= 0 || runtime.playerWater.active) return ordinary;
    const auto* env = runtime.missionEnvironment;
    if (env && (!env->playerVisible || env->cutscene.playing)) return ordinary;
    float level = 0;
    if (NativeWaterHeight(world, feet.x, feet.y, level) && level > feet.z + .02f) return ordinary;

    const float power = strength(contactVelocity, runtime.gravity);
    if (power > 0) {
        runtime.riderLandingOrigin = feet;
        runtime.riderLandingStrength = power;
        RiderLandingSound(runtime, feet, power);
        burst(runtime, feet, power);
    }
    // # Cushion the vertical impact only. A high-speed horizontal crash still hurts.
    const float lateral = VcsFallImpactDamage(horizontal, 0, surface);
    const float cushioned = VcsFallImpactDamage(horizontal, damageVelocity * .46f, surface);
    return std::min(ordinary, std::min(cushioned, lateral + 35.f));
}

}
