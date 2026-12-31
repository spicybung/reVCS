// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"

#include <cmath>
#include <limits>

namespace VcsTrafficSignals {

inline float remainingDistance(const CPathNode& from,
    const CPathNode& to, const CNativePathLink& link,
    const CVector& position) {
    if (link.nativeStopLine) {
        return (link.stopPosition.x - position.x) * link.stopDirection.x +
            (link.stopPosition.y - position.y) * link.stopDirection.y;
    }

    const float x = to.position.x - from.position.x;
    const float y = to.position.y - from.position.y;
    const float length = std::hypot(x, y);
    if (!std::isfinite(length) || length < 0.001f)
        return std::numeric_limits<float>::infinity();
    return ((0.5f * (from.position.x + to.position.x) - position.x) * x +
        (0.5f * (from.position.y + to.position.y) - position.y) * y) / length;
}

template <typename Callback>
inline void forApproachingLinks(const CPathFind& paths,
    const CTrafficActor& actor, Callback callback) {
    const auto visit = [&](uint32_t from, uint32_t to) {
        if (from >= paths.nodes.size() || to >= paths.nodes.size() || from == to) return;
        const auto& node = paths.nodes[from];
        for (const auto& link : node.links) {
            if (link.target == to && link.signalApplies)
                callback(link, remainingDistance(node, paths.nodes[to], link, actor.position));
        }
    };
    visit(actor.node, actor.nextNode);
    visit(actor.previousNode, actor.node);
}

}
