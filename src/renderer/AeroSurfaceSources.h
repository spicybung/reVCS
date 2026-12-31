// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "AeroMaterialLights.h"
#include "AeroVehicleLamps.h"
#include "C2dLights.h"

inline CC2dPointLight AeroSurfaceEmission(const CPs2PointLight& source,bool wet) {
    CC2dPointLight light;
    light.position={source.position[0],source.position[1],source.position[2]};
    light.color=source.color;light.radius=source.radius;
    light.direction=source.direction;light.directional=source.type==1;
    light.muzzleFlash=source.muzzleFlash;light.emergencySiren=source.emergencySiren;
    light.wetReflection=wet;
    return light;
}

inline CC2dPointLight AeroCrownEmission(const CPs2PointLight& source) {
    auto light=AeroSurfaceEmission(source,false);
    light.playerFlame=true;
    return light;
}

inline void AddVehicleSurfaceLights(std::vector<CC2dPointLight>& sources,
    const CAeroVehicleLampSet& lamps) {
    for(unsigned i=0;i<lamps.count;++i) {
        const auto& lamp=lamps.lamps[i];
        CC2dPointLight light;
        light.position={lamp.position[0],lamp.position[1],lamp.position[2]};
        light.color=lamp.color;
        for(auto& value:light.color)value*=lamp.intensity;
        light.radius=lamp.range;
        light.wetReflection=true;
        if(i<lamps.frontCount) {
            light.headlamp=true;light.directional=true;light.direction=lamp.direction;
            light.coneCosine=1.0f/std::hypot(1.0f,lamp.halfAngleTan);
        }
        sources.push_back(light);
    }
}

inline void ShapeAeroSurfaceFixture(CC2dPointLight& light) {
    if(!light.billboardLamp)return;
    light.direction={0,0,-1};light.directional=true;light.coneCosine=.8f;
}

inline void RankAeroSurfaceLights(std::vector<CC2dPointLight>& lights,
    const CVector& eye,size_t ranked) {
    const auto score=[&](const CC2dPointLight& light) {
        const float dx=light.position.x-eye.x,dy=light.position.y-eye.y,dz=light.position.z-eye.z;
        const float distance=dx*dx+dy*dy+dz*dz,r=light.radius*light.radius;
        const float luminance=.299f*light.color[0]+.587f*light.color[1]+.114f*light.color[2];
        const float priority=light.muzzleFlash&&distance<225?100.f:
            light.playerFlame&&distance<144?60.f:light.emergencySiren&&distance<225?15.f:0.f;
        return priority+luminance*r/std::max(.000001f,std::max(.16f*r,distance));
    };
    std::array<float,2> bestHeadlights{-1,-1};
    for(const auto& light:lights)if(light.headlamp) {
        const float value=score(light);
        if(value>bestHeadlights[0]){bestHeadlights[1]=bestHeadlights[0];bestHeadlights[0]=value;}
        else if(value>bestHeadlights[1])bestHeadlights[1]=value;
    }
    std::partial_sort(lights.begin(),lights.begin()+std::min(ranked,lights.size()),lights.end(),
        [&](const auto& a,const auto& b) {
            const float sa=score(a),sb=score(b);
            const bool headA=a.headlamp&&sa>=bestHeadlights[1],headB=b.headlamp&&sb>=bestHeadlights[1];
            return headA!=headB?headA:sa>sb;
        });
}

inline CAeroMaterialLights AeroMaterialLightFrame(const std::vector<CC2dPointLight>& lights,
    size_t maximum,const float* view) {
    CAeroMaterialLights frame;
    const float scale=std::hypot(view[0],view[1],view[2]);
    if(!std::isfinite(scale)||scale<=.00001f)return frame;
    frame.count=unsigned(std::min({lights.size(),maximum,size_t(frame.Maximum)}));
    for(unsigned i=0;i<frame.count;++i) {
        const auto& source=lights[i];
        auto& position=frame.positionsAndRadii[i];
        auto& direction=frame.directionsAndWet[i];
        for(unsigned axis=0;axis<3;++axis) {
            position[axis]=view[axis]*source.position.x+view[4+axis]*source.position.y+
                view[8+axis]*source.position.z+view[12+axis];
            direction[axis]=view[axis]*source.direction[0]+view[4+axis]*source.direction[1]+view[8+axis]*source.direction[2];
        }
        const float length=std::hypot(direction[0],direction[1],direction[2]);
        float cutoff=-1;
        if(source.directional&&std::isfinite(length)&&length>.00001f) {
            for(unsigned axis=0;axis<3;++axis)direction[axis]/=length;
            cutoff=source.coneCosine;
        }
        position[3]=source.radius*scale;
        direction[3]=source.wetReflection?1.0f:0.0f;
        frame.colorsAndCutoffs[i]={source.color[0],source.color[1],source.color[2],cutoff};
    }
    return frame;
}
