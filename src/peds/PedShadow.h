// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/events/halloween/HalloweenAppearance.h"
#include "src/renderer/ActorShadow.h"
#include <algorithm>
#include <cmath>

inline float RetailPedShadowStrength(float distance, float strength) {
    if(!std::isfinite(distance)||distance<0||distance>=13.0f||!std::isfinite(strength)||strength<=0)return 0;
    const float fade=distance<6.5f?1.0f:1.0f-(distance-6.5f)*0.1538461595773697f;
    return float(int(std::clamp(strength,0.0f,255.0f)*fade));
}

struct CPedShadowBasis {
    std::array<float,2> front{0,.5f},side{.5f,0},displacement{};
};

inline CPedShadowBasis PedShadowBasis(const std::array<float,3>& sunlight) {
    CPedShadowBasis result;
    const float horizontal=std::hypot(sunlight[0],sunlight[1]);
    if(!std::isfinite(horizontal)||horizontal<1e-6f)return result;
    const float halfUnit=.5f/horizontal;
    result.front={-sunlight[0]*(horizontal+1)*halfUnit,-sunlight[1]*(horizontal+1)*halfUnit};
    result.side={-sunlight[1]*halfUnit,sunlight[0]*halfUnit};
    result.displacement={-sunlight[0]*.5f,-sunlight[1]*.5f};
    return result;
}

inline void SetPedShadowBasis(CActorShadow& shadow,
    const CPedShadowBasis& basis) {
    shadow.position[0]+=basis.displacement[0];shadow.position[1]+=basis.displacement[1];
    shadow.position[2]+=1.0f;
    shadow.front=basis.front;shadow.side=basis.side;shadow.nativeAxes=true;
    shadow.halfWidth=std::hypot(basis.side[0],basis.side[1]);
    shadow.halfLength=std::hypot(basis.front[0],basis.front[1]);
    shadow.maximumDrop=4.0f;
}

template<class Draw>
void VisitPedActorShadows(const CGame& runtime,
    const CScriptWorld& world,
    const std::vector<CTrafficActor>& actors,
    const CVector& player,float playerHeading,
    const CVector& eye,float shadowStrength,const Draw& draw,
    const std::array<float,3>& sunlight={0,-1,0},bool ambientPedestriansVisible=true) {
    if(!std::isfinite(shadowStrength)||shadowStrength<=0)return;
    const auto basis=PedShadowBasis(sunlight);
    const auto visit=[&](const CVector& position,float heading,uint8_t alpha) {
        if(!alpha||!std::isfinite(heading)||!std::isfinite(position.x)||
            !std::isfinite(position.y)||!std::isfinite(position.z)||
            !std::isfinite(eye.x)||!std::isfinite(eye.y))return;
        const float distance=std::hypot(position.x-eye.x,position.y-eye.y);
        const float intensity=RetailPedShadowStrength(distance,shadowStrength);
        if(intensity<=0)return;
        if(world.sphereOnScreen&&!world.sphereOnScreen({position.x,position.y,position.z+1.0f},3.0f))return;
        CActorShadow shadow;
        shadow.position={position.x,position.y,position.z};
        shadow.heading=heading;shadow.halfWidth=.6f;shadow.halfLength=.6f;
        shadow.opacity=std::clamp(intensity/255.0f,0.0f,1.0f)*alpha/255.0f;
        shadow.texture="shad_ped";
        SetPedShadowBasis(shadow,basis);
        draw(shadow);
    };
    if(world.playerVisible&&runtime.occupiedVehicle<0&&!runtime.playerWater.active)
        visit(player,playerHeading,world.playerRenderAlpha);
    if(ambientPedestriansVisible) {
        const size_t count=std::min(actors.size(),runtime.pedestrians.size());
        for(size_t index=0;index<count;++index) {
            const auto& ped=runtime.pedestrians[index];
            if(CheatHideAmbientPed(runtime,ped))continue;
            if(ped.scriptHandle>=0||ped.serviceVehicleIdentity||ped.water.active||ped.bloodBurst)continue;
            visit(actors[index].position,actors[index].yaw,PedAppearanceAlpha(ped));
        }
    }
    for(const auto& item:world.missionCharacters) {
        // # The player is rendered separately and is not an extra pedestrian.
        if(item.first==(0))continue;
        const auto& ped=item.second;
        if(!ped.visible||ped.removeFromWorld||ped.vehicle>=0||ped.attached)continue;
        const auto physical=runtime.missionCombat.find(item.first);
        if(physical!=runtime.missionCombat.end()&&physical->second.bloodBurst)continue;
        visit({ped.x,ped.y,ped.z},ped.heading,ped.renderAlpha);
    }
}
