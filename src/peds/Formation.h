// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include "PedNavigation.h"

// # SLUS_215.90: 0x40F810 computes a new point each time the objective requests one. `randomValue` is the next 31-bit native random result.
inline std::array<float,3> VcsFormationTarget(int32_t formation,
    const std::array<float,3>& position, float headingDegrees, uint32_t randomValue) {
    static constexpr std::array<std::array<int,2>,9> offsets{{
        {0,0}, {0,-1}, {-1,-1}, {1,-1}, {-1,1},
        {1,1}, {-1,0}, {1,0}, {0,1}
    }};
    const auto offset=formation>=0&&formation<int32_t(offsets.size()) ?
        offsets[std::size_t(formation)] : offsets[0];
    const float randomFraction=float(randomValue)*(1.0f/2147483648.0f);
    const float distance=(1.0f+randomFraction*0.25f)*1.75f;
    const float localX=float(offset[0])*distance;
    const float localY=float(offset[1])*distance;
    const float angle=headingDegrees*0.01745329251994329577f;
    const float cosine=std::cos(angle),sine=std::sin(angle);
    return {position[0]+cosine*localX-sine*localY,
        position[1]+sine*localX+cosine*localY,position[2]};
}


struct CPatrolMember {
    uint64_t group = 0;
    uint8_t role = 0;
    uint32_t spacingRandom = 0;
    float blockedSeconds = 0;
    bool running = false;
    bool waiting = false;
    uint32_t seekNode = UINT32_MAX;
    void clear() { *this = {}; }
};

struct CPatrolStep {
    std::array<float,3> position{};
    float heading = 0;
    bool running = false;
    bool waiting = false;
};

inline CPatrolStep StepPatrolFollower(const std::array<float,3>& position,
    float heading, const std::array<float,3>& target, float walkSpeed, float runSpeed,
    float seconds, bool wasRunning = false, bool wasWaiting = false,
    float degreesPerSecond = 180.0f, bool leaderWalking = false) {
    CPatrolStep result{position, heading, false};
    if (!std::isfinite(seconds) || seconds <= 0 || !std::isfinite(heading) ||
        !std::isfinite(walkSpeed) || !std::isfinite(runSpeed) ||
        !std::isfinite(degreesPerSecond) || degreesPerSecond < 0) return result;
    for (size_t axis = 0; axis < 3; ++axis)
        if (!std::isfinite(position[axis]) || !std::isfinite(target[axis])) return result;
    const float dx = target[0] - position[0], dy = target[1] - position[1];
    const float distance = std::hypot(dx, dy);
    // # The target already includes the offset behind a moving leader. A second stop radius there leaves the followers behind and breaks their stride.
    const float stopDistance = leaderWalking ? 0.0f : 1.0f;
    result.waiting = distance <= stopDistance || (!leaderWalking && wasWaiting && distance <= 1.25f);
    if (result.waiting || std::fabs(target[2] - position[2]) > 1.0f) return result;
    result.running = wasRunning ? distance > 2.0f : distance > 3.0f;
    const float speed = std::max(0.0f, result.running ? runSpeed : walkSpeed);
    if (speed == 0.0f) {
        result.running = false;
        return result;
    }
    const auto next = VcsPedNavigation::step(position, heading, target,
        speed, degreesPerSecond, seconds, stopDistance);
    result.position = next.position;
    result.heading = next.heading;
    result.waiting = std::hypot(target[0] - result.position[0],
        target[1] - result.position[1]) <= stopDistance + .00001f;
    if (result.waiting || next.travelled == 0.0f) result.running = false;
    return result;
}
