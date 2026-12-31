// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

struct CAeroActorShadowLight {
    std::array<float,3> direction{},position{},center{};
    float radius=0.0f,energy=0.0f;
    bool valid=false,local=false,boundsValid=false;

    template<class Point>
    CAeroActorShadowLight(const std::vector<Point>& bounds,const float* modelView,
        const std::array<float,3>& directionalLight,float directionalEnergy,bool allowDirectional) {
        if(!modelView||bounds.empty())return;
        std::array<float,3> minimum{},maximum{};
        minimum.fill(std::numeric_limits<float>::infinity());
        maximum.fill(-std::numeric_limits<float>::infinity());
        for(const auto& point:bounds) {
            const std::array<float,3> value{point.x,point.y,point.z};
            if(!std::isfinite(value[0])||!std::isfinite(value[1])||!std::isfinite(value[2]))continue;
            for(unsigned axis=0;axis<3;++axis) {
                minimum[axis]=std::min(minimum[axis],value[axis]);
                maximum[axis]=std::max(maximum[axis],value[axis]);
            }
        }
        if(!std::isfinite(minimum[0]))return;
        std::array<float,3> midpoint{};
        for(unsigned axis=0;axis<3;++axis)midpoint[axis]=(minimum[axis]+maximum[axis])*.5f;
        for(unsigned axis=0;axis<3;++axis)center[axis]=modelView[axis]*midpoint[0]+
            modelView[axis+4]*midpoint[1]+modelView[axis+8]*midpoint[2]+modelView[axis+12];
        const float scale=std::max({std::hypot(modelView[0],modelView[1],modelView[2]),
            std::hypot(modelView[4],modelView[5],modelView[6]),
            std::hypot(modelView[8],modelView[9],modelView[10])});
        radius=(.54f*std::hypot(maximum[0]-minimum[0],maximum[1]-minimum[1],maximum[2]-minimum[2])+.05f)*scale;
        boundsValid=std::isfinite(radius)&&radius>0.0f;
        for(float value:center)boundsValid=boundsValid&&std::isfinite(value);
        if(!boundsValid)return;
        const float length=std::hypot(directionalLight[0],directionalLight[1],directionalLight[2]);
        if(allowDirectional&&std::isfinite(length)&&length>.00001f&&
            std::isfinite(directionalEnergy)&&directionalEnergy>.0001f) {
            for(unsigned axis=0;axis<3;++axis)direction[axis]=directionalLight[axis]/length;
            energy=directionalEnergy;valid=true;
        }
    }

    void consider(const std::array<float,3>& lightPosition,const std::array<float,3>& color,
        float range,const std::array<float,3>& emissionDirection={0,0,0},float cutoff=-1.0f) {
        if(!boundsValid||!std::isfinite(range)||range<=0.0f)return;
        for(float value:lightPosition)if(!std::isfinite(value))return;
        for(float value:color)if(!std::isfinite(value))return;
        const std::array<float,3> delta{lightPosition[0]-center[0],lightPosition[1]-center[1],lightPosition[2]-center[2]};
        const float distance=std::hypot(delta[0],delta[1],delta[2]);
        // # A single perspective map must keep the complete actor in front of the lamp.
        if(!std::isfinite(distance)||distance<=radius*1.04f||distance>=range)return;
        float cone=1.0f;
        if(cutoff>=0.0f) {
            const float axisLength=std::hypot(emissionDirection[0],emissionDirection[1],emissionDirection[2]);
            if(!std::isfinite(axisLength)||axisLength<.00001f)return;
            const float alignment=-(delta[0]*emissionDirection[0]+delta[1]*emissionDirection[1]+delta[2]*emissionDirection[2])/(distance*axisLength);
            const float t=std::clamp((alignment-cutoff)/std::max(.00001f,std::min(cutoff+.08f,.99999f)-cutoff),0.0f,1.0f);
            cone=t*t*(3.0f-2.0f*t);
        }
        const float t=std::clamp(distance/range,0.0f,1.0f);
        const float radial=1.0f-t*t*(3.0f-2.0f*t);
        const float luminance=std::max(0.0f,.2126f*color[0]+.7152f*color[1]+.0722f*color[2]);
        const float contribution=luminance*radial*radial*cone;
        if(contribution<=std::max(.0001f,energy))return;
        position=lightPosition;
        for(unsigned axis=0;axis<3;++axis)direction[axis]=delta[axis]/distance;
        energy=contribution;valid=true;local=true;
    }

    void considerWorld(const std::array<float,3>& lightPosition,const std::array<float,3>& color,
        float range,const std::array<float,3>& emissionDirection,float cutoff,const float* view) {
        if(!view)return;
        std::array<float,3> point{},axis{};
        for(unsigned component=0;component<3;++component) {
            point[component]=view[component]*lightPosition[0]+view[component+4]*lightPosition[1]+
                view[component+8]*lightPosition[2]+view[component+12];
            axis[component]=view[component]*emissionDirection[0]+view[component+4]*emissionDirection[1]+
                view[component+8]*emissionDirection[2];
        }
        const float scale=std::max({std::hypot(view[0],view[1],view[2]),
            std::hypot(view[4],view[5],view[6]),std::hypot(view[8],view[9],view[10])});
        consider(point,color,range*scale,axis,cutoff);
    }
};
