// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include <cmath>
#include <vector>

// # The simulation records actual wheel/ground traces only while the overlay is on.
struct CDebugRoadProbe {
    CVector start, end;
    float fraction = 1.0f;
};

struct CDebugRoadProbes {
    static constexpr size_t Maximum = 4096;
    bool enabled = false;
    std::vector<CDebugRoadProbe> probes;

    void record(const CVector& start,const CVector& end,float fraction) {
        if(!enabled || probes.size()>=Maximum || !std::isfinite(fraction) || fraction<0 || fraction>1 ||
           !std::isfinite(start.x)||!std::isfinite(start.y)||!std::isfinite(start.z)||
           !std::isfinite(end.x)||!std::isfinite(end.y)||!std::isfinite(end.z))return;
        probes.push_back({start,end,fraction});
    }
    void clear() { probes.clear(); }
};

inline CDebugRoadProbes& VcsDebugRoadProbes() {
    static thread_local CDebugRoadProbes result;
    return result;
}
