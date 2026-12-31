// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include "src/frontend/PauseMapGame.h"
#include <cstdint>
#include <string>
#include <vector>

class CGpsRoute {
public:
    void update(const CPathFind& paths, const CVector& player,
        const CPauseMapWaypoint& waypoint, bool enabled,
        const std::vector<CRoadChange>* roadChanges = nullptr);
    void clear();
    const std::vector<CVector>& points() const { return points_; }
    const std::string& status() const { return status_; }

private:
    std::vector<CVector> points_;
    std::string status_;
    CVector lastPlayer_{};
    float lastWaypointX_=0, lastWaypointY_=0;
    uint64_t lastRoadRevision_=0;
    const CPathFind* lastPaths_=nullptr;
    const CPathNode* lastNodes_=nullptr;
    size_t lastNodeCount_=0;
    bool planned_=false;
};
