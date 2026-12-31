// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/control/RunningScript.h"
#include "src/streaming/World.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <iterator>

inline const char* VcsRadarSpriteName(int32_t sprite) {
    // # SLUS_215.90 radar initialization: 0x110AB8; sprite table: 0x4D3D88.
    static constexpr const char* names[]={
        "",
        "radar_centre",
        "arrow",
        "radar_north",
        "gun",
        "hardware",
        "radar_save",
        "property",
        "spray",
        "phone",
        "radar_bomb",
        "radar_cshop",
        "radar_powerup",
        "mp_base",
        "mp_checkpoint",
        "mp_player",
        "mp_objective",
        "mp_car",
        "mp_tank",
        "mp_carlockup",
        "mp_targetplayer",
        "arrow_00",
        "arrow_01",
        "arrow_02",
        "arrow_03",
        "arrow_04",
        "arrow_05",
        "arrow_06",
        "arrow_07",
        "radar_empire",
        "radar_empire_dam",
        "radar_empire_con",
        "emipreattack01",
        "emipreattack02",
        "emipreattack03",
        "radar_bryan",
        "radar_gonz",
        "radar_lance",
        "radar_louise",
        "radar_marty",
        "radar_phil",
        "radar_reni",
        "radar_diaz",
        "radar_jerry",
        "radar_mendez",
        "radar_umberto",
        "radar_plane",
        "radar_gunshop",
        "radar_usj",
        "radar_rampage",
        "radar_balloon",
        "radar_bcase",
        "radar_mpbomb",
        "radar_boat",
        "radar_heli",
    };
    return sprite>=0&&size_t(sprite)<sizeof(names)/sizeof(names[0])?names[sprite]:"";
}

inline const char* RadarSpriteName(bool vcs,int32_t sprite) {
    return VcsRadarSpriteName(sprite);
}

inline bool MissionRadarTraceDisplayed(const CScriptWorld& world,
    const CScriptWorld::RadarBlip& blip,bool vcs,bool pauseMap) {
    // # VCS 0x1136F4..0x113704: +0x1AD9 is the radar's pause-map flag.
    return (blip.display&2)!=0&&!(pauseMap&&
        (world.playerInStadium||(blip.sprite>=29&&blip.sprite<=31)));
}

inline bool RadarFinitePoint(const CVector& point) {
    return std::isfinite(point.x)&&std::isfinite(point.y)&&std::isfinite(point.z);
}

inline bool MissionBlipEntityExists(const CScriptWorld& world,
    const CScriptWorld::RadarBlip& blip,bool vcs=true) {
    using Entity=CScriptWorld::BlipEntity;
    switch(blip.entity) {
    case Entity::Coordinate:
    case Entity::ContactPoint:return true;
    case Entity::Character:
        if(blip.entityHandle==0)return true;
        {
            const auto found=world.missionCharacters.find(blip.entityHandle);
            return found!=world.missionCharacters.end()&&!found->second.removeFromWorld;
        }
    case Entity::Vehicle:
        {
            const auto found=world.missionVehicles.find(blip.entityHandle);
            return found!=world.missionVehicles.end()&&!found->second.deleted;
        }
    case Entity::Object:
        return std::any_of(world.objects.begin(),world.objects.end(),
            [&](const auto& object){return object.handle==blip.entityHandle;});
    case Entity::Pickup:
        return std::any_of(world.pickups.begin(),world.pickups.end(),
            [&](const auto& pickup){return pickup.handle==blip.entityHandle&&!pickup.removed;});
    }
    return false;
}

