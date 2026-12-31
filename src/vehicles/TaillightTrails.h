// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/RunningScript.h"
#include "VehicleLights.h"
#include <vector>

class CTaillightTrails {
public:
    using Point=std::array<float,3>;
    static constexpr float lifetime=.22f;
    struct Segment {
        Point from,to;
        float start,end;
        unsigned side;
        float fromStrength,toStrength;
    };

private:
    struct Track {
        uint64_t identity=0;
        uint32_t model=0;
        int32_t script=-1;
        uint16_t seed=0;
        CVector origin{};
        float yaw=0,time=0;
        unsigned lamps=0;
        float strength=0.f;
        std::array<Point,2> anchors{};
        std::vector<Segment> segments;
    };
    std::vector<Track> tracks;

    static bool eligible(const CGame& runtime,size_t slot,const CVehicle& car) {
        if(car.coopControlled||(runtime.occupiedVehicle>=0&&slot==size_t(runtime.occupiedVehicle)&&
            runtime.playerVehicleSeat<0))return true;
        const auto* world=runtime.missionEnvironment;
        if(!world||car.scriptHandle<0)return false;
        if(world->remoteVehicle==car.scriptHandle)return true;
        const auto found=world->missionVehicles.find(car.scriptHandle);
        if(found==world->missionVehicles.end())return false;
        const auto& state=found->second;
        if(!state.persistent||!state.alive||state.deleted||state.ambientOrigin||
            state.spawnedSlot<0||size_t(state.spawnedSlot)!=slot||
            !world->activeMissionScriptName||world->activeMissionScriptName().empty())return false;
        if(state.convoy||(state.aiActive&&state.aiTargetVehicle>=0))return true;
        using Entity=CScriptWorld::BlipEntity;
        return std::any_of(world->radarBlips.begin(),world->radarBlips.end(),[&](const auto& blip) {
            if(!blip.display)return false;
            return (blip.entity==Entity::Vehicle&&blip.entityHandle==car.scriptHandle)||
                (blip.entity==Entity::Character&&state.driver>=2&&blip.entityHandle==state.driver);
        });
    }

    static bool night(float clock,const CVehicle& car) {
        if(!std::isfinite(clock)||clock<0||clock>=24)return false;
        const auto& model=car.nativeDefinition;
        const auto hour=unsigned(clock);
        const auto minute=std::min(59u,unsigned((clock-hour)*60+.0001f));
        return VcsVehicleLampsRequired(hour,minute,uint8_t(car.routeSeed),0,0,model.motorcycle());
    }

public:
    const std::vector<Segment>& sample(const CGame& runtime,size_t slot,
        const CVehicle& car,const CTrafficActor& actor,
        const CVehicleLightFrame& lights,bool psp=false) {
        static const std::vector<Segment> empty;
        if(!psp&&!runtime.extendedAndSaFeatures) {
            if(!tracks.empty())tracks.clear();
            return empty;
        }
        if(slot==SIZE_MAX)slot=runtime.vehicles.size();
        if(slot>runtime.vehicles.size())return empty;
        const auto& model=car.nativeDefinition;
        const auto& p=actor.position;
        const float now=runtime.elapsed;
        if(!lights.redTails||(!psp&&!night(runtime.clockHour,car))||model.domain!=eVehicleDomain::Road||
            (model.nativeType!=0&&!model.motorcycle())||!VehicleLampOperational(car)||
            (!psp&&!eligible(runtime,slot,car))||actor.water||!car.visible||!car.clumpVisible||!car.renderAlpha||!std::isfinite(now)||
            !std::isfinite(actor.yaw)||!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)) {
            if(slot<tracks.size())tracks[slot]={};
            return empty;
        }
        if(slot>=tracks.size())tracks.resize(slot+1);
        auto& track=tracks[slot];
        auto& segments=track.segments;
        const float dt=now-track.time;
        const float distance=std::hypot(p.x-track.origin.x,p.y-track.origin.y);
        const float angle=std::abs(std::remainder(actor.yaw-track.yaw,360.f));
        const bool same=track.lamps&&track.identity==car.roadSkidIdentity&&track.seed==car.routeSeed&&
            track.script==car.scriptHandle&&track.model==model.modelId;
        if(!same||dt<0||dt>.16f||distance>90*dt+.12f||std::abs(p.z-track.origin.z)>30*dt+.25f||angle>50) {
            segments.clear();
        } else {
            segments.erase(std::remove_if(segments.begin(),segments.end(),[&](const Segment& segment) {
                return now-segment.end>=(psp?.095f:lifetime)||!(lights.redTails&(1u<<segment.side));
            }),segments.end());
            // # Capture only the arc of a moving turn. Straightening leaves it to fade in place.
            if(dt>0&&distance>dt&&(psp?distance>3.f*dt:angle>5.f*dt)) {
                for(unsigned side=0;side<2;++side) {
                    if(!(lights.redTails&track.lamps&(1u<<side)))continue;
                    segments.push_back({track.anchors[side],lights.tailPosition[side],track.time,now,side,
                        track.strength,lights.tailTrailStrength});
                }
            }
        }
        track.identity=car.roadSkidIdentity;
        track.model=model.modelId;
        track.script=car.scriptHandle;
        track.seed=car.routeSeed;
        track.origin=p;
        track.yaw=actor.yaw;
        track.time=now;
        track.lamps=lights.redTails;
        track.strength=lights.tailTrailStrength;
        track.anchors=lights.tailPosition;
        return segments;
    }
};
