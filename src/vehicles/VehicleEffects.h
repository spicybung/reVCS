// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/World.h"
#include "VehicleContact.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

struct CRoadSkid {
    CVector start, end, normal;
    float width = .18f, remaining = 25, lifetime = 25, opacity = 1;
    int area = 0;
    bool blood = false;
    float textureStart=0,textureEnd=1;
    float fadeSeconds=5;
    bool infectedBlood=false;
};

enum class eRoadSkidType : uint8_t { Normal, Mud, Sand, Blood };

struct CRoadSkidTrail {
    std::array<CVector,16> points{},sides{};
    uint64_t identity=0;
    uint32_t lastSample=0,fadeStart=0,fadeEnd=0;
    unsigned count=0;
    int area=0;
    eRoadSkidType type=eRoadSkidType::Normal;
    bool active=true,updated=true,vcs=true;
    bool motorcycle=false;
    bool playerSkid=false;
};

inline eRoadSkidType RoadSkidType(uint8_t surface) {
    if(surface==2||surface==4)return eRoadSkidType::Mud;
    if(surface==18||surface==33)return eRoadSkidType::Sand;
    return eRoadSkidType::Normal;
}

inline void FinishRoadSkidTrail(CRoadSkidTrail& trail,uint32_t now,
    bool fullLength=false) {
    if(!trail.active)return;
    trail.active=false;
    const unsigned last=trail.count?trail.count-1:0;
    const uint32_t rest=fullLength||last>=9?10000:last>=4?5000:2500;
    trail.fadeStart=now+rest;
    trail.fadeEnd=now+rest*2;
}

inline void FinishRoadSkidTrail(std::vector<CRoadSkidTrail>& trails,
    uint64_t identity,uint32_t now) {
    for(auto& trail:trails)
        if(trail.identity==identity&&trail.active)FinishRoadSkidTrail(trail,now);
}

inline void UpdateRoadSkidTrails(std::vector<CRoadSkidTrail>& trails,uint32_t now) {
    for(auto& trail:trails) {
        if(trail.active&&!trail.updated)FinishRoadSkidTrail(trail,now);
        trail.updated=false;
    }
    trails.erase(std::remove_if(trails.begin(),trails.end(),[&](const auto& trail) {
        return !trail.active&&int32_t(now-trail.fadeEnd)>0;
    }),trails.end());
}

inline bool RegisterRoadSkidTrail(std::vector<CRoadSkidTrail>& trails,
    uint64_t identity,const CVector& position,float forwardX,float forwardY,
    eRoadSkidType type,int area,uint32_t now,bool vcs,bool motorcycle=false,bool playerSkid=false) {
    if(!identity||!std::isfinite(position.x)||!std::isfinite(position.y)||!std::isfinite(position.z)||
        !std::isfinite(forwardX)||!std::isfinite(forwardY))return false;
    for(auto& trail:trails) {
        if(!trail.active||trail.identity!=identity)continue;
        if(trail.playerSkid!=playerSkid) {
            FinishRoadSkidTrail(trail,now);
            break;
        }
        if(trail.area!=area||((trail.type==eRoadSkidType::Blood)!=(type==eRoadSkidType::Blood))) {
            FinishRoadSkidTrail(trail,now,true);
            return false;
        }
        trail.updated=true;
        if(uint32_t(now-trail.lastSample)<=100) {
            trail.points[trail.count-1]=position;
            return true;
        }
        trail.lastSample=now;
        if(trail.count==trail.points.size()) {
            FinishRoadSkidTrail(trail,now,true);
            return false;
        }
        const unsigned index=trail.count++;
        trail.points[index]=position;
        float rightX=position.y-trail.points[index-1].y;
        float rightY=trail.points[index-1].x-position.x;
        const float distance=std::hypot(rightX,rightY);
        if(distance>0) {rightX/=distance;rightY/=distance;}
        else {rightX=1;rightY=0;}
        const float forwardLength=std::hypot(forwardX,forwardY);
        if(forwardLength>0) {forwardX/=forwardLength;forwardY/=forwardLength;}
        else {forwardX=1;forwardY=0;}
        const float halfWidth=(motorcycle?.065f:.125f)*(1+std::fabs(forwardX*rightX+forwardY*rightY));
        trail.sides[index]={rightX*halfWidth,rightY*halfWidth,0};
        if(index==1)trail.sides[0]=trail.sides[1];
        return true;
    }
    if(trails.size()>=32)return false;
    CRoadSkidTrail trail;
    trail.motorcycle=motorcycle;
    trail.playerSkid=playerSkid;
    trail.identity=identity;trail.points[0]=position;trail.count=1;
    trail.lastSample=now-1000;trail.area=area;trail.type=type;trail.vcs=vcs;
    trails.push_back(trail);
    return true;
}

