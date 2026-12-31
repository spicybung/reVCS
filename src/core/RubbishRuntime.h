// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Game.h"
#include <algorithm>
#include <cmath>
#include <vector>

inline std::vector<CRubbishVehicle> CollectRubbishWakes(
    const CGame& runtime,const std::vector<CTrafficActor>& cars,
    const CVector& focus) {
    struct Candidate {float distanceSquared;CRubbishVehicle wake;};
    std::vector<Candidate> candidates;
    candidates.reserve(std::min(cars.size(),runtime.vehicles.size()));
    for(size_t index=0;index<cars.size()&&index<runtime.vehicles.size();++index) {
        const auto& actor=cars[index];
        const auto& vehicle=runtime.vehicles[index];
        if(!vehicle.visible||!vehicle.collisionEnabled||!vehicle.grounded||actor.water||
           vehicle.nativeDefinition.domain!=eVehicleDomain::Road||
           !std::isfinite(vehicle.speed)||std::fabs(vehicle.speed)<2.0f||
           !std::isfinite(actor.yaw)||!std::isfinite(actor.position.x)||
           !std::isfinite(actor.position.y)||!std::isfinite(actor.position.z))continue;
        const float dx=actor.position.x-focus.x,dy=actor.position.y-focus.y;
        const float distanceSquared=dx*dx+dy*dy;
        if(!std::isfinite(distanceSquared)||distanceSquared>30.0f*30.0f||
           std::fabs(actor.position.z-focus.z)>5.0f)continue;
        float halfWidth=.85f,halfLength=1.7f;
        if(const auto& collision=vehicle.nativeDefinition.collision) {
            const float width=(collision->maximum.x-collision->minimum.x)*.5f;
            const float length=(collision->maximum.y-collision->minimum.y)*.5f;
            if(std::isfinite(width)&&width>.05f&&width<10.0f)halfWidth=width;
            if(std::isfinite(length)&&length>.05f&&length<20.0f)halfLength=length;
        }
        const float direction=actor.yaw*.01745329251994329577f+
            (vehicle.speed<0.0f?3.14159265358979323846f:0.0f);
        candidates.push_back({distanceSquared,{actor.position,direction,std::fabs(vehicle.speed),halfWidth,halfLength}});
    }
    constexpr size_t maxWakes=24;
    if(candidates.size()>maxWakes) {
        std::nth_element(candidates.begin(),candidates.begin()+maxWakes,candidates.end(),
            [](const Candidate& a,const Candidate& b){return a.distanceSquared<b.distanceSquared;});
        candidates.resize(maxWakes);
    }
    std::vector<CRubbishVehicle> wakes;
    wakes.reserve(candidates.size());
    for(const auto& candidate:candidates)wakes.push_back(candidate.wake);
    return wakes;
}

inline void UpdateRubbishRuntime(CGame& runtime,
    const std::vector<CTrafficActor>& cars,const CVector& player,
    float seconds,bool allowed,const CPlayRubbish::GroundHeight& ground) {
    if(runtime.paused||runtime.pauseMenu||!std::isfinite(seconds)||seconds<=0.0f)return;
    runtime.rubbish.enabled=allowed;
    if(!allowed) {
        if(!runtime.rubbish.sheets().empty())runtime.rubbish.reset();
        return;
    }
    const auto wakes=CollectRubbishWakes(runtime,cars,player);
    runtime.rubbish.update(player,runtime.windVelocity,wakes,seconds,ground);
}
