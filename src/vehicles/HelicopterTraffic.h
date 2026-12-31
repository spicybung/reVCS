// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Camera.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace VcsHelicopterTraffic {

constexpr float radians = .01745329251994329577f;
constexpr float flyoverSpeed = 50.f * (2.f / 3.f);
constexpr float policeCruise = 70.f * (50.f / 60.f);
constexpr uint32_t ambientInterval = 350000;

// # SLUS 215.90 3F8CE0. The camera controls the exclusion, not the player.
inline bool excluded(const std::array<float,3>& eye) {
    const auto [x,y,z] = eye;
    return !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
        std::hypot(x+1073.f,y+675.f,z-50.f) < 200.f ||
        (x > -2743 && x < -2626 && y > 1300 && y < 2200) ||
        (x > -1668 && x < -1122 && y > 541 && y < 1118);
}

struct Flyover {
    CVector origin;
    float heading = 0;
    float clearance = 0;
};

template<class Random, class Clear>
bool plan(const CVector& player, const std::array<float,3>& eye,
    const std::array<float,3>& target, Random random, Clear clear, Flyover& flight) {
    const float x = target[0]-eye[0], y = target[1]-eye[1], z = target[2]-eye[2];
    const float length = std::hypot(x,y,z);
    if (!std::isfinite(length) || length < .001f || !std::isfinite(player.x) ||
        !std::isfinite(player.y) || !std::isfinite(player.z)) return false;
    for (int attempt = 0; attempt < 50; ++attempt) {
        const float angle = float((random() & 65535u) % 360u) * radians;
        const float height = 25.f + float(random() & 15u) + 10.f * attempt;
        const float offset = (20.f + float(random() & 31u)) / length;
        const CVector origin{player.x + 140.f * std::cos(angle),
            player.y + 140.f * std::sin(angle), player.z + height};
        const float dx = player.x + x * offset - origin.x;
        const float dy = player.y + y * offset - origin.y;
        const CVector end{origin.x + dx*2,origin.y + dy*2,origin.z};
        if (!clear(origin,end)) continue;
        float yaw = std::atan2(dy,dx) / radians;
        if (yaw < 0) yaw += 360;
        flight = {origin,yaw,height+20};
        return true;
    }
    return false;
}

inline bool probeDue(uint32_t now, uint32_t elapsed, unsigned seed) {
    return elapsed >= 500 || (now + (seed & 255u)) % 500 < elapsed;
}

struct Probe {
    float floor;
    float side;
    bool blocked;
};

template<class Trace>
Probe probe(const CVector& p, float yaw, float speed, float climb,
    float floor, float clearance, Trace trace) {
    const float x = std::cos(yaw*radians), y = std::sin(yaw*radians);
    const CVector projected{p.x+x*speed,p.y+y*speed,p.z+climb};
    constexpr float drop = 60.f * .7071067811865475f;
    const float ground = trace(projected,CVector{projected.x+x*drop,
        projected.y+y*drop,projected.z-drop});
    if (ground >= 0 && ground < 1) floor = std::max(floor,projected.z-drop*ground+clearance);
    const float distance = 30 + 2*std::abs(speed);
    const auto corridor = [&](float offset) {
        CVector start{projected.x-y*offset,projected.y+x*offset,projected.z};
        return trace(start,CVector{start.x+x*distance,start.y+y*distance,start.z});
    };
    if (corridor(0) >= 1) return {floor,0,false};
    const float left = corridor(10), right = corridor(-10);
    return {floor, left > right ? .5f : left < right ? -.5f : 0.f, true};
}

inline float alignment(float yawError) {
    return std::max(0.f,1.f-2.1220658f*std::abs(yawError*radians));
}

inline float thrust(float z, float climb, float target, unsigned random) {
    const float error = target - (z + 2.f*climb);
    const float variation = (float(random & 15u)-7.f)*.002f;
    return std::clamp(error*(error > 0 ? .2f : .5f) + variation, -.3f, 1.f);
}

}
