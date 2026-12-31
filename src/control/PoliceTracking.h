// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include <cmath>
#include <cstdint>
#include <limits>

enum class ePoliceTargetKind : uint8_t { None, Player, Ambient, Mission, Infected };

struct CPoliceTargetMemory {
    ePoliceTargetKind kind=ePoliceTargetKind::None;
    uint64_t identity=0;
    int32_t handle=-1;
    CVector position{};
    float observedAt=0;
    bool valid=false;

    bool select(ePoliceTargetKind nextKind,uint64_t nextIdentity,int32_t nextHandle=-1) {
        if(kind==nextKind&&identity==nextIdentity&&handle==nextHandle)return false;
        *this={};
        kind=nextKind;identity=nextIdentity;handle=nextHandle;
        return true;
    }

    void observe(const CVector& next,float now) {
        if(!std::isfinite(next.x)||!std::isfinite(next.y)||!std::isfinite(next.z)||
            !std::isfinite(now))return;
        position=next;observedAt=now;valid=true;
    }

    bool remembered(float now,float lifetime) const {
        return valid&&std::isfinite(now)&&std::isfinite(lifetime)&&
            now>=observedAt&&now-observedAt<=lifetime;
    }
};

inline float PoliceObservedDistance(const CVector& observer,
    const CVector& observed,bool valid) {
    if(!valid)return std::numeric_limits<float>::infinity();
    const float distance=std::hypot(observed.x-observer.x,observed.y-observer.y,
        observed.z-observer.z);
    return std::isfinite(distance)?distance:std::numeric_limits<float>::infinity();
}
