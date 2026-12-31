// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/renderer/C2dLights.h"
#include "PickupVisual.h"
#include <algorithm>
#include <cmath>

template<class Environment,class Runtime,class WeaponModels,class MissionName,class Emit>
void VisitAeroPickupLights(bool vcs,const std::vector<CVcsPickupVisual>& nativeVisuals,
    const Environment& environment,const Runtime& runtime,const CVector& camera,float seconds,
    const WeaponModels& weaponModels,MissionName missionName,Emit emit) {
    const auto submit=[&](const CVector& position,const std::array<float,3>& color,float radius) {
        const float dx=position.x-camera.x,dy=position.y-camera.y,dz=position.z-camera.z;
        // # Match the pickup draw range, then let the scene's native point-light ranking choose active slots.
        if(!(radius>0.f)||dx*dx+dy*dy+dz*dz>140.f*140.f||
            std::max({color[0],color[1],color[2]})<=0.f)return;
        CC2dPointLight light;
        light.position=position;light.color=color;light.radius=radius;
        emit(light);
    };
    {
        for(const auto& visual:nativeVisuals) {
            if(!visual.valid)continue;
            if(visual.pointLightRadius>0.f) {
                const auto& p=visual.pointLightPosition;
                submit({p[0],p[1],p[2]},visual.pointLightColor,visual.pointLightRadius);
            }else if(visual.groundGlow.visible){
                const auto& g=visual.groundGlow;
                const float radius=std::max(std::hypot(g.frontX,g.frontY),std::hypot(g.sideX,g.sideY));
                submit({g.position[0],g.position[1],g.position[2]},
                    {g.color[0]/255.f,g.color[1]/255.f,g.color[2]/255.f},radius);
            }
        }
    }
}
