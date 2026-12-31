// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "RiderFlames.h"
#include "src/vehicles/RiderTrails.h"
#include "src/vehicles/VehicleEffects.h"
#include "src/core/Blood.h"
#include "src/weapons/WeaponTypes.h"

template<class Emit>
void VisitRoadSkidTrail(const CRoadSkidTrail& trail,int area,uint32_t now,
    Emit emit,std::array<float,3> lighting={1,1,1}) {
    if(trail.area!=area||trail.count<2||trail.count>trail.points.size())return;
    unsigned fade=190;
    if(!trail.active&&int32_t(now-trail.fadeStart)>=0) {
        if(int32_t(now-trail.fadeEnd)>=0)return;
        fade=unsigned(uint64_t(fade)*uint32_t(trail.fadeEnd-now)/uint32_t(trail.fadeEnd-trail.fadeStart));
    }
    std::array<float,3> rgb{};
    switch(trail.type) {
    case eRoadSkidType::Normal:break;
    case eRoadSkidType::Mud:rgb=std::array<float,3>{50,30,9};break;
    case eRoadSkidType::Sand:rgb=std::array<float,3>{45,45,30};break;
    case eRoadSkidType::Blood:rgb=std::array<float,3>{60,15,4};break;
    }
    const float alpha=float((70u)*fade/256u)/255.0f;
    std::array<float,16> distanceUv{};
    if(trail.motorcycle) {
        for(unsigned i=1;i<trail.count;++i) {
            const auto& a=trail.points[i-1];
            const auto& b=trail.points[i];
            distanceUv[i]=distanceUv[i-1]+std::hypot(b.x-a.x,b.y-a.y,b.z-a.z)/.52f;
        }
    }
    const auto vertex=[&](unsigned index,float side) {
        const auto& point=trail.points[index];
        const auto& offset=trail.sides[index];
        const bool endpoint=index==0||(!trail.active&&trail.count>2&&index+1==trail.count);
        const std::array<float,4> color{std::clamp(rgb[0]*lighting[0]/255,0.0f,1.0f),
            std::clamp(rgb[1]*lighting[1]/255,0.0f,1.0f),
            std::clamp(rgb[2]*lighting[2]/255,0.0f,1.0f),endpoint?0.0f:alpha};
        emit(CVector{point.x+offset.x*side,point.y+offset.y*side,point.z+(trail.motorcycle?.018f:.1f)},
            color,std::array<float,2>{side>0?0.0f:1.0f,trail.motorcycle?distanceUv[index]:float(index)*5.01f});
    };
    for(unsigned index=1;index<trail.count;++index) {
        vertex(index-1,1);vertex(index,1);vertex(index,-1);vertex(index-1,-1);
    }
}

template<class Emit>
void VisitTyreFireSegment(CVector start,CVector delta,float length,
    CVector right,CVector normal,float firstWidth,float lastWidth,
    float height,float seconds,float phaseOffset,float startOpacity,float endOpacity,bool blue,Emit& emit) {
    const float lift=std::min(.012f,height*.16f);
    using Color=std::array<float,4>;
    const int cells=int(std::clamp(std::ceil(length/.18f),1.0f,16.0f));
    for(int cell=0;cell<cells;++cell) {
        const float phase=phaseOffset+cell*2.39f;
        const float pulse=std::sin(phase+seconds*12.56637f);
        const float curl=std::sin(phase*1.71f-seconds*18.84956f);
        const float flicker=std::sin(phase*3.83f+seconds*37.69911f+1.4f*curl);
        const float rise=(height-lift)*(.69f+.17f*pulse+.08f*curl+.06f*flicker);
        const float lean=.24f*curl+.14f*flicker;
        const auto vertex=[&](float along,float side,float up,Color color) {
            const float t=(cell+along)/cells;
            const float offset=side*(firstWidth+(lastWidth-firstWidth)*t);
            const float altitude=lift+rise*up;
            const CVector point{start.x+delta.x*t+right.x*offset+normal.x*altitude,
                start.y+delta.y*t+right.y*offset+normal.y*altitude,
                start.z+delta.z*t+right.z*offset+normal.z*altitude};
            color[3]*=startOpacity+(endOpacity-startOpacity)*t;
            emit(point,RiderFlameColor(color,blue));
        };

        // # Feather the hot centre across the contact patch, including from overhead.
        const Color edge{1,.12f,.01f,0},core{1,.69f,.14f,.65f+.08f*pulse};
        for(float side:{-1.0f,1.0f}) {
            vertex(0,side,0,edge);vertex(1,side,0,edge);
            vertex(1,0,0,core);vertex(0,0,0,core);
        }
        const Color amber{1,.31f,.025f,.53f},tip{1,.075f,0,.07f+.04f*flicker};
        // # Two crossed, tapered tongues keep their silhouette from the chase camera.
        for(bool across:{false,true}) {
            const auto tongue=[&](float span,float up,Color color) {
                const float shift=lean*up;
                vertex(.5f+shift+(across?0:.5f*span),shift+(across?.78f*span:0),up,color);
            };
            tongue(-1,0,core);tongue(1,0,core);
            tongue(.52f,.4f,amber);tongue(-.52f,.4f,amber);
            tongue(-.52f,.4f,amber);tongue(.52f,.4f,amber);
            tongue(.06f,1,tip);tongue(-.06f,1,tip);
        }
    }
}

