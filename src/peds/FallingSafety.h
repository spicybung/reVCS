// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/World.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

inline bool NativeEntityHasFallen(bool vcs,float z) {
    return z<(-250.0f);
}
inline bool NativeFallenScanDue(uint32_t frame,bool vehicle) {
    return (frame&7u)==(vehicle?5u:1u);
}
inline float FallenPathFloat(double value) {
    float rounded=float(value);
    if((value>0&&double(rounded)>value)||(value<0&&double(rounded)<value))
        rounded=std::nextafter(rounded,0.0f);
    return std::fabs(rounded)<std::numeric_limits<float>::min()?std::copysign(0.0f,rounded):rounded;
}
inline uint32_t FindNativeFallenNode(const CPathFind& paths,
    const CVector& point,bool vehicle,const std::set<uint32_t>* marked=nullptr,
    const std::set<uint32_t>* rejected=nullptr) {
    if(!std::isfinite(point.x)||!std::isfinite(point.y)||!std::isfinite(point.z))return UINT32_MAX;
    const int side=50;
    const auto& grid=paths.vcsSearchGrid;
    const auto usable=[&](uint32_t index) {
        if(index>=paths.nodes.size()||(rejected&&rejected->count(index)))return false;
        const auto& node=paths.nodes[index];
        return node.vehicle==vehicle&&!node.water&&!(node.flags&0x100)&&
            ((!node.disabled&&!(node.flags&0x220)&&(!marked||!marked->count(index))))&&
            std::isfinite(node.position.x)&&std::isfinite(node.position.y)&&std::isfinite(node.position.z);
    };
    const auto distanceTo=[&](uint32_t index) {
        const auto& position=paths.nodes[index].position;
        const float dx=std::fabs(FallenPathFloat(double(position.x)-point.x));
        const float dy=std::fabs(FallenPathFloat(double(position.y)-point.y));
        const float dz=std::fabs(FallenPathFloat(double(position.z)-point.z));
        return FallenPathFloat(double(FallenPathFloat(double(dx)+dy))+
            FallenPathFloat(double(dz)*3.0));
    };
    const auto cell=[&](float coordinate,float offset,float bias) {
        const float sum=FallenPathFloat(double(coordinate)+offset);
        const float scaled=FallenPathFloat(double(sum)*(double(0.0125f)));
        return int(std::clamp(FallenPathFloat(double(scaled)+bias),0.0f,float(side-1)));
    };
    if(grid.size()==size_t(side*side))for(float radius:{100.0f,999999.875f}) {
        float best=FallenPathFloat(double(radius)*radius);
        uint32_t result=UINT32_MAX;
        const int minX=cell(point.x,-radius,30.0f);
        const int maxX=cell(point.x,radius,30.0f);
        const int minY=cell(point.y,-radius,25.0f);
        const int maxY=cell(point.y,radius,25.0f);
        for(int y=minY;y<=maxY;++y)for(int x=minX;x<=maxX;++x)
            for(uint16_t index:grid[size_t(x)*side+size_t(y)][vehicle?0:1]) {
                if(!usable(index))continue;
                const float distance=distanceTo(index);
                if(distance<best) {
                    best=distance;result=index;
                    if(distance<0.010000000707805157f)return result;
                }
            }
        if(result!=UINT32_MAX)return result;
    }
    // # Imported or edited paths can retain their nodes without the retail grid.
    float best=std::numeric_limits<float>::infinity();
    uint32_t result=UINT32_MAX;
    for(uint32_t index=0;index<paths.nodes.size();++index) {
        if(!usable(index))continue;
        const float distance=distanceTo(index);
        if(distance<best) {best=distance;result=index;}
    }
    return result;
}