inline unsigned VehicleEffectTicks(float& remainder,float seconds) {
    if(!std::isfinite(seconds)||seconds<=0)return 0;
    remainder+=std::min(seconds,.1f)*30.0f;
    const unsigned ticks=std::min(3u,unsigned(remainder+.00001f));
    remainder=std::max(0.0f,remainder-float(ticks));
    return ticks;
}

inline bool BikeTyreContact(const std::array<float,4>& timers,size_t wheel) {
    return wheel<2&&(timers[2*wheel]>0||timers[2*wheel+1]>0);
}

inline bool BikeSkidState(VcsVehicleContact::TyreState state,size_t wheel) {
    using State=VcsVehicleContact::TyreState;
    return wheel<2&&(state==State::Locked||state==State::Sliding||(wheel==1&&state==State::Spinning));
}

inline bool AutomobileSkidState(
    const std::array<VcsVehicleContact::TyreState,4>& states,size_t wheel) {
    using State=VcsVehicleContact::TyreState;
    if(wheel>=states.size())return false;
    if(states[wheel]==State::Spinning||states[wheel]==State::Locked)return true;
    return states[wheel]==State::Sliding&&((wheel&1u)!=0||
        states[1]==State::Sliding||states[3]==State::Sliding);
}

inline bool VcsAutomobileRubberSmoke(
    const std::array<VcsVehicleContact::TyreState,4>& states,
    size_t wheel,float forwardSpeed) {
    using State=VcsVehicleContact::TyreState;
    if(wheel>=states.size()||!std::isfinite(forwardSpeed))return false;
    const auto state=states[wheel];
    if(state==State::Spinning)return true;
    // # 0x142DA0 and 0x142E84 use a strict 5 km/h forward-speed threshold.
    if(std::fabs(forwardSpeed)*3.6f<=5.0f)return false;
    if(state==State::Locked)return true;
    if(state!=State::Sliding)return false;
    // # Sliding front wheels emit only if either rear wheel is also sliding.
    return (wheel&1u)!=0||states[1]==State::Sliding||states[3]==State::Sliding;
}

inline float VehicleTyreSlip(float speed, float lateralSpeed, float steeringDegrees,
    float yawDegrees, float wheelbase, bool handbrake, bool braking, bool grounded) {
    if (!grounded || !std::isfinite(speed) || !std::isfinite(lateralSpeed) ||
        !std::isfinite(steeringDegrees) || !std::isfinite(yawDegrees)) return 0;
    const float velocity = std::fabs(speed);
    if (velocity < 1) return 0;
    constexpr float radians = .0174532925199433f;
    const float requestedYaw = speed / std::max(.5f, wheelbase) *
        std::tan(std::clamp(steeringDegrees, -65.0f, 65.0f) * radians);
    const float scrub = std::fabs(requestedYaw - yawDegrees * radians) * velocity;
    const float lateral = std::clamp((std::fabs(lateralSpeed) - .8f) / 4.0f, 0.0f, 1.0f);
    const float understeer = std::clamp((scrub - 3.0f) / 12.0f, 0.0f, 1.0f);
    const float locked = handbrake ? std::clamp((velocity - 2.0f) / 8.0f, 0.0f, 1.0f) : 0;
    const float brakingSlip = braking ? std::clamp((velocity - 16.0f) / 20.0f, 0.0f, .35f) : 0;
    return std::max({lateral, understeer, locked, brakingSlip});
}

inline bool TyreLeavesRoadMark(uint8_t surface) {
    switch(surface) {
    case 2:case 3:case 4:case 8:case 17:case 18:case 19:case 23:case 25:case 33:return false;
    default:return true;
    }
}

inline bool SkidCanJoin(const CVector& previous,
    const CVector& current, float seconds, float speed) {
    const float length = std::hypot(current.x - previous.x, current.y - previous.y);
    return std::isfinite(length) && length >= .06f &&
        length <= std::max(.8f, std::fabs(speed) * std::min(seconds, .1f) * 3 + .4f) &&
        std::fabs(current.z - previous.z) < .65f;
}

inline bool GeneratorMatchesMission(int32_t generatorModel,
    const CVector& generator, float generatorHeading, int32_t missionModel,
    const CVector& mission, float missionHeading, bool headingKnown=true) {
    return generatorModel == missionModel &&
        std::hypot(generator.x - mission.x, generator.y - mission.y) <= .25f &&
        std::fabs(generator.z - mission.z) <= 2 &&
        (!headingKnown || std::fabs(std::remainder(generatorHeading - missionHeading, 360.0f)) <= 5);
}
