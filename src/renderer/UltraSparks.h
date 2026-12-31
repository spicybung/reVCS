// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/weapons/WeaponTypes.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace VcsUltraSparks {
using Point=CVector;
struct Streak {
    Point center{},tail{},side{},nose{};
    float heat=0,opacity=0;
};

inline Streak project(const CParticle& p,Point right,Point up,float pixelSize) {
    Streak result;
    const auto& v=p.velocity;
    const float x=v.x*right.x+v.y*right.y+v.z*right.z;
    const float y=v.x*up.x+v.y*up.y+v.z*up.z;
    const float speed=std::hypot(x,y);
    if(!std::isfinite(speed)||!std::isfinite(pixelSize)||!std::isfinite(p.size)||p.size<=0||
        !std::isfinite(p.lifetime)||!std::isfinite(p.remaining)||p.lifetime<=0||p.remaining<=0)return result;
    const float life=std::min(1.f,p.remaining/p.lifetime);
    const float age=std::max(0.f,p.lifetime-p.remaining);
    const float radius=std::max(std::clamp(p.size*.16f,.003f,.021f),std::clamp(pixelSize*.65f,0.f,.027f));
    const float c=speed>.0001f?x/speed:1.f,s=speed>.0001f?y/speed:0.f;
    const Point axis{right.x*c+up.x*s,right.y*c+up.y*s,right.z*c+up.z*s};
    result.side={radius*(up.x*c-right.x*s),radius*(up.y*c-right.y*s),radius*(up.z*c-right.z*s)};
    result.nose={axis.x*radius,axis.y*radius,axis.z*radius};
    const float exposure=std::min(age,1.f/48.f);
    const float length=std::clamp(speed*exposure,radius,.65f);
    result.tail={-axis.x*length,-axis.y*length,-axis.z*length};
    result.center=p.position;
    result.heat=life*life;
    const auto& native=p.nativePresentation;
    const float intensity=native.enabled?native.alpha*float(native.intensity)/(255.f*255.f):1.f;
    result.opacity=intensity*std::min(1.f,life*5.f)*(.35f+.65f*life);
    return result;
}

template<class Emit>
inline void triangles(const Streak& spark,Emit emit) {
    if(!(spark.opacity>0))return;
    const auto& center=spark.center;
    const auto& side=spark.side;
    const Point rim[]={spark.nose,side,spark.tail,{-side.x,-side.y,-side.z}};
    for(int pass=0;pass<2;++pass) {
        const float scale=pass?1.f:2.8f;
        const float heat=pass?spark.heat:.25f*spark.heat;
        const float opacity=spark.opacity*(pass?1.f:.22f);
        for(int i=0;i<4;++i) {
            emit(center,1.f,.24f+.73f*heat,.035f+.70f*heat*heat,opacity);
            for(int edge:{i,(i+1)%4}) {
                const auto& d=rim[edge];
                const float k=edge==2?1.f:scale;
                emit(Point{center.x+k*d.x,center.y+k*d.y,center.z+k*d.z},1.f,.19f,.02f,0.f);
            }
        }
    }
}
}
