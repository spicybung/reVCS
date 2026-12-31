// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>

inline std::array<float,4> DistanceGaitWeights(float speed,float walk,float run,float sprint) {
    if(!std::isfinite(speed)||speed<=.001f)return {1,0,0,0};
    walk=std::max(.01f,walk);
    run=std::max(walk+.01f,run);
    sprint=std::max(run+.01f,sprint);
    if(speed<=walk)return {0,1,0,0};
    if(speed<run) {
        const float weight=(speed-walk)/(run-walk);
        return {0,1-weight,weight,0};
    }
    const float weight=std::min(1.0f,(speed-run)/(sprint-run));
    return {0,0,1-weight,weight};
}
