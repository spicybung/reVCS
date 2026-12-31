// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/EntryExit.h"
#include "src/control/RunningScript.h"
#include <cmath>
#include <cstdint>

inline bool MissionMarkerVisibleInArea(
    const CScriptWorld::Marker& marker,int area,bool vcs) {
    return marker.area==area || (marker.persistent&&(marker.type==6u||marker.type==7u));
}

inline bool HasAuthoredMissionCircle(
    const CScriptWorld& world,int area,bool vcs=false) {
    for(const auto& entry:world.frameScriptCheckpoints) {
        const auto& marker=entry.second;
        if(marker.area==area&&marker.type!=3u&&marker.type!=7u&&marker.radius>0.0f &&
            std::isfinite(marker.radius))return true;
    }
    for(const auto& marker:world.markers) {
        if(MissionMarkerVisibleInArea(marker,area,vcs)&&marker.type!=7u&&
            marker.radius>0.0f&&std::isfinite(marker.radius))return true;
    }
    return false;
}

inline bool HasAuthoredMissionArrow(
    const CScriptWorld& world,int area) {
    if(world.pointerArrowActive&&area==world.area)return true;
    for(const auto& item:world.frameScriptCheckpoints)
        if(item.second.area==area&&item.second.type==3u)return true;
    return false;
}

inline bool EnexHasWarp(const CEntryExit& entry,bool reverse=false) {
    CEntryExitWarp warp;
    return ResolveEntryExitWarp(entry,reverse,warp);
}
