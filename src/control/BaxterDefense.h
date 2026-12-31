// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/World.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace VcsBaxterDefense {
constexpr CVector gate{-1720.9f,-294.9f,13.0f};
// # The gatehouse occupies the centerline. The western opening is centered on GA_ARM2.
constexpr CVector yard{-1726.6f,gate.y+10,gate.z};
constexpr CVector pavement{yard.x,-324.4f,gate.z};
enum class Phase : uint8_t { Patrol, Hold, Board, Yard, Outbound, Engage, Inbound, Post };

struct Assignment {
    Phase phase=Phase::Patrol;
    int target=-1,vehicle=-1;
    uint32_t vehicleSeed=0;
    uint64_t targetIdentity=0;
    CVector post{},parking{},outside{};
    std::vector<uint32_t> route;
    size_t cursor=0;
    uint32_t postNode=0,postNext=0,postPrevious=UINT32_MAX;
    float postDistance=0;
    bool driving=false,returningCar=false;
    float blocked=0;
    bool deployed() const {return phase!=Phase::Patrol&&phase!=Phase::Hold;}
    bool active() const {return phase!=Phase::Patrol;}
};
inline float range(const CVector& a,const CVector& b) {
    return std::hypot(a.x-b.x,a.y-b.y);
}
inline size_t detachmentLimit(size_t healthy) {
    return healthy<3?0:std::min<size_t>(2,(healthy-1)/2);
}
inline bool militaryVehicle(uint32_t model) {return model==209||model==218;}
}
