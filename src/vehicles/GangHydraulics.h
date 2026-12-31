// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "StreetMods.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace VcsGangHydraulics {

struct State {
    uint64_t identity=0;
    uint32_t model=UINT32_MAX;
    float phase=0;
    float railLift=0;
    bool active=false;
    bool toggleHeld=false;
    bool sideInput=false;
    bool raised() const { return phase>=500.f; }
};

// # SA 0x6A0E53: the pad axes are rotated into FL, RL, FR, RR, also the suspension line order produced by SetupVehicleSuspension.
inline std::array<float,4> cornerWeights(float x,float y,bool all,bool raised) {
    if(!std::isfinite(x))x=0;
    if(!std::isfinite(y))y=0;
    x=std::clamp(x,-1.f,1.f);
    y=std::clamp(y,-1.f,1.f);
    std::array<float,4> weights{-x-y,-x+y,x-y,x+y};
    for(float& value:weights) {
        value=all?1.f:std::clamp(value*(1.5f/std::sqrt(2.f)),0.f,1.f);
        if(raised)value=1.f-value;
    }
    return weights;
}

template<class Vehicle>
inline void reset(Vehicle& car) {
    if(!car.hydraulics.active)return;
    auto& definition=car.nativeDefinition;
    if(definition.nativeType==0&&definition.modelId==car.hydraulics.model) {
        definition.suspensionLines.clear();
        if(car.vcsTrafficRail.active)car.suspension-=car.hydraulics.railLift;
        for(size_t i=0;i<definition.wheels.size()&&i<car.wheelPositions.size();++i) {
            const auto& wheel=definition.wheels[i];
            car.wheelPositions[i]=car.vcsTrafficRail.active?wheel.restZ:
                std::clamp(car.wheelPositions[i],wheel.upperZ-wheel.springLength,wheel.upperZ);
        }
        car.contactsValid=false;
        car.nativeRest={};
    }
    car.hydraulics={};
}

inline float chassisFloor(const CVehicleDefinition& model) {
    if(!model.collision)return std::numeric_limits<float>::infinity();
    if(model.collision->spheres.empty())return model.collision->minimum.z<0?
        model.collision->minimum.z:std::numeric_limits<float>::infinity();
    float floor=0;
    for(const auto& sphere:model.collision->spheres)
        floor=std::min(floor,sphere.center.z-sphere.radius);
    return floor;
}

// # SA 0x6A08B2: move the complete collision ray. The Leeds handling flag layout differs from SA, so these kits use the ordinary 20 cm cylinders.
inline void setLine(CVehicleWheelDefinition& line,const CVehicleWheelDefinition& wheel,
    float floor,float extension,bool idle) {
    const float highLower=wheel.lowerZ-.20f;
    const float highUpper=std::isfinite(floor)?std::max(wheel.upperZ-.20f,floor):wheel.upperZ-.20f;
    float upper=wheel.upperZ+(highUpper-wheel.upperZ)*extension;
    float lower=wheel.lowerZ+(highLower-wheel.lowerZ)*extension;
    if(idle) {
        const float inset=.15f*wheel.springLength;
        upper=wheel.upperZ-inset;
        lower=wheel.lowerZ+inset;
        const float shift=std::max(0.f,lower-(floor-.10f));
        upper-=shift;
        lower-=shift;
    }
    line.front=wheel.front;
    line.nativeZ=wheel.nativeZ;
    line.previewPivot=wheel.previewPivot;
    line.radius=wheel.radius;
    line.upperZ=upper;
    line.lowerZ=lower;
    line.lineLength=upper-lower;
    line.springLength=line.lineLength-wheel.radius;
    const float rest=(wheel.upperZ-wheel.restZ)/wheel.springLength;
    line.restZ=upper-rest*line.springLength;
}

template<class Vehicle>
inline void update(Vehicle& car,bool extended,bool player,float seconds,
    float x=0,float y=0,bool all=false,bool toggle=false) {
    auto& state=car.hydraulics;
    auto& model=car.nativeDefinition;
    if(!extended||!car.streetMods.hydraulics||!VcsStreetMods::automobile(model)||
        !model.hasNativeHandling||!model.hasNativeSuspension||model.wheels.size()!=4||
        car.wrecked||car.charred||car.health<=0||car.water.engineFlooded||car.coopControlled||car.craneCarried) {
        reset(car);
        return;
    }
    if(!(seconds>0)||!std::isfinite(seconds)||car.positionFrozen)return;
    if(state.active&&(state.model!=model.modelId||model.suspensionLines.size()!=4||
        (state.identity&&state.identity!=car.pedestrianSweep.identity)))reset(car);
    const bool installing=!state.active;
    if(installing) {
        if(!model.suspensionLines.empty())return;
        for(const auto& wheel:model.wheels)
            if(!(wheel.springLength>0&&wheel.radius>0&&wheel.lineLength>wheel.radius))return;
        model.suspensionLines.resize(4);
        state.active=true;
        state.model=model.modelId;
        state.phase=!player&&(car.hasDriver||car.missionDriver)?500.f:60.f;
    }
    state.identity=car.pedestrianSweep.identity;
    const bool commanded=player&&(all||(std::isfinite(x)&&x!=0)||(std::isfinite(y)&&y!=0));
    const bool wake=state.phase==0&&commanded;
    const float ticks=seconds*30.f;
    if(player&&toggle&&!state.toggleHeld)state.phase=state.raised()?60.f:500.f;
    else if(state.raised())state.phase=std::min(504.f,state.phase+ticks);
    else if(commanded)state.phase=60.f;
    else if(car.speed>1.f&&car.throttle!=0)state.phase=std::max(20.f,state.phase);
    else if(car.speed<.5f)state.phase=std::max(0.f,state.phase-ticks);
    state.toggleHeld=player&&toggle;
    state.sideInput=player&&std::abs(x)>50.f/128.f&&std::abs(y)<50.f/128.f;
    const auto weights=commanded&&!wake?cornerWeights(x,y,all,state.raised()):
        cornerWeights(0,0,false,state.raised());
    const float floor=chassisFloor(model);
    for(size_t i=0;i<4;++i) {
        auto& line=model.suspensionLines[i];
        const auto& stock=model.wheels[i];
        const auto& old=installing?stock:line;
        const float oldTop=old.upperZ;
        const float oldLength=old.lineLength;
        const float contactZ=oldTop-oldLength*car.wheelLineFractions[i];
        setLine(line,stock,floor,weights[i],state.phase<=0);
        if(!installing&&oldTop==line.upperZ&&oldLength==line.lineLength)continue;
        // # Preserve an existing contact until the solver traces the adjusted ray.
        car.wheelLineFractions[i]=car.wheelContacts[i]?
            std::clamp((line.upperZ-contactZ)/line.lineLength,0.f,1.f):1.f;
        car.contactsValid=false;
        car.nativeRest={};
    }
}

template<class Vehicle>
inline float railHeight(Vehicle& car) {
    if(!car.hydraulics.active)return 0;
    const auto& model=car.nativeDefinition;
    if(model.wheels.size()!=4||model.suspensionLines.size()!=4)return 0;
    float lift=0;
    for(size_t i=0;i<4;++i) {
        car.wheelPositions[i]=model.suspensionLines[i].restZ;
        lift+=model.wheels[i].restZ-car.wheelPositions[i];
    }
    car.hydraulics.railLift=lift*.25f;
    return car.hydraulics.railLift;
}

inline float rollRate(float rate,float seconds) {
    const float native=rate/50.f;
    return rate*std::pow(.985f/(1.f+5.f*native*native),seconds*50.f);
}

}