inline bool MissionBlipPosition(const CScriptWorld& world,
    const CScriptWorld::RadarBlip& blip,CVector& position,bool vcs=true) {
    using Entity=CScriptWorld::BlipEntity;
    if(!MissionBlipEntityExists(world,blip,vcs))return false;
    if(blip.entity==Entity::Coordinate||blip.entity==Entity::ContactPoint)position={blip.x,blip.y,blip.z};
    else if(blip.entity==Entity::Character) {
        if(blip.entityHandle==0)position={world.x,world.y,world.z};
        else {
            const auto& character=world.missionCharacters.at(blip.entityHandle);
            const auto vehicle=world.missionVehicles.find(character.vehicle);
            if(character.vehicle>=0&&vehicle!=world.missionVehicles.end()&&!vehicle->second.deleted)
                position={vehicle->second.x,vehicle->second.y,vehicle->second.z};
            else position={character.x,character.y,character.z};
        }
    } else if(blip.entity==Entity::Vehicle) {
        const auto& vehicle=world.missionVehicles.at(blip.entityHandle);
        position={vehicle.x,vehicle.y,vehicle.z};
    } else if(blip.entity==Entity::Object) {
        const auto found=std::find_if(world.objects.begin(),world.objects.end(),
            [&](const auto& object){return object.handle==blip.entityHandle;});
        position={found->x,found->y,found->z};
    } else {
        const auto found=std::find_if(world.pickups.begin(),world.pickups.end(),
            [&](const auto& pickup){return pickup.handle==blip.entityHandle;});
        if(found->collected||found->unavailable)return false;
        position={found->x,found->y,found->z};
    }
    return RadarFinitePoint(position);
}

inline void PruneMissionRadarBlips(CScriptWorld& world,bool vcs=true) {
    world.radarBlips.erase(std::remove_if(world.radarBlips.begin(),world.radarBlips.end(),
        [&](const auto& blip){return !MissionBlipEntityExists(world,blip,vcs);}),
        world.radarBlips.end());
}

inline int32_t AllocateMissionBlipHandle(CScriptWorld& world,bool vcs=true) {
    // # VCS 0x110E30, 0x110EA4
    PruneMissionRadarBlips(world,vcs);
    std::array<bool,75> occupied{};
    for(const auto& blip:world.radarBlips) {
        const uint32_t handle=uint32_t(blip.handle);
        const size_t slot=handle&0xffffu;
        if(slot>=occupied.size())continue;
        occupied[slot]=true;
        if(world.radarBlipGenerations[slot]==0)
            world.radarBlipGenerations[slot]=uint16_t(handle>>16);
    }
    for(size_t slot=0;slot<occupied.size();++slot) {
        if(occupied[slot])continue;
        auto& generation=world.radarBlipGenerations[slot];
        generation=generation>0xfffdu?1:uint16_t(generation+1);
        const uint32_t handle=(uint32_t(generation)<<16)|uint32_t(slot);
        world.nextBlipHandle=int32_t(handle);
        return int32_t(handle);
    }
    return -1;
}

inline std::array<uint8_t,4> MissionBlipColor(uint32_t color,bool bright,bool vcs=true) {
    static constexpr std::array<uint8_t,4> brightColors[]={
        {255,72,77,255},{95,160,106,255},{72,77,255,255},{225,225,225,255},
        {255,255,0,255},{255,165,201,255},{30,255,255,255},{110,16,60,255}
    };
    static constexpr std::array<uint8_t,4> dimColors[]={
        {127,0,0,255},{0,127,0,255},{0,0,127,255},{127,127,127,255},
        {127,127,0,255},{110,16,60,255},{0,88,88,255},{110,16,60,255}
    };
    if(color>=std::size(brightColors))
        return {uint8_t(color>>24),uint8_t(color>>16),uint8_t(color>>8),uint8_t(color)};
    return bright?brightColors[color]:dimColors[color];
}

inline uint8_t RadarSpriteAlpha(const CVector& target,
    const CVector& player,uint8_t distanceAlpha) {
    const float angle=std::atan2(target.x-player.x,player.y-target.y)*57.2957763671875f;
    return angle< -170.0f||angle>170.0f?255:distanceAlpha;
}

inline std::array<uint8_t,4> MissionRadarTint(
    const CScriptWorld::RadarBlip& blip,bool vcs,uint8_t spriteAlpha=255) {
    // # DrawCoordBlip uses white sprite pixels except for mp_objective. Native trace glyphs and the objective sprite use HUD opacity, not distance alpha.
    const int objectiveSprite=16;
    if(blip.sprite>0&&blip.sprite!=objectiveSprite)return {255,255,255,spriteAlpha};
    auto color=MissionBlipColor(blip.color,blip.bright,vcs);
    color[3]=255;
    return color;
}

