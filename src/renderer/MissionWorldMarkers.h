// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Radar.h"
#include "src/control/MissionVehicleTransform.h"
#include <algorithm>
#include <array>
#include <cmath>

struct CMissionWorldMarker {
    int32_t handle=0;
    uint8_t type=1;
    std::array<float,3> position{};
    float size=1;
    std::array<uint8_t,4> color{255,255,255,255};
    uint32_t createdAt=0;
};

inline size_t MissionMarkerVehicleSlot(const CScriptWorld& world,
    const CGame& runtime,const std::vector<CTrafficActor>& cars,
    int32_t handle) {
    const auto scripted=world.missionVehicles.find(handle);
    if(scripted==world.missionVehicles.end()||scripted->second.deleted)return SIZE_MAX;
    const size_t count=std::min(cars.size(),runtime.vehicles.size());
    const int32_t slot=scripted->second.spawnedSlot;
    if(slot>=0&&size_t(slot)<count&&runtime.vehicles[size_t(slot)].scriptHandle==handle)
        return size_t(slot);
    for(size_t index=0;index<count;++index)
        if(runtime.vehicles[index].scriptHandle==handle)return index;
    return SIZE_MAX;
}

inline bool MissionMarkerVehicleOrigin(const CScriptWorld& world,
    const CGame& runtime,const std::vector<CTrafficActor>& cars,
    size_t slot,CVector& position,float& collisionTop) {
    if(slot>=cars.size()||slot>=runtime.vehicles.size())return false;
    const auto& vehicle=runtime.vehicles[slot];
    const auto& actor=cars[slot];
    const auto& definition=vehicle.nativeDefinition;
    if(!definition.collision||!std::isfinite(definition.collision->maximum.z))return false;
    const auto scripted=world.missionVehicles.find(vehicle.scriptHandle);
    const auto frame=vehicle.craneCarried?vehicle.craneFrame:
        scripted!=world.missionVehicles.end()?
            MissionVehicleWorldMatrix(vehicle,actor,scripted->second):
            VehicleMatrixProduct(VehicleMeshFrame(definition,
                {actor.position.x,actor.position.y,actor.position.z},actor.yaw,
                definition.previewMinimumZ,vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,
                vehicle.bodyPitch+vehicle.roadPitch,actor.water),definition.previewRoot);
    position={frame[12],frame[13],frame[14]};
    collisionTop=definition.collision->maximum.z;
    return RadarFinitePoint(position);
}

inline std::array<uint8_t,4> MissionWorldArrowColor(
    const CScriptWorld::RadarBlip& blip) {
    if(blip.color==0)return {255,72,77,255};
    if(blip.entity==CScriptWorld::BlipEntity::Object&&blip.color!=2)
        return {128,255,128,255};
    return {72,77,255,255};
}

inline bool ResolveMissionWorldMarker(const CScriptWorld& world,
    const CGame& runtime,const CWorld& native,
    const std::vector<CTrafficActor>& cars,const CVector& player,
    const CScriptWorld::RadarBlip& blip,bool vcs,CMissionWorldMarker& marker) {
    using Entity=CScriptWorld::BlipEntity;
    // # Both games distinguish MARKER_ONLY(1) and BOTH(3) from RADAR_ONLY(2).
    if((blip.display!=1&&blip.display!=3)||
        !MissionBlipEntityExists(world,blip,vcs))return false;
    marker={};
    marker.handle=blip.handle;
    marker.color=MissionWorldArrowColor(blip);
    CVector position{};
    float collisionTop=0;
    switch(blip.entity) {
    case Entity::Vehicle: {
        const size_t slot=MissionMarkerVehicleSlot(world,runtime,cars,blip.entityHandle);
        if(!MissionMarkerVehicleOrigin(world,runtime,cars,slot,position,collisionTop))return false;
        position.z+=1.2f*collisionTop+2.5f;
        marker.size=2.5f;
        break;
    }
    case Entity::Character: {
        size_t vehicleSlot=SIZE_MAX;
        const bool playerBlip=blip.entityHandle==0;
        if(playerBlip) {
            position=player;
            if(runtime.occupiedVehicle>=0)vehicleSlot=size_t(runtime.occupiedVehicle);
        } else {
            const auto& character=world.missionCharacters.at(blip.entityHandle);
            position={character.x,character.y,character.z};
            if(character.vehicle>=0) {
                vehicleSlot=MissionMarkerVehicleSlot(world,runtime,cars,character.vehicle);
                if(vehicleSlot==SIZE_MAX)return false;
            }
        }
        if(vehicleSlot!=SIZE_MAX) {
            if(!MissionMarkerVehicleOrigin(world,runtime,cars,vehicleSlot,position,collisionTop))return false;
        } else {
            std::array<float,16> frame{};
            const int32_t characterHandle=playerBlip?(0):blip.entityHandle;
            if(!playerBlip&&world.characterWorldMatrix&&world.characterWorldMatrix(characterHandle,frame))
                position={frame[12],frame[13],frame[14]};
            else {
                float offset=0;
                if(!world.characterOriginOffset||!world.characterOriginOffset(characterHandle,offset)||
                    !std::isfinite(offset))return false;
                position.z+=offset;
            }
        }
        position.z+=vehicleSlot!=SIZE_MAX?1.2f*collisionTop+1.5f:2.5f;
        marker.size=1.5f;
        break;
    }
    case Entity::Object: {
        const auto object=std::find_if(world.objects.begin(),world.objects.end(),
            [&](const auto& value){return value.handle==blip.entityHandle;});
        const int32_t model=object->model<0&&world.resolveObjectModel?
            world.resolveObjectModel(object->model):object->model;
        const auto collision=native.collisionModels.find(uint32_t(model));
        if(collision==native.collisionModels.end()||
            !std::isfinite(collision->second.maximum.z))return false;
        position={object->x,object->y,object->z+collision->second.maximum.z+(1.5f)};
        marker.size=1.0f;
        break;
    }
    case Entity::ContactPoint:
        if(world.missionFlagSet&&world.missionFlagSet())return false;
        position={blip.x,blip.y,blip.z};
        marker.type=6u;
        marker.size=2.0f;
        marker.color=std::array<uint8_t,4>{237,130,180,228};
        break;
    case Entity::Coordinate:
    case Entity::Pickup:
        return false;
    }
    if(!RadarFinitePoint(position))return false;
    marker.position={position.x,position.y,position.z};
    return true;
}

template<class DrawMarker>
void VisitMissionWorldMarkers(const CScriptWorld& world,
    const CGame& runtime,const CWorld& native,
    const std::vector<CTrafficActor>& cars,const CVector& player,
    bool vcs,const DrawMarker& drawMarker) {
    if(world.cutscene.playing||world.widescreen)return;
    for(const auto& blip:world.radarBlips) {
        CMissionWorldMarker marker;
        if(ResolveMissionWorldMarker(world,runtime,native,cars,player,blip,vcs,marker))
            drawMarker(marker);
    }
}
