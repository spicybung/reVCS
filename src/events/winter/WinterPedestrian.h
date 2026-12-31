// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/weapons/BulletImpact.h"
#include "src/modelinfo/PedStats.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

inline bool WinterElderly(const CPedStats& stats) {
    return stats.valid && (stats.pedType == 4 || stats.pedType == 5) &&
        (stats.name == "STAT_OLD_GUY" || stats.name == "STAT_OLD_GIRL" ||
         stats.name == "STAT_OLDSHOPPER");
}

inline float WinterRandom(uint32_t& state) {
    if (!state) state = 0x534E4F57u;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return (float(state >> 9) + .5f) / 8388608.0f;
}

inline float WinterSlipInterval(uint32_t& random, float minimum) {
    constexpr float meanExtraWalkingSeconds = 35.0f;
    return minimum - meanExtraWalkingSeconds * std::log(WinterRandom(random));
}

inline bool WinterSlipDue(float& wait, uint32_t& random,
    bool christmas, bool walking, float seconds) {
    if (!christmas) { wait = -1.0f; return false; }
    if (!walking || !std::isfinite(seconds) || seconds <= 0.0f) return false;
    if (!std::isfinite(wait) || wait < 0.0f)
        wait = WinterSlipInterval(random, 5.0f);
    wait = std::max(0.0f, wait - seconds);
    if (wait > 0.0f) return false;
    wait = WinterSlipInterval(random, 25.0f);
    return true;
}

template<class Duration, class Flags>
bool BeginWinterSlip(CBulletReaction& reaction, bool vcs,
    bool faceDown, float elapsed, uint32_t now, Duration duration, Flags flags) {
    if (reaction.knockdown || reaction.active(elapsed) || !std::isfinite(elapsed)) return false;
    CVcsPedFallState fall;
    // Both retail groups use KO_skid_front / KO_skid_back with matching get-up clips.
    fall.fallAnimation = (28) + (faceDown ? 2 : 0);
    uint16_t fallFlags = 0, getUpFlags = 0;
    if (!flags(fall.fallAnimation, fallFlags) || (fallFlags & 2u)) return false;
    fall.getUpAnimation = VcsPedGetUpAnimation(fallFlags);
    if (!flags(fall.getUpAnimation, getUpFlags) || (getUpFlags & 2u)) return false;
    fall.fallDuration = duration(fall.fallAnimation);
    fall.getUpDuration = duration(fall.getUpAnimation);
    if (!std::isfinite(fall.fallDuration) || fall.fallDuration <= 0.0f ||
        !std::isfinite(fall.getUpDuration) || fall.getUpDuration <= 0.0f) return false;
    fall.getUpAfter = VcsPedGetUpDeadline(now, fall.fallDuration, 0, 0, 1200);
    fall.grounded = true;
    reaction = {};
    reaction.fall = fall;
    reaction.knockdown = true;
    reaction.winterSlip = true;
    reaction.animation = fall.fallAnimation;
    reaction.startedAt = elapsed;
    reaction.duration = fall.fallDuration;
    return true;
}
