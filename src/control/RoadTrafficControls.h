// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace RoadTraffic {

struct FollowingVehicle {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
    float speed = 0.0f;
    float lateralSpeed = 0.0f;
    float halfLength = 0.0f;
    float halfWidth = 0.0f;
    bool water = false;
    bool craneCarried = false;
    bool convoy = false;
    bool collisionEnabled = true;
};

struct FollowingLimit {
    bool ahead = false;
    float speed = std::numeric_limits<float>::infinity();
};

inline FollowingLimit followingLimit(const FollowingVehicle& follower,
    const FollowingVehicle& lead, float brakingDistance, float braking) {
    if (!follower.collisionEnabled || !lead.collisionEnabled || lead.craneCarried ||
        follower.craneCarried || follower.water != lead.water) return {};
    const float forwardX = std::cos(follower.yaw);
    const float forwardY = std::sin(follower.yaw);
    const float dx = lead.x - follower.x;
    const float dy = lead.y - follower.y;
    const float longitudinal = dx * forwardX + dy * forwardY;
    const float lateral = std::fabs(-dx * forwardY + dy * forwardX);
    const float relativeYaw = lead.yaw - follower.yaw;
    const float parallel = std::cos(relativeYaw);
    const float across = std::sin(relativeYaw);
    const float leadLength = std::fabs(parallel) * lead.halfLength +
        std::fabs(across) * lead.halfWidth;
    const float leadWidth = std::fabs(across) * lead.halfLength +
        std::fabs(parallel) * lead.halfWidth;
    const float clearance = std::max(0.0f, longitudinal - follower.halfLength - leadLength);
    if (std::fabs(lead.z - follower.z) >= 2.5f || longitudinal <= 0.0f ||
        lateral >= follower.halfWidth + leadWidth || clearance >= 1.5f + brakingDistance)
        return {};

    const float leadVelocity = std::max(0.0f,
        lead.speed * parallel - lead.lateralSpeed * across);
    const float gap = 1.0f + std::max(0.0f, follower.speed) * 0.22f;
    // # The leader can brake too. Compare stopping distances in the lane direction.
    const float available = std::max(0.0f, clearance - gap);
    const float safeSpeed = std::sqrt(leadVelocity * leadVelocity +
        2.0f * std::max(0.5f, braking) * available);
    return {true, safeSpeed};
}

inline float stoppedTime(float previous, float forward, float lateral, float seconds) {
    if (!(std::hypot(forward, lateral) < .2f)) return 0;
    if (!std::isfinite(previous) || previous < 0) previous = 0;
    return std::isfinite(seconds) && seconds > 0 ? previous + seconds : previous;
}

inline bool driverCanStepOut(float forward, float lateral, float vertical, bool grounded) {
    return grounded && std::hypot(forward, lateral, vertical) <= 1.0f;
}

struct Pedals {
    float accelerator = 0.0f;
    float brake = 0.0f;
};

// # CarCtrl calculates the road-following pedal requests in native AI speed units.
inline Pedals roadPedals(float desired, float current) {
    const float difference = desired - current;
    if (desired < 0.05f && difference < 0.03f)
        return {0.0f, 1.0f};
    if (difference <= 0.0f)
        return {0.0f, std::min(0.5f, -difference * 0.05f)};
    const float gain = current < 2.0f ? 0.25f : 0.125f;
    return {std::min(1.0f, difference * gain), 0.0f};
}


}
