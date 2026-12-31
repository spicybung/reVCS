// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/weapons/WeaponTypes.h"

namespace UltraWater {
using Point=CVector;

struct Detail {
    bool foam=false;
    float speed=0,age=0,life=0,radius=0,softDistance=0,opacity=0;
    unsigned drops=0;
};

inline Detail classify(const CParticle& p) {
    Detail detail;
    if(p.kind!=eParticleKind::Water||!std::isfinite(p.size)||p.size<=0||
        !std::isfinite(p.remaining)||p.remaining<=0||!std::isfinite(p.lifetime)||p.lifetime<=0||
        !std::isfinite(p.position.x)||!std::isfinite(p.position.y)||!std::isfinite(p.position.z)||
        !std::isfinite(p.waterHeading))return detail;
    // # Preserve native rain, ship masks, screen droplets and hydrant markers.
    detail.foam=p.waterSurface||p.nativeType==45||
        ((p.nativeType==76||p.nativeType==77));
    if(!detail.foam&&p.nativePhysics&&!p.swimmingParticle&&p.nativeType!=26&&
        p.nativeType!=37&&p.nativeType!=38&&p.nativeType!=39&&p.nativeType!=44)return {};
    const float speed=std::hypot(p.velocity.x,p.velocity.y,p.velocity.z);
    if(!std::isfinite(speed))return {};
    detail.speed=std::min(speed,24.f);
    detail.age=std::clamp(p.lifetime-p.remaining,0.f,4.f);
    detail.life=std::min(1.f,p.remaining/p.lifetime);
    detail.radius=std::clamp(p.size,.025f,1.8f);
    const float alpha=p.nativePresentation.enabled?p.nativePresentation.alpha/255.f:
        p.nativePhysics?p.nativeColor[3]/255.f:1.f;
    detail.opacity=alpha*detail.life;
    if(!detail.foam) {
        detail.softDistance=std::clamp(detail.radius*.48f,.045f,.38f);
        detail.drops=p.waterAnchoredSplash?6u:3u+unsigned(std::min(3.f,detail.speed*.5f));
    }
    return detail;
}

template<class Emit>
inline void spray(const CParticle& p,const Detail& d,Point right,Point up,Emit emit) {
    const float spread=std::min(2.8f,.52f+.22f*d.speed);
    const float time=std::min(.65f,d.age);
    const float gravity=p.waterAnchoredSplash?9.81f:0.f;
    const float phase=p.waterHeading+float(p.nativeFirstFrame)*.73f+p.lifetime*3.7f;
    for(unsigned i=0;i<d.drops;++i) {
        const float angle=phase+float(i)*2.39996323f;
        const float across=spread*(.35f+.12f*float(i));
        const float lift=(p.waterAnchoredSplash?2.65f:.65f*spread)*(1.f-.09f*float(i));
        const Point relative{across*std::cos(angle),across*std::sin(angle),lift-gravity*time};
        const Point center{p.position.x+relative.x*time,p.position.y+relative.y*time,
            p.position.z+(lift-.5f*gravity*time)*time};
        if(p.waterAnchoredSplash&&center.z<p.position.z)continue;
        const auto project=[&](Point axis) {
            return (p.velocity.x+relative.x)*axis.x+(p.velocity.y+relative.y)*axis.y+
                (p.velocity.z+relative.z)*axis.z;
        };
        const float u=project(right),v=project(up);
        const float length=std::hypot(u,v);
        const float radius=std::clamp(d.radius*(.105f-.009f*float(i)),.005f,.045f);
        const float stretch=radius+std::min(radius*3.f,length*.011f);
        const float c=length>.001f?u/length:0.f,s=length>.001f?v/length:1.f;
        const auto point=[&](float x,float y) {
            const float a=x*c*stretch-y*s*radius,b=x*s*stretch+y*c*radius;
            return Point{center.x+right.x*a+up.x*b,center.y+right.y*a+up.y*b,center.z+right.z*a+up.z*b};
        };
        const float alpha=d.opacity*std::min(1.f,time*24.f)*.82f;
        const std::array<Point,4> edge{point(.8f,0),point(0,1),point(-1.2f,0),point(0,-1)};
        for(unsigned k=0;k<4;++k) {
            emit(center,alpha);emit(edge[k],0.f);emit(edge[(k+1)%4],0.f);
        }
    }
}

template<class Emit>
inline void foam(const CParticle& p,const Detail& d,float surface,Emit emit) {
    const float heading=p.swimmingParticle?p.waterHeading:std::atan2(p.velocity.y,p.velocity.x);
    const float c=std::cos(heading),s=std::sin(heading);
    const float radius=d.radius*(.56f+.56f*(1.f-d.life));
    const float elongation=1.f+std::min(.85f,.095f*d.speed);
    // # The center tracks the native wake. The annulus spreads and breaks as it fades.
    std::array<Point,3> previous{};
    float previousAlpha=0;
    for(unsigned k=0;k<=16;++k) {
        const float angle=float(k%16)*.3926990817f;
        const float lobe=std::sin(angle*5.f+p.lifetime*2.f+d.age*2.f);
        const float x=radius*(1.f+.08f*lobe)*std::cos(angle)*elongation;
        const float y=radius*(1.f+.08f*lobe)*std::sin(angle);
        const auto point=[&](float scale) {
            return Point{p.position.x+(x*c-y*s)*scale,p.position.y+(x*s+y*c)*scale,surface+.018f};
        };
        const std::array<Point,3> current{point(.78f),point(1.f),point(1.18f)};
        const float alpha=d.opacity*(.27f+.22f*lobe);
        if(k)for(unsigned j=0;j<2;++j) {
            emit(previous[j],j?previousAlpha:0.f);
            emit(previous[j+1],j?0.f:previousAlpha);
            emit(current[j],j?alpha:0.f);
            emit(current[j],j?alpha:0.f);
            emit(previous[j+1],j?0.f:previousAlpha);
            emit(current[j+1],j?0.f:alpha);
        }
        previous=current;
        previousAlpha=alpha;
    }
}
}
