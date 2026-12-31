// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/frontend/PauseMapGame.h"
#include "MissionMarkerPriority.h"
#include "Radar.h"

#include <array>
#include <cmath>
#include <limits>
#include <string_view>

// A user waypoint always takes precedence. Mission routes use only authored
// mission checkpoints and recognizable mission blips, not arbitrary shops,
// taxis, pickups, or other background radar icons.
inline CPauseMapWaypoint ResolveMissionGpsDestination(
    const CPauseMapWaypoint& userWaypoint,
    const CScriptWorld* mission,
    const CVector& player, bool missionRoutesEnabled, bool vcs) {
    if (userWaypoint.active) return userWaypoint;
    CPauseMapWaypoint result{};
    if (!missionRoutesEnabled || !mission || !RadarFinitePoint(player)) return result;

    double nearest = std::numeric_limits<double>::infinity();
    int bestPriority = std::numeric_limits<int>::max();
    const auto consider = [&](float x, float y, float z, int priority) {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return;
        const double dx = double(x) - player.x;
        const double dy = double(y) - player.y;
        const double distance = dx * dx + dy * dy;
        if (!std::isfinite(distance) || priority > bestPriority ||
            (priority == bestPriority && distance >= nearest)) return;
        bestPriority = priority;
        nearest = distance;
        result.active = true;
        result.x = x;
        result.y = y;
    };

    for (const auto& entry : mission->frameScriptCheckpoints) {
        const auto& marker = entry.second;
        if (marker.area != mission->area || marker.type == 3 || marker.type == 7 ||
            !std::isfinite(marker.radius) || marker.radius <= 0) continue;
        consider(marker.position[0], marker.position[1], marker.position[2], 0);
    }
    for (const auto& marker : mission->markers) {
        if (!MissionMarkerVisibleInArea(marker, mission->area, vcs) || marker.type == 7 ||
            !std::isfinite(marker.radius) || marker.radius <= 0) continue;
        consider(marker.x, marker.y, marker.z, 1);
    }

    const bool activeMission = mission->activeMissionScriptName &&
        !mission->activeMissionScriptName().empty();
    for (const auto& blip : mission->radarBlips) {
        if (!MissionRadarTraceDisplayed(*mission, blip, vcs, false)) continue;
        using Entity = CScriptWorld::BlipEntity;
        if (blip.entity == Entity::Character &&
            (blip.entityHandle == 0)) continue;

        const std::string_view sprite = RadarSpriteName(vcs, blip.sprite);
        const bool contact = blip.entity == Entity::Coordinate || blip.entity == Entity::ContactPoint;
        const bool missionContact = contact && (
            sprite == "radar_bryan" || sprite == "radar_gonz" || sprite == "radar_lance" ||
            sprite == "radar_louise" || sprite == "radar_marty" || sprite == "radar_phil" ||
            sprite == "radar_reni" || sprite == "radar_diaz" || sprite == "radar_jerry" ||
            sprite == "radar_mendez" || sprite == "radar_umberto");
        const bool missionObjective = activeMission && (blip.sprite == 0 || sprite == "mp_objective");
        if (!missionContact && !missionObjective) continue;
        CVector point;
        if (MissionBlipPosition(*mission, blip, point, vcs))
            consider(point.x, point.y, point.z, missionObjective ? 0 : 2);
    }
    return result;
}
