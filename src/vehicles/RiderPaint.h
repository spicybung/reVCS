// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/modelinfo/VehiclePaint.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

// # Each occupied vehicle retains its own transformation until the mod is switched off.
struct CRiderPaint {
    float entered=-1;
    float progress=0;

    void update(bool enabled,bool occupied,float now) {
        if(!enabled||!std::isfinite(now)) {*this={};return;}
        if(now<entered)*this={};
        if(occupied&&entered<0)entered=now;
        if(entered>=0)progress=std::clamp((now-entered)/5.f,0.f,1.f);
    }
    static float ease(float t) {
        t=std::clamp(t,0.f,1.f);
        return t*t*(3.f-2.f*t);
    }
    bool transforming() const {
        return entered>=0 && progress<1.f;
    }
    float fireGain(float distance) const {
        if(!transforming())return 0;
        const float attack=.28f+.72f*ease(progress/.04f);
        const float release=ease((1.f-progress)/.09f);
        return .68f*attack*release*ease(1.f-distance/38.f);
    }
    static int surface(int paint,std::string_view texture,std::string_view part={},bool chrome=false) {
        if(LeedsVehiclePaint::fixedSurface(texture)||LeedsVehiclePaint::fixedSurface(part))return -1;
        if(chrome||paint>0||LeedsVehiclePaint::trim(part)||LeedsVehiclePaint::trim(texture))return 1;
        if(paint==0||LeedsVehiclePaint::body(part)||LeedsVehiclePaint::body(texture))return 0;
        return -1;
    }
    float reflection(float base,int slot) const {
        if(progress<=0||slot<0)return base;
        const float target=slot==0?.19f:.94f;
        return base+(target-base)*ease(progress);
    }
    template<class Color>
    void apply(Color& color,int slot,float y,float halfLength) const {
        if(progress<=0||slot<0||!std::isfinite(y))return;
        const float along=std::clamp(.5f+.5f*y/std::max(.2f,halfLength),0.f,1.f);
        const float blend=ease((progress-.58f*along)/.42f);
        const std::array<float,3> charcoal{.082f,.090f,.100f},chrome{.66f,.71f,.76f};
        const auto& target=slot==0?charcoal:chrome;
        for(unsigned i=0;i<3;++i)color[i]+=(target[i]-color[i])*blend;
    }
};

template<class Runtime>
inline void UpdateRiderPaint(Runtime& runtime,bool enabled) {
    for(size_t index=0;index<runtime.vehicles.size();++index) {
        auto& vehicle=runtime.vehicles[index];
        if(int(index)!=runtime.occupiedVehicle&&vehicle.riderPaint.entered<0)continue;
        vehicle.riderPaint.update(enabled&&!vehicle.charred,int(index)==runtime.occupiedVehicle,runtime.elapsed);
    }
}
