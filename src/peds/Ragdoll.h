// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/World.h"
#include <array>
#include <cmath>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace VcsRagdoll {

using Point = CVector;
using Matrix = std::array<float, 16>;
constexpr unsigned maximumNodes = 32;
constexpr unsigned maximumSubsteps = 12;
constexpr float simulationStep = 1.0f / 120.0f;
constexpr float maximumStretch = 3.25f;

struct Control {
    bool held = false;
    bool akira = false;
    Point target{};
    float motionSpeed = 0;
    uint32_t grabBoneId = 3;
};

struct Node {
    uint32_t bone = UINT32_MAX;
    uint32_t tag = UINT32_MAX;
    Point rest{}, position{}, previous{}, velocity{};
    float radius = .1f;
    float inverseMass = 1;
    uint8_t partMask = 0;
    bool enabled = true;
};

struct Link {
    uint16_t first = 0, second = 0;
    float length = 0;
    float compliance = 0;
    float lambda = 0;
    float stretchWeight = 1;
    bool structural = true;
};

struct Joint {
    uint16_t first = 0, middle = 0, last = 0;
    float firstLength = 0, lastLength = 0;
    float minimumCosine = -.999f, maximumCosine = .86f;
    Point pole{};
};

struct Impact {
    Point impulse{}, direction{};
    Point wound{}, pelvis{}, side{};
    float twist=0, buckle=0;
    uint32_t reachHand=0, stepFoot=0;
    uint32_t boneTag = 3;
    float age = 0, duration = 0, wait = 0;
    bool pending = false, balancing = false, melee = false, launch = false;
};

struct State {
    Impact impact{};
    bool requested = false, active = false, fatal = false, failed = false;
    bool sleeping = false, grounded = false, recovering = false, recovered = false;
    bool held = false, akira = false, lastTargetValid = false;
    int32_t modelId = -1;
    uint8_t removedMask = 0;
    uint32_t area = 0;
    uint32_t pelvisNode = UINT32_MAX;
    const void* sourcePoints = nullptr;
    size_t sourcePointCount = 0;
    double accumulator = 0;
    float age = 0, quietSeconds = 0, releasedSeconds = 0;
    float stretch = 1, strain = 0, peakImpactSpeed = 0;
    float recoverySeconds = 0, recoveryDuration = .45f;
    Point initialVelocity{}, entityPosition{}, initialEntityPosition{}, initialPelvis{};
    Point lastTarget{}, stretchAxis{0, 0, 1}, recoveryPosition{};
    std::vector<Node> nodes;
    std::vector<Link> links;
    std::vector<Joint> joints;
    std::vector<Matrix> restFrames;
    std::vector<uint32_t> boneNodes;
};

inline void queueImpact(State& state, bool enabled, Point direction, float damage,
    bool melee, bool fatal, uint32_t boneTag = 3) {
    if (!enabled || state.failed || state.held || !std::isfinite(damage) || damage <= 0) return;
    const float magnitude = std::hypot(direction.x, direction.y, direction.z);
    if (!std::isfinite(magnitude) || magnitude < .0001f) return;
    const float strength = std::clamp((melee ? 2.6f : 1.45f) + damage*.052f, 1.45f, 7.f);
    auto& hit = state.impact;
    hit.direction = {direction.x/magnitude, direction.y/magnitude, direction.z/magnitude};
    hit.impulse.x += hit.direction.x*strength;
    hit.impulse.y += hit.direction.y*strength;
    hit.impulse.z += hit.direction.z*strength + (melee ? .45f : .12f);
    hit.boneTag = boneTag;
    hit.melee = melee;
    hit.pending = true;
    state.fatal = state.fatal || fatal;
}

inline bool suppliesGeometry(const State& state) {
    return state.active && !state.failed && !state.recovered;
}

struct AdvanceResult {
    Point entityPosition{};
    Point recoveryPosition{};
    bool active = false, settled = false, recoveryReady = false, failed = false;
    float strain = 0;
    float impactSpeed = 0;
};

}