template<class Emit>
void VisitRiderTrails(const CRiderTrails& trails,int area,uint32_t now,
    int heightCm,Emit emit,bool blue) {
    using namespace VcsVehicleContact;
    if(heightCm<=0||area!=trails.visibleArea())return;
    const float height=.01f*std::min(heightCm,25);
    const float seconds=float(now%60000u)*.001f;
    const auto opacity=[now](uint32_t stamp) {
        const float remaining=float(CRiderTrails::Lifetime)-float(now-stamp);
        return std::clamp(remaining/CRiderTrails::Fade,0.f,1.f);
    };
    for(const auto& strip:trails.segments()) {
        const float opacityEnd=opacity(strip.ended);
        if(opacityEnd<=0)continue;
        const auto delta=subtract(strip.end,strip.start);
        const auto right=unit(cross(delta,strip.normal));
        const float length=std::sqrt(dot(delta,delta));
        VisitTyreFireSegment(strip.start,delta,length,right,strip.normal,
            strip.halfWidth,strip.halfWidth,height,seconds,float(strip.phase%997u)*2.4f,
            opacity(strip.started),opacityEnd,blue,emit);
    }
}

template<class Emit>
void VisitSkidFlames(const CRoadSkidTrail& trail,int area,uint32_t now,
    int heightCm,Emit emit,bool blue=false) {
    if(heightCm<=0||!trail.playerSkid||trail.type==eRoadSkidType::Blood||
        trail.area!=area||trail.count<2||trail.count>trail.points.size())return;
    float opacity=1.0f;
    if(!trail.active&&int32_t(now-trail.fadeStart)>=0) {
        if(int32_t(now-trail.fadeEnd)>=0)return;
        opacity=float(trail.fadeEnd-now)/float(trail.fadeEnd-trail.fadeStart);
    }
    const float height=.01f*std::min(heightCm,25);
    const float seconds=float(now%60000u)*.001f;
    const float wheelPhase=float(trail.identity%997u)*2.4f;
    for(unsigned index=1;index<trail.count;++index) {
        const auto& start=trail.points[index-1];
        const auto& end=trail.points[index];
        const float dx=end.x-start.x,dy=end.y-start.y,dz=end.z-start.z;
        const float horizontal=std::hypot(dx,dy);
        const float length=std::hypot(horizontal,dz);
        if(!std::isfinite(length)||horizontal<.0001f)continue;
        const auto& firstSide=trail.sides[index-1];
        const auto& lastSide=trail.sides[index];
        const float firstWidth=std::hypot(firstSide.x,firstSide.y);
        const float lastWidth=std::hypot(lastSide.x,lastSide.y);
        if(!std::isfinite(firstWidth)||!std::isfinite(lastWidth))continue;

        // # Use the current segment's perpendicular even at bends. Neither end can extend past the tyre.
        const float normalX=dy/horizontal,normalY=-dx/horizontal;
        VisitTyreFireSegment(start,{dx,dy,dz},length,{normalX,normalY,0},{0,0,1},
            firstWidth,lastWidth,height,seconds,wheelPhase+index*3.71f,opacity,opacity,blue,emit);
    }
}

template<class Emit>
void VisitRoadSkid(const CRoadSkid& skid,int area,Emit emit,bool textured=false) {
    if(skid.area!=area||skid.remaining<=0||!std::isfinite(skid.width)||skid.width<=0)return;
    const float dx=skid.end.x-skid.start.x,dy=skid.end.y-skid.start.y,dz=skid.end.z-skid.start.z;
    CVector side{dy*skid.normal.z-dz*skid.normal.y,
        dz*skid.normal.x-dx*skid.normal.z,dx*skid.normal.y-dy*skid.normal.x};
    const float length=std::hypot(side.x,side.y,side.z);
    if(!std::isfinite(length)||length<.0001f)return;
    const float scale=skid.width*.5f/length;
    side.x*=scale;side.y*=scale;side.z*=scale;
    std::array<float,4> color{skid.blood?VcsBlood::SkidRed:.025f,
        skid.blood?VcsBlood::SkidGreen:.025f,skid.blood?VcsBlood::SkidBlue:.025f,
        (skid.blood?VcsBlood::SkidAlpha:.6f)*std::clamp(skid.opacity,0.0f,1.0f)*
            std::clamp(skid.remaining/std::max(.001f,skid.fadeSeconds),0.0f,1.0f)};
    if(skid.infectedBlood)for(size_t channel=0;channel<3;++channel)
        color[channel]=InfectedBloodColor[channel]/255.0f;
    const auto point=[&](const CVector& center,float amount) {
        return CVector{center.x+side.x*amount,center.y+side.y*amount,center.z+side.z*amount};
    };
    const auto strip=[&](float left,float right) {
        emit(point(skid.start,left),color,std::array<float,2>{(left+1)*.5f,skid.textureStart});
        emit(point(skid.end,left),color,std::array<float,2>{(left+1)*.5f,skid.textureEnd});
        emit(point(skid.end,right),color,std::array<float,2>{(right+1)*.5f,skid.textureEnd});
        emit(point(skid.start,right),color,std::array<float,2>{(right+1)*.5f,skid.textureStart});
    };
    if(skid.blood&&!textured) {
        strip(-1.0f,-.45f);strip(-.3f,.3f);strip(.45f,1.0f);
    } else strip(-1.0f,1.0f);
}