enum class eRadarHeight { Above, Below, Level };

inline float NativeRadarRange(bool inVehicle,float speed,bool frozen=false,float overrideRange=0) {
    // # VCS 0x110F34..0x11105C. Native velocity units are converted from 50 Hz to the host's metres/second.
    if(frozen)return 256.0f;
    if(std::isfinite(overrideRange)&&overrideRange>0)return overrideRange;
    if(!inVehicle||!std::isfinite(speed))return 96.0f;
    const float nativeSpeed=std::fabs(speed)*.02f;
    if(nativeSpeed<.3f)return 96.0f;
    if(nativeSpeed>=.9f)return 256.0f;
    return ((nativeSpeed-.3f)*160.0f)*1.6666667461395264f+96.0f;
}

inline eRadarHeight RadarHeight(float targetZ,float playerZ) {
    if(targetZ-playerZ>2.0f)return eRadarHeight::Above;
    if(targetZ-playerZ< -4.0f)return eRadarHeight::Below;
    return eRadarHeight::Level;
}

struct CRadarProjection {
    float x=0,y=0,distance=0;
    uint8_t alpha=255;
    bool valid=false,visible=false,atEdge=false;
};

inline CRadarProjection ProjectMissionBlip(const CVector& target,
    const CVector& origin,float yaw,float range,bool shortRange,bool pauseMap=false) {
    CRadarProjection result;
    if(!RadarFinitePoint(target)||!RadarFinitePoint(origin)||
        !std::isfinite(yaw)||!std::isfinite(range)||range<=0)return result;
    const float radians=yaw*.01745329251994329577f;
    const float dx=(target.x-origin.x)/range,dy=(target.y-origin.y)/range;
    result.x=std::sin(radians)*dx-std::cos(radians)*dy;
    result.y=-(std::cos(radians)*dx+std::sin(radians)*dy);
    result.distance=std::hypot(result.x,result.y);
    if(!std::isfinite(result.distance))return result;
    result.valid=true;
    // # VCS LimitRadarPoint 0x1145E8 returns the pre-clamp distance. The short-range branch at 0x1117A4 permits the exact one-radius boundary.
    result.visible=pauseMap||!shortRange||result.distance<=1.0f;
    result.atEdge=!pauseMap&&result.distance>1.0f;
    if(result.atEdge) {result.x/=result.distance;result.y/=result.distance;}
    result.alpha=pauseMap?255:VcsRadarDistanceAlpha(result.distance);
    return result;
}

inline CVector RadarMapPlayer(const CScriptWorld& world) {
    const auto& anchor = world.radarMapAnchor;
    const auto& local = world.radarLocalOrigin;
    if (anchor == std::array<float, 3>{}) {
        return {world.x, world.y, world.z};
    }
    if (local == std::array<float, 3>{}) {
        return {anchor[0], anchor[1], anchor[2]};
    }
    return {anchor[0] + world.x - local[0], anchor[1] + world.y - local[1], anchor[2] + world.z - local[2]};
}

inline CVector RadarBlipPoint(const CScriptWorld& world,
    const CScriptWorld::RadarBlip& blip, CVector point, bool pauseMap) {
    const auto& anchor = world.radarMapAnchor;
    if (anchor == std::array<float, 3>{}) {
        return point;
    }
    if (!pauseMap && blip.exterior) {
        point.x -= anchor[0] - world.x;
        point.y -= anchor[1] - world.y;
        point.z -= anchor[2] - world.z;
    } else if (pauseMap && !blip.exterior) {
        const auto& local = world.radarLocalOrigin;
        const bool localOrigin = local != std::array<float, 3>{};
        point.x += anchor[0] - (localOrigin ? local[0] : world.x);
        point.y += anchor[1] - (localOrigin ? local[1] : world.y);
        // # Native 0x111638 subtracts this Z offset, unlike the XY components.
        point.z -= anchor[2] - (localOrigin ? local[2] : world.z);
    }
    return point;
}
