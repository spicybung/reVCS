// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "AeroVolumeLight.h"
#include "src/weapons/WeaponVisuals.h"

inline void SubmitTraceVolumes(CAeroLocalVolumeSelection& volumes,
    const std::vector<CWeaponTrace>& traces,const std::array<float,3>& eye,bool blueRider=false) {
    for(const auto& trace:traces) {
        if(!std::isfinite(trace.remaining)||!std::isfinite(trace.lifetime)||
            trace.remaining<=0||trace.lifetime<=0||trace.remaining>trace.lifetime+.001f)continue;
        auto start=trace.from,end=trace.to;
        float intensity=std::min(1.0f,trace.remaining/trace.lifetime);
        float radius=.115f;
        {
            if(!std::isfinite(trace.radiusScale)||trace.radiusScale<=0)continue;
            radius*=std::clamp(.65f+.50f*trace.radiusScale,.65f,1.5f);
            intensity*=float(trace.opacity)/220.0f;
        }
        const float dx=end.x-start.x,dy=end.y-start.y,dz=end.z-start.z;
        const float length=std::hypot(dx,dy,dz);
        if(!std::isfinite(length)||length<.01f)continue;
        CAeroLocalVolumeLight glow;
        glow.position={start.x,start.y,start.z};
        glow.direction={dx/length,dy/length,dz/length};
        glow.radius=radius*(1.0f+.35f*(1.0f-intensity));
        glow.traceLength=length;
        glow.color={1.5f*intensity,.69f*intensity,.16f*intensity};
        if(blueRider&&trace.riderFire)std::swap(glow.color[0],glow.color[2]);
        volumes.addTransient(glow,eye);
    }
}

inline void SubmitFlashVolume(CAeroLocalVolumeSelection& volumes,
    const std::array<float,3>& position,const std::array<float,3>& color,const std::array<float,3>& eye) {
    // # Surface illumination already fades with the particle. Use that same envelope for a shorter, more intense volume at the animated muzzle.
    CAeroLocalVolumeLight flash;
    flash.position=position;
    flash.radius=.85f;
    flash.color={22.0f*color[0],19.0f*color[1],15.0f*color[2]};
    volumes.addTransient(flash,eye);
}
