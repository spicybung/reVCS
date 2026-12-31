// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/weapons/WeaponTypes.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

struct CUltraLowBulletTrailVertex {
    CVector position{};
    std::array<uint8_t,4> color{};
};

template<class Emit>
bool VcsUltraLowBulletTrail(const CWeaponTrace& trace,const float* view,Emit emit) {
    if(!view || !std::isfinite(trace.remaining) || !std::isfinite(trace.lifetime) ||
        trace.remaining<=0 || trace.lifetime<=0 || trace.remaining>trace.lifetime+.001f ||
        !std::all_of(view,view+16,[](float x){return std::isfinite(x);}))return false;

    const CVector delta{trace.to.x-trace.from.x,trace.to.y-trace.from.y,trace.to.z-trace.from.z};
    const float length=std::hypot(delta.x,delta.y,delta.z);
    if(!std::isfinite(length)||length<.3f)return false;
    const CVector axis{delta.x/length,delta.y/length,delta.z/length};
    const auto depth=[&](const CVector& p) {
        return -(view[2]*p.x+view[6]*p.y+view[10]*p.z+view[14]);
    };
    const float firstDepth=depth(trace.from),lastDepth=depth(trace.to);
    if(!std::isfinite(firstDepth)||!std::isfinite(lastDepth)||std::max(firstDepth,lastDepth)<.55f)return false;

    const float age=std::clamp(1.f-trace.remaining/trace.lifetime,0.f,1.f);
    const float spacing=std::min(.4f,length*.30f);
    const float wake=std::min(6.4f,length*.85f);
    // # Keep the rings fixed where the bullet passed. The wave front travels down the segment and the back dissipates, including after impact.
    const float leading=std::min(2.1f,length*.44f)+age*(length+wake);
    const float start=std::max(0.f,leading-wake),finish=std::min(length,leading);
    if(!std::isfinite(leading)||start>=finish)return false;
    const float firstRing=std::ceil(start/spacing-.5f);
    const float firstStation=(firstRing+.5f)*spacing;

    const float horizontal=std::hypot(axis.x,axis.y);
    CVector side{};
    if(horizontal>.1f)side={-axis.y/horizontal,axis.x/horizontal,0};
    else {
        const float yz=std::hypot(axis.y,axis.z);
        side={0,-axis.z/yz,axis.y/yz};
    }
    const CVector up{axis.y*side.z-axis.z*side.y,axis.z*side.x-axis.x*side.z,
        axis.x*side.y-axis.y*side.x};
    constexpr float c=.8660254f;
    constexpr std::array<std::array<float,2>,13> circle{{
        {1,0},{c,.5f},{.5f,c},{0,1},{-.5f,c},{-c,.5f},{-1,0},
        {-c,-.5f},{-.5f,-c},{0,-1},{.5f,-c},{c,-.5f},{1,0}
    }};
    constexpr std::array<float,4> bandRadius{.72f,.88f,1.03f,1.20f};
    constexpr std::array<std::array<uint8_t,4>,4> colors{{
        {31,36,42,0},{31,36,42,96},{222,231,236,124},{222,231,236,0}
    }};
    bool drew=false;
    for(unsigned ring=0;ring<17;++ring) {
        const float station=firstStation+float(ring)*spacing;
        if(station>=finish)break;
        const float passage=std::clamp((leading-station)/wake,0.f,1.f);
        const float cameraDepth=firstDepth+(lastDepth-firstDepth)*(station/length);
        const float cameraFade=std::clamp((cameraDepth-.55f)*4.f,0.f,1.f)*
            std::clamp((100.f-cameraDepth)/36.f,0.f,1.f);
        const float taper=std::min({1.f,station/(spacing*1.8f),(length-station)/(spacing*1.8f)});
        const float strength=std::min(1.f,passage*9.f)*(1.f-passage)*
            (1.f-age*age)*std::clamp(taper,0.f,1.f)*cameraFade;
        if(strength<.012f)continue;
        const float radius=(.062f+.158f*std::sqrt(passage))*(.64f+.36f*taper);
        const float phase=std::fmod(firstRing+float(ring),19.f)*2.39996f+passage*.9f;
        const float cp=std::cos(phase),sp=std::sin(phase);
        const CVector center{trace.from.x+axis.x*station,trace.from.y+axis.y*station,
            trace.from.z+axis.z*station};
        std::array<CUltraLowBulletTrailVertex,4> previous{},current{};
        for(size_t sector=0;sector<circle.size();++sector) {
            const float cosine=circle[sector][0]*cp-circle[sector][1]*sp;
            const float sine=circle[sector][1]*cp+circle[sector][0]*sp;
            const CVector radial{side.x*cosine+up.x*sine,side.y*cosine+up.y*sine,
                side.z*cosine+up.z*sine};
            const float turn=float(sector)/float(circle.size()-1);
            const float seam=std::min({1.f,turn*12.f,(1.f-turn)*12.f});
            const float fade=strength*seam;
            for(size_t band=0;band<current.size();++band) {
                // # The shallow helix gives even a side-on wave a visible edge.
                const float r=radius*bandRadius[band];
                const float along=std::clamp(spacing*.24f*(turn-.5f)+spacing*.10f*sine+
                    (r-radius)*.6f,-station,length-station);
                auto& v=current[band];
                v.position={center.x+radial.x*r+axis.x*along,center.y+radial.y*r+axis.y*along,
                    center.z+radial.z*r+axis.z*along};
                v.color=colors[band];
                v.color[3]=uint8_t(float(colors[band][3])*fade);
            }
            if(sector)for(size_t band=0;band+1<current.size();++band) {
                emit(previous[band]);emit(current[band]);emit(current[band+1]);
                emit(previous[band]);emit(current[band+1]);emit(previous[band+1]);
            }
            previous=current;
        }
        drew=true;
    }
    return drew;
}
