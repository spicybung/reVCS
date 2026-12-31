// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/weapons/WeaponTypes.h"
#include <algorithm>
#include <cmath>

namespace VcsBloodFootprint {
using Point=CVector;
inline float dot(Point a,Point b) {
    return a.x*b.x+a.y*b.y+a.z*b.z;
}
inline Point normalized(Point point,Point fallback) {
    const float length=std::hypot(point.x,point.y,point.z);
    if (!std::isfinite(length)||length<.0001f) return fallback;
    return {point.x/length,point.y/length,point.z/length};
}
struct Plane {
    Point normal,tangent,bitangent;
    explicit Plane(Point surface) {
        normal=normalized(surface,{0,0,1});
        tangent=normalized({normal.z,0,-normal.x},{1,0,0});
        bitangent={normal.y*tangent.z,normal.z*tangent.x-normal.x*tangent.z,-normal.y*tangent.x};
    }
    float angle(Point direction) const {
        return std::atan2(dot(direction,bitangent),dot(direction,tangent));
    }
    Point axis(float rotation) const {
        const float c=std::cos(rotation),s=std::sin(rotation);
        return {tangent.x*c+bitangent.x*s,tangent.y*c+bitangent.y*s,tangent.z*c+bitangent.z*s};
    }
};

inline void orient(CParticle& pool,Point incoming) {
    const Plane plane(pool.bloodSurfaceNormal);
    const Point direction=normalized(incoming,{0,0,-1});
    const float incidence=std::clamp(std::fabs(dot(direction,plane.normal)),0.f,1.f);
    const float slope=std::sqrt(std::max(0.f,1.f-plane.normal.z*plane.normal.z));
    const float skew=pool.corpseBloodPool ? std::min(.85f,slope*1.6f) : 1.f-incidence;
    if (!pool.corpseBloodPool || slope>.025f)
        pool.bloodSurfaceRotation=plane.angle(direction);
    pool.bloodFlowBias=skew*(pool.corpseBloodPool?.33f:.19f);
    pool.bloodWidthScale=1.f-skew*(pool.corpseBloodPool?.56f:.69f);
}

inline Point vertex(const CParticle& pool,float x,float y) {
    const Plane plane(pool.bloodSurfaceNormal);
    const float c=std::cos(pool.bloodSurfaceRotation),s=std::sin(pool.bloodSurfaceRotation);
    x=x*(1.f-pool.bloodFlowBias)+pool.size*pool.bloodFlowBias;
    y*=pool.bloodWidthScale;
    const float u=x*c-y*s,v=x*s+y*c;
    return {pool.position.x+plane.tangent.x*u+plane.bitangent.x*v,
        pool.position.y+plane.tangent.y*u+plane.bitangent.y*v,
        pool.position.z+plane.tangent.z*u+plane.bitangent.z*v};
}

inline void spread(CParticle& pool,float seconds) {
    const float duration=pool.corpseBloodPool?5.f:.16f;
    pool.bloodSpreadAge=std::min(duration,pool.bloodSpreadAge+seconds);
    const float remaining=1.f-pool.bloodSpreadAge/duration;
    const float initial=pool.corpseBloodPool?.01f:.40f;
    pool.size=pool.bloodPoolTargetSize*(1.f-(1.f-initial)*remaining*remaining);
}
}
