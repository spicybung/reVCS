// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Camera.h"
#include "src/core/Game.h"
#include <algorithm>
#include <cmath>

namespace VcsPopulationPlacement {

inline void exteriorPedestrians(const CWorld& world, const CPathFind& paths,
    const CVector& player, size_t limit, std::vector<CTrafficActor>& candidates,
    const TrafficPlacementFilter& accept = {}) {
    constexpr float minimum = 40.f, maximum = 100.f, belowMap = -100.f;
    if (player.z <= belowMap || !limit) return;
    const size_t ordinary = candidates.size();
    const auto rangeSquared = [&](const CTrafficActor& actor) {
        const float dx = player.x - actor.position.x, dy = player.y - actor.position.y;
        return dx * dx + dy * dy;
    };
    for (const auto& zone : world.zones.information) {
        if (zone.maximum.z > belowMap || zone.maximum.z <= zone.minimum.z ||
            player.x < zone.minimum.x - maximum || player.x > zone.maximum.x + maximum ||
            player.y < zone.minimum.y - maximum || player.y > zone.maximum.y + maximum) continue;
        const float halfDepth = (zone.maximum.z - zone.minimum.z) * .5f;
        const CVector focus{player.x, player.y, zone.minimum.z + halfDepth};
        const auto layer = CreateNativeTraffic(paths, focus, false, limit,
            minimum, std::hypot(maximum, halfDepth), false, accept);
        for (auto actor : layer) {
            const auto distance = rangeSquared(actor);
            if (distance < minimum*minimum || distance > maximum*maximum || !zone.contains(actor.position)) continue;
            if (std::any_of(candidates.begin(), candidates.end(), [&](const auto& other) {
                return other.node == actor.node;
            })) continue;
            auto& pos = actor.position;
            const float hit = TraceNativeMapGround(world, {pos.x,pos.y,1000}, {pos.x,pos.y,-1000});
            if (!(hit >= 0 && hit < 1)) continue;
            const float height = 1000.f - 2000.f * hit;
            if (height <= belowMap) continue;
            actor.groundOffset += height - pos.z;
            pos.z = height;
            candidates.push_back(std::move(actor));
        }
    }
    if (candidates.size() == ordinary) return;
    std::stable_sort(candidates.begin(), candidates.end(), [&](const auto& a, const auto& b) {
        return rangeSquared(a) < rangeSquared(b);
    });
    if (candidates.size() > limit) candidates.resize(limit);
}

inline bool keepRoadQuery(const CVehicle& vehicle, const CTrafficActor& actor) {
    return vehicle.vcsTrafficRail.active && !actor.water &&
        vehicle.hasDriver && !vehicle.parked && vehicle.health > 0 && vehicle.scriptHandle < 0 &&
        vehicle.generator < 0 && vehicle.savedGarage < 0 && !vehicle.serviceAutopilot &&
        !vehicle.coopControlled && !vehicle.craneCarried && !vehicle.policePursuing && !vehicle.aiActive &&
        vehicle.pendingContactSlot < 0 && !vehicle.bodyContact;
}

}
