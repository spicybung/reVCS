// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/debug/FrameTrace.h"
#include "Ragdoll.h"
#include "src/entities/Physical.h"
#include <algorithm>
#include <cmath>
#include <functional>

namespace VcsRagdoll {

using AdditionalSweep = std::function<CNativeMoveResult(const Point&, const Point&, float)>;

inline CNativeMoveResult sweepBodySegment(const CWorld& world,
    const Point& from, const Point& to, const CNativeBody& body,
    CNativeSphereRegion* region = nullptr) {
    CNativeMoveResult result;
    result.position = from;
    const float distance = std::hypot(to.x - from.x, to.y - from.y, to.z - from.z);
    if (!std::isfinite(distance) || distance > 50 ||
        !NativeBodyClear(world, from, body, &result.contact, region)) {
        result.blocked = true;
        return result;
    }
    const unsigned steps = std::max(1u, unsigned(std::ceil(distance / .04f)));
    const Point delta{to.x - from.x, to.y - from.y, to.z - from.z};
    const auto pointAt = [&](float fraction) {
        return Point{from.x + delta.x * fraction, from.y + delta.y * fraction,
            from.z + delta.z * fraction};
    };
    float accepted = 0;
    for (unsigned step = 1; step <= steps; ++step) {
        const float fraction = float(step) / float(steps);
        CNativeContact contact;
        if (NativeBodyClear(world, pointAt(fraction), body, &contact, region)) {
            accepted = fraction;
            result.position = pointAt(fraction);
            continue;
        }
        float low = accepted, high = fraction;
        for (unsigned attempt = 0; attempt < 12; ++attempt) {
            const float middle = (low + high) * .5f;
            if (NativeBodyClear(world, pointAt(middle), body, nullptr, region)) low = middle;
            else high = middle;
        }
        result.position = pointAt(low);
        result.contact = contact;
        result.blocked = true;
        result.clear = true;
        return result;
    }
    result.clear = true;
    return result;
}

inline CNativeMoveResult sweepSphere(const CWorld* world,
    const Point& from, const Point& to, float radius, const AdditionalSweep& additional = {},
    CNativeSphereRegion* region = nullptr) {
    if (TracedSimulation) ++TracedSimulation->sphereSweeps;
    CNativeMoveResult result;
    result.position = from;
    const auto finite = [](const Point& point) {
        return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
    };
    if (!finite(from) || !finite(to) || !std::isfinite(radius) || radius <= 0 || radius > 20) return result;
    const float distance = std::hypot(to.x - from.x, to.y - from.y, to.z - from.z);
    if (!std::isfinite(distance) || distance > 40) return result;
    CColModel localShape;
    CNativeBody body;
    auto& shape = region ? region->probeSphere : localShape;
    const auto setProbeRadius = [&]() {
        shape.minimum = {-radius, -radius, -radius};
        shape.maximum = {radius, radius, radius};
        shape.boundingRadius = radius;
        shape.spheres.resize(1);
        shape.spheres.front() = {{}, radius, 0, 0};
    };
    if (world) {
        setProbeRadius();
        body.halfLength = body.halfWidth = radius;
        body.lower = -radius;
        body.height = radius;
        body.collision = &shape;
        body.vcsCollision = world->zones.vcs;
        body.pspCollision = world->nativePsp;
        result = MoveNativeBody(*world, from, to, body, region);
    } else {
        result.position = to;
        result.clear = true;
    }
    if (additional && finite(result.position)) {
        const auto staticPosition = result.position;
        auto dynamic = additional(from, result.position, radius);
        if (!finite(dynamic.position)) {
            result.position = from;
            result.clear = false;
            result.blocked = true;
            return result;
        }
        if (!dynamic.clear || dynamic.blocked || dynamic.recovered) {
            result.position = dynamic.position;
            result.blocked = result.blocked || dynamic.blocked || !dynamic.clear;
            result.clear = result.clear && dynamic.clear;
            result.recovered = result.recovered || dynamic.recovered;
            if (dynamic.contact.valid) result.contact = dynamic.contact;
            if (world && (result.position.x != staticPosition.x || result.position.y != staticPosition.y ||
                result.position.z != staticPosition.z)) {
                if (shape.boundingRadius != radius) setProbeRadius();
                const auto checked = sweepBodySegment(*world, from, result.position, body, region);
                result.position = checked.position;
                result.blocked = result.blocked || checked.blocked || !checked.clear;
                result.clear = result.clear && checked.clear;
                result.recovered = result.recovered || checked.recovered;
                if (checked.contact.valid) result.contact = checked.contact;
            }
        }
    }
    return result;
}

}
