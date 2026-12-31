// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/World.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace VcsBlimp {

using Point = CVector;

constexpr float halfWidth = 10.5f;
constexpr float halfLength = 42.75f;
constexpr float halfHeight = 11.4f;
constexpr float updateDistance = 2000.0f;
constexpr double period = 0x3ffff / 1000.0;
constexpr double turn = 6.28318530717958647692;
constexpr double respawnDelay = 120.0;
constexpr double wreckLifetime = 9.0;

struct State {
    Point position{}, velocity{};
    float yaw = 0, pitch = 0, roll = 0;
    float inflation = 1;
    bool active = false, deflating = false, grounded = false, steering = false;
    unsigned bursts = 0;
    uint32_t random = 0x683cd937u;
    double clock = 0;
    double fallTime = 0;
    double impactAge = 0;
};

inline void orbit(State& state) {
    // # CMovingThing type 4, shared by the day and night blimps. Our nose is +Y.
    const double angle = state.clock * turn / period;
    const float c = float(std::cos(angle)), s = float(std::sin(angle));
    const float speed = float(350.0 * turn / period);
    state.position = {-465.0f + 350.0f*c, 1163.0f + 350.0f*s, 260.0f};
    state.velocity = {-speed*s, speed*c, 0};
    state.yaw = float(angle);
    state.pitch = state.roll = 0;
    state.inflation = 1;
    state.active = true;
    state.deflating = state.grounded = state.steering = false;
    state.bursts = 0;
    state.fallTime = state.impactAge = 0;
}

inline Point rotate(const State& state, const Point& local) {
    const float cr = std::cos(state.roll), sr = std::sin(state.roll);
    const float cp = std::cos(state.pitch), sp = std::sin(state.pitch);
    const float cy = std::cos(state.yaw), sy = std::sin(state.yaw);
    const float x = local.x*cr + local.z*sr, z = local.z*cr - local.x*sr;
    const float y = local.y*cp - z*sp;
    return {x*cy - y*sy, x*sy + y*cy, local.y*sp + z*cp};
}

namespace Detail {
struct Section {
    float width, length, height, lift;
};

inline Section section(float t, float loss) {
    const float pleat = std::cos(23.0f*t);
    return {1.0f - loss*(0.31f + 0.15f*pleat), 1.0f - loss*0.22f,
            1.0f - loss*(0.89f + 0.05f*pleat), loss*(3.3f*t*t + 0.65f*pleat)};
}
} // namespace Detail

inline Point transform(const State& state, Point local) {
    if (state.inflation < 1) {
        const auto shape = Detail::section(local.y / halfLength, 1.0f-state.inflation);
        local.x *= shape.width;
        local.y *= shape.length;
        local.z = local.z*shape.height + shape.lift;
    }
    const Point p = rotate(state, local);
    return {state.position.x+p.x, state.position.y+p.y, state.position.z+p.z};
}

inline bool intersects(const State& state, const Point& from, const Point& to, float& fraction,
                       Point* normal = nullptr) {
    if (!state.active || state.deflating || state.grounded) return false;
    const Point right = rotate(state, {1,0,0});
    const Point forward = rotate(state, {0,1,0});
    const Point up = rotate(state, {0,0,1});
    auto project = [](const Point& point, const Point& origin, const Point& axis, double scale) {
        return ((double(point.x)-origin.x)*axis.x + (double(point.y)-origin.y)*axis.y
            + (double(point.z)-origin.z)*axis.z) / scale;
    };
    const double x = project(from,state.position,right,halfWidth);
    const double y = project(from,state.position,forward,halfLength);
    const double z = project(from,state.position,up,halfHeight);
    const double dx = project(to,from,right,halfWidth);
    const double dy = project(to,from,forward,halfLength);
    const double dz = project(to,from,up,halfHeight);
    const double a = dx*dx + dy*dy + dz*dz;
    const double b = dx*x + dy*y + dz*z;
    const double c = x*x + y*y + z*z - 1.0;
    const double disc = b*b - a*c;
    if (!(a > 0 && disc >= 0)) return false;
    const double t = c <= 0 ? 0 : (-b - std::sqrt(disc)) / a;
    if (!(t >= 0 && t <= 1)) return false;
    fraction = float(t);
    if (normal) {
        const Point n = rotate(state,{float((x+t*dx)/halfWidth),float((y+t*dy)/halfLength),
                                     float((z+t*dz)/halfHeight)});
        const float length = std::sqrt(n.x*n.x + n.y*n.y + n.z*n.z);
        *normal = length > 0 ? Point{n.x/length,n.y/length,n.z/length} : Point{0,0,1};
    }
    return true;
}

