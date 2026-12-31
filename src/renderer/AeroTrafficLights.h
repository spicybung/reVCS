// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "C2dLights.h"
#include "src/control/TrafficLights.h"
#include <array>
#include <cmath>
#include <cstdint>

constexpr uint32_t AeroTrafficModelHash(const char* name) {
    uint32_t crc=0xFFFFFFFFu;
    for(;*name;++name) {
        char character=*name;
        if(character>='a'&&character<='z')character=char(character-'a'+'A');
        crc^=uint8_t(character);
        for(unsigned bit=0;bit<8;++bit)
            crc=(crc>>1)^((crc&1u)?0xEDB88320u:0u);
    }
    return crc;
}

inline unsigned AeroTrafficGroup(float forwardX,float forwardY) {
    float angle=std::atan2(forwardY,forwardX)*57.29577951308232f;
    if(angle<0)angle+=360.0f;
    return ((angle>60.0f&&angle<150.0f)||(angle>240.0f&&angle<330.0f))?1u:2u;
}

inline bool AeroTrafficSlot(unsigned modelKind,unsigned slot,eTrafficLight phase) {
    if(phase==eTrafficLight::Off)return false;
    const unsigned color=phase==eTrafficLight::Red?0u:
        phase==eTrafficLight::Amber?1u:2u;
    if(modelKind==0)return slot==color*2||slot==color*2+1;
    if(modelKind==1)return slot==color||slot==color+3;
    if(modelKind==2)return slot==color;
    return false;
}

template<class Archive,class Visit>
void ForEachAeroTrafficLight(const Archive& archive,const CC2dLightClock& clock,
    const CVector& camera,float wind,bool forcedGreen,Visit visit) {
    // # Match the model-info hashes already attached to decoded 2DFX rows. This avoids four full model-table scans on every rendered frame.
    constexpr std::array<uint32_t,3> models{
        AeroTrafficModelHash("MTraffic1"),AeroTrafficModelHash("MTraffic2"),
        AeroTrafficModelHash("MTraffic4")};
    const auto& effects=archive.leeds2dfxEffects();
    const auto& world=archive.nativeWorld();
    for(const auto& source:archive.leeds2dfxWorldInstances()) {
        if(!source.valid||!source.nativeProcessLights||source.effectIndex>=effects.size()||source.atZ<.96f||
            !C2dSourceVisible(source,world))continue;
        const auto& effect=effects[source.effectIndex];
        if(!effect.valid||!effect.isLight||effect.lightType!=12)continue;
        size_t kind=0;
        while(kind<models.size()&&effect.modelHash!=models[kind])++kind;
        if(kind==models.size())continue;
        const float dx=source.worldX-camera.x,dy=source.worldY-camera.y;
        if(dx*dx+dy*dy>88.0f*88.0f)continue;
        const auto phase=RetailTrafficLightDisplay(AeroTrafficGroup(source.upX,source.upY),
            clock.milliseconds,wind,forcedGreen,clock.vcs);
        if(!AeroTrafficSlot(unsigned(kind),effect.modelEffectIndex,phase))continue;
        CVector position;
        if(!C2dResolveLightPosition(effect,source,world,position))continue;
        CC2dPointLight light;
        light.position=position;light.radius=8.0f;
        const float strength=clock.hour<7||clock.hour>=19?.8f:.18f;
        light.color=phase==eTrafficLight::Green?std::array<float,3>{0.0f,strength,0.0f}:
            phase==eTrafficLight::Amber?std::array<float,3>{strength,strength*.5f,0.0f}:
            std::array<float,3>{strength,0.0f,0.0f};
        light.wetReflection=true;
        visit(light);
    }
}
