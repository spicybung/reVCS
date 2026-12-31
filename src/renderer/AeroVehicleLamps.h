// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "AeroVehicleLamp.h"
#include "src/vehicles/VehicleLights.h"

struct CAeroVehicleLampSet {
    std::array<CAeroVehicleVolumeLamp,4> lamps{};
    unsigned frontCount=0,count=0;
};

inline CAeroVehicleLampSet VcsAeroVehicleLamps(const CVehicleDefinition& definition,
    const VehicleMatrix& frame,const CVehicleLampState& state) {
    CAeroVehicleLampSet result;
    if(definition.domain!=eVehicleDomain::Road||!definition.hasNativeDummies||
        !std::all_of(frame.begin(),frame.end(),[](float v){return std::isfinite(v);}))return result;
    const float length=std::hypot(frame[4],frame[5],frame[6]);
    if(length<=.0001f)return result;
    const bool headlights=state.headlights&&state.engine;
    const bool motorcycle=definition.twoWheels();
    const float brake=state.brakeLevel(),reverse=state.reverseLevel(motorcycle);
    const float tailActivity=headlights?1.f:std::max(brake,reverse);
    const bool xenon=definition.vcsModelLayout?(definition.handlingFlags&0x400000u)!=0:(definition.modelFlags&0x8000u)!=0;
    for(unsigned rear=0;rear<2;++rear) {
        if(rear?tailActivity<=0.f:!headlights)continue;
        const auto& dummy=definition.dummyPositions[rear];
        if(!std::all_of(dummy.begin(),dummy.end(),[](float v){return std::isfinite(v);})||
            std::all_of(dummy.begin(),dummy.end(),[](float v){return v==0.0f;}))continue;
        for(unsigned side=0;side<(motorcycle?1u:2u);++side) {
            if(state.damage[rear*2+side])continue;
            auto local=dummy;
            if(!motorcycle)local[0]=side?dummy[0]:-dummy[0];
            const auto position=VehicleTransformPoint(frame,local);
            auto& lamp=result.lamps[result.count++];
            for(unsigned axis=0;axis<3;++axis) {
                lamp.direction[axis]=(rear?-1.0f:1.0f)*frame[4+axis]/length;
                lamp.position[axis]=position[axis]+.12f*lamp.direction[axis];
            }
            const float white=reverse*(1.f-brake);
            lamp.color=rear?std::array<float,3>{1.f,.025f+.975f*white,.008f+.992f*white}:
                xenon?std::array<float,3>{.75f,.75f,1.0f}:std::array<float,3>{1.0f,.92f,.78f};
            lamp.range=rear?6.0f:20.0f;
            lamp.halfAngleTan=rear?.9f:.42f;
            lamp.intensity=rear?(1.f+brake)*tailActivity:3.f;
            if(!rear)++result.frontCount;
        }
    }
    return result;
}

template<class Actors,class Visit>
inline void VisitAeroVehicleLamps(const CGame& runtime,const Actors& actors,
    const CVector& eye,float trafficDensity,float range,Visit visit) {
    const size_t count=std::min(runtime.vehicles.size(),actors.size());
    for(size_t index=0;index<count;++index) {
        const auto& vehicle=runtime.vehicles[index];
        const auto& actor=actors[index];
        if(actor.water||!vehicle.visible||!vehicle.clumpVisible||!vehicle.renderAlpha||vehicle.health<=0||
            vehicle.charred||CheatHideVehicle(runtime,vehicle,index))continue;
        if(trafficDensity<=0&&vehicle.scriptHandle<0&&vehicle.generator<0&&vehicle.savedGarage<0&&
            !vehicle.coopControlled&&int(index)!=runtime.occupiedVehicle)continue;
        const auto& definition=vehicle.nativeDefinition;
        if(definition.domain!=eVehicleDomain::Road||!definition.hasNativeDummies)continue;
        const float dx=actor.position.x-eye.x,dy=actor.position.y-eye.y,dz=actor.position.z-eye.z;
        const float distanceSquared=dx*dx+dy*dy+dz*dz;
        if(!(distanceSquared<range*range))continue;
        const auto state=VehicleLampState(runtime,vehicle,index,0.0f);
        if(!(state.headlights&&state.engine)&&!state.braking&&!state.reversing)continue;
        const auto mesh=VehicleRenderFrame(definition,
            {actor.position.x,actor.position.y,actor.position.z},actor.yaw,definition.previewMinimumZ,
            vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
            false,vehicle.craneCarried?&vehicle.craneFrame:nullptr,vehicle.bikeVisualLean);
        const auto lamps=VcsAeroVehicleLamps(definition,VehicleMatrixProduct(mesh,definition.previewRoot),state);
        if(lamps.count)visit(index,distanceSquared,lamps);
    }
}

template<class Selection>
inline void SubmitAeroVehicleLamps(Selection& selection,const CAeroVehicleLampSet& set,
    const std::array<float,3>& camera,bool frontAlreadyShadowed=false) {
    if(frontAlreadyShadowed)return;
    for(unsigned index=0;index<set.frontCount;++index) {
        const auto& lamp=set.lamps[index];
        auto color=lamp.color;
        for(auto& channel:color)channel*=lamp.intensity;
        selection.addCone(lamp.position,color,lamp.range,camera,lamp.direction,lamp.halfAngleTan,true);
    }
}

// # Hold the nearest shadow candidate until the shadow pass reports success. Everything else can enter the depth-tested scattering pass immediately.
template<class Actors,class Selection,class MaterialVisit>
inline CAeroVehicleLampSet CollectAeroVehicleVolumes(const CGame& runtime,
    const Actors& actors,const CVector& eye,float trafficDensity,bool ultraHigh,
    bool allowShadowMaps,Selection& selection,MaterialVisit materialVisit) {
    const std::array<float,3> camera{eye.x,eye.y,eye.z};
    CAeroVehicleLampSet nearest;
    float nearestSquared=35.0f*35.0f;
    VisitAeroVehicleLamps(runtime,actors,eye,trafficDensity,120.0f,
            [&](size_t,float distanceSquared,const CAeroVehicleLampSet& lamps) {
                materialVisit(lamps);
                if(allowShadowMaps&&distanceSquared<nearestSquared&&lamps.frontCount) {
                    if(ultraHigh)SubmitAeroVehicleLamps(selection,nearest,camera);
                    nearest=lamps;
                    nearest.count=nearest.frontCount;
                    nearestSquared=distanceSquared;
                } else if(ultraHigh) {
                    SubmitAeroVehicleLamps(selection,lamps,camera);
                }
            });
    return nearest;
}