inline bool hit(State& state, const Point& player, bool halloween) {
    if (!halloween || !state.active || state.deflating || state.grounded) return false;
    state.random = state.random*1664525u + 1013904223u;
    state.steering = (state.random >> 30) == 0 && std::isfinite(player.x) && std::isfinite(player.y);
    state.deflating = true;
    state.bursts = 1;
    state.fallTime = 0;
    return true;
}

namespace Detail {
inline void descend(State& state, const Point& player, float dt) {
    state.fallTime += dt;
    const float time = float(state.fallTime);
    state.bursts = time >= 2 ? 3 : time >= 1 ? 2 : 1;
    state.inflation = std::exp(-time*0.24f);
    Point& v = state.velocity;
    const Point& p = state.position;
    const float dx = player.x-p.x, dy = player.y-p.y;
    if (state.steering && std::isfinite(dx) && std::isfinite(dy)) {
        const float distance = std::hypot(dx,dy);
        const float speed = std::min(24.0f, distance*0.45f);
        const float scale = speed / std::max(0.01f,distance);
        const float response = 1.0f - std::exp(-dt*0.75f);
        v.x += (dx*scale - v.x)*response;
        v.y += (dy*scale - v.y)*response;
    } else {
        const float drag = std::exp(-0.065f*dt);
        v.x *= drag;
        v.y *= drag;
    }
    // # Residual lift decays with envelope pressure. Quadratic drag limits descent.
    const float gravity = 9.81f*(1.0f - 0.82f*state.inflation);
    v.z -= dt*(gravity + 0.016f*v.z*std::abs(v.z));
    state.position.x += v.x*dt;
    state.position.y += v.y*dt;
    state.position.z += v.z*dt;
    const float horizontal = std::hypot(v.x,v.y);
    if (horizontal > 0.4f) {
        const float target = std::atan2(-v.x,v.y);
        const float delta = std::remainder(target-state.yaw,float(turn));
        state.yaw += std::clamp(delta,-dt*0.70f,dt*0.70f);
    }
    const float loss = 1.0f-state.inflation;
    state.pitch = loss*(-0.22f + 0.12f*std::sin(time*1.6f));
    state.roll = loss*0.32f*std::sin(time*1.23f);
}

// # Project the folded cross-sections onto world Z so a pitched nose can land first.
inline float bottom(const State& state) {
    const float xz = rotate(state,{1,0,0}).z * halfWidth;
    const float yz = rotate(state,{0,1,0}).z * halfLength;
    const float zz = rotate(state,{0,0,1}).z;
    float low = 0;
    for (int i = -24; i <= 24; ++i) {
        const float t = float(i)/24.0f;
        const auto shape = section(t,1.0f-state.inflation);
        const float x = xz*shape.width, z = zz*halfHeight*shape.height;
        const float radius = std::sqrt((1.0f-t*t)*(x*x + z*z));
        low = std::min(low,t*yz*shape.length + zz*shape.lift - radius);
    }
    return low;
}

template<class Surface>
inline bool contact(State& state, Surface& groundZ) {
    const auto floor = [&](const Point& point) {
        const float height = groundZ(point.x,point.y);
        return std::isfinite(height) ? height : 0.0f;
    };
    float support = floor(state.position);
    if (state.position.z - support > halfLength) return false;
    for (float end : {-0.8f,0.8f}) {
        const Point tip = transform(state,{0,end*halfLength,0});
        support = std::max(support,floor(tip));
    }
    if (state.position.z + bottom(state) > support) return false;
    state.velocity = {};
    state.pitch = state.roll = 0;
    state.inflation = 0;
    state.position.z = support - bottom(state);
    state.deflating = state.steering = false;
    state.grounded = true;
    state.bursts = 4;
    state.impactAge = 0;
    return true;
}
} // namespace Detail

// # Returns true once on impact. The orbit clock continues while the wreck fades.
template<class Surface>
inline bool advance(State& state, double dt, const Point& player, bool halloween, Surface groundZ) {
    if (!(dt >= 0) || !std::isfinite(dt)) return false;
    state.clock = std::fmod(state.clock + dt,period);
    if (!halloween || (!state.deflating && !state.grounded)) {
        orbit(state);
        return false;
    }
    bool impact = false;
    while (state.deflating && dt > 0) {
        const double step = std::min(dt, 1.0/60.0);
        Detail::descend(state,player,float(step));
        dt -= step;
        impact = Detail::contact(state,groundZ);
    }
    if (state.grounded) {
        state.impactAge += dt;
        state.active = state.impactAge < wreckLifetime;
        if (state.impactAge >= respawnDelay) orbit(state);
    }
    return impact;
}

} // namespace VcsBlimp
