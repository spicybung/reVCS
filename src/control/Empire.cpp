// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Empire.h"
#include <cmath>

// # Business models and construction overlays
CEmpireVisual EmpireVisual(int type,int scale,int state,bool damaged,
    const std::array<float,4>& site,float cameraX,float cameraY) {
    CEmpireVisual result;
    if (type < 1 || type > 6 || scale < 1 || scale > 3 ||
        !std::isfinite(cameraX) || !std::isfinite(cameraY)) return result;
    const float dx = cameraX - site[0];
    const float dy = cameraY - site[1];
    // # Native VCS 0x2E4D38: 400-unit radius, 200-unit detailed-model box.
    if (dx * dx + dy * dy > 160000.0f) return result;
    static constexpr const char* names[]={"", "prot", "loan", "pros", "drug", "smug", "rob"};
    result.detailed = std::fabs(dx) <= 200.0f && std::fabs(dy) <= 200.0f;
    const char variant = result.detailed ? (damaged ? 'b' : 'a') : 'c';
    result.building=std::string("eb_")+names[type]+"_"+std::to_string(scale)+"_"+variant;
    // # Native VCS 0x2E52A8 adds this separate entity while state is 5.
    result.construction = state == 5;
    return result;
}
