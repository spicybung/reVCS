// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "AeroNightLight.h"
#include "Underwater.h"
#include <limits>
#include <vector>

struct CAeroCascades {
    std::array<CAeroMoonShadowFrame,3> frames{};
    std::array<std::array<float,16>,3> eyeToLight{};
    std::array<float,3> splits{};
    bool valid=false;
};

inline std::array<float,16> ShadowProduct(const std::array<float,16>& a,
    const std::array<float,16>& b) {
    std::array<float,16> result{};
    for(unsigned column=0;column<4;++column)for(unsigned row=0;row<4;++row)
        for(unsigned k=0;k<4;++k)result[column*4+row]+=a[k*4+row]*b[column*4+k];
    return result;
}

inline CAeroCascades VcsAeroCascades(const float* camera,const float* projection,
    const std::array<float,3>& direction,float maximumDistance,int tileResolution) {
    CAeroCascades result;
    if(!camera||!projection||tileResolution<16||!std::isfinite(maximumDistance)||maximumDistance<=0||
        !std::isfinite(projection[0])||!std::isfinite(projection[5])||
        std::abs(projection[0])<.0001f||std::abs(projection[5])<.0001f)return result;
    const std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    std::array<float,16> inverse{};
    if(!UnderwaterInverseViewProjection(identity.data(),camera,inverse))return result;
    const float scale=std::hypot(inverse[0],inverse[1],inverse[2]);
    if(!std::isfinite(scale)||scale<.00001f)return result;
    const float nearPlane=std::clamp(std::abs(projection[14]/(projection[10]-1.0f)),.05f,2.0f);
    float farPlane=maximumDistance/scale;
    if(std::abs(projection[10]+1.0f)>.000001f)
        farPlane=std::min(farPlane,std::abs(projection[14]/(projection[10]+1.0f)));
    farPlane=std::max(farPlane,nearPlane+1.0f);
    float previous=nearPlane;
    for(unsigned cascade=0;cascade<3;++cascade) {
        const float fraction=float(cascade+1)/3.0f;
        const float split=.65f*nearPlane*std::pow(farPlane/nearPlane,fraction)+
            .35f*(nearPlane+(farPlane-nearPlane)*fraction);
        result.splits[cascade]=cascade==2?farPlane:split;
        const float start=cascade==0?nearPlane:previous*.88f;
        const float finish=result.splits[cascade];
        std::array<std::array<float,3>,8> corners{};
        std::array<float,3> center{};
        for(unsigned corner=0;corner<8;++corner) {
            const float depth=corner&4?finish:start;
            const float x=((corner&1?1.0f:-1.0f)+projection[8])*depth/projection[0];
            const float y=((corner&2?1.0f:-1.0f)+projection[9])*depth/projection[5];
            for(unsigned axis=0;axis<3;++axis) {
                corners[corner][axis]=inverse[axis]*x+inverse[4+axis]*y-inverse[8+axis]*depth+inverse[12+axis];
                center[axis]+=corners[corner][axis]*.125f;
            }
        }
        float radius=0;
        for(const auto& corner:corners)
            radius=std::max(radius,std::hypot(corner[0]-center[0],corner[1]-center[1],corner[2]-center[2]));
        radius=std::ceil(radius*16.0f)/16.0f+2.0f*radius/float(tileResolution);
        result.frames[cascade]=AeroMoonShadowFrame(center,direction,radius,tileResolution);
        if(result.frames[cascade].depthHalfExtent<=0)return {};
        result.eyeToLight[cascade]=ShadowProduct(
            ShadowProduct(result.frames[cascade].projection,result.frames[cascade].view),inverse);
        previous=finish;
    }
    result.valid=true;
    return result;
}

inline std::array<float,16> AeroCascadeAtlasMatrix(std::array<float,16> matrix,unsigned cascade) {
    const float x=float(cascade%2)-.5f,y=float(cascade/2)-.5f;
    for(unsigned column=0;column<4;++column) {
        matrix[column*4]=matrix[column*4]*.5f+x*matrix[column*4+3];
        matrix[column*4+1]=matrix[column*4+1]*.5f+y*matrix[column*4+3];
    }
    return matrix;
}

template<class Point>
inline CAeroMoonShadowFrame AeroActorFrame(const std::vector<Point>& points,
    const float* modelView,const std::array<float,3>& eyeLight,int resolution,
    const std::array<float,3>* eyePosition=nullptr) {
    if(points.empty()||!modelView)return {};
    std::array<float,3> minimum{},maximum{};
    minimum.fill(std::numeric_limits<float>::infinity());
    maximum.fill(-std::numeric_limits<float>::infinity());
    for(const auto& point:points) {
        const std::array<float,3> p{point.x,point.y,point.z};
        if(!std::isfinite(p[0])||!std::isfinite(p[1])||!std::isfinite(p[2]))continue;
        for(unsigned axis=0;axis<3;++axis) {
            minimum[axis]=std::min(minimum[axis],p[axis]);
            maximum[axis]=std::max(maximum[axis],p[axis]);
        }
    }
    if(!std::isfinite(minimum[0]))return {};
    const std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    std::array<float,16> inverse{};
    if(!UnderwaterInverseViewProjection(identity.data(),modelView,inverse))return {};
    std::array<float,3> center{},light{},source{};
    for(unsigned axis=0;axis<3;++axis) {
        center[axis]=(minimum[axis]+maximum[axis])*.5f;
        light[axis]=inverse[axis]*eyeLight[0]+inverse[axis+4]*eyeLight[1]+inverse[axis+8]*eyeLight[2];
        if(eyePosition) {
            source[axis]=inverse[axis]*(*eyePosition)[0]+inverse[axis+4]*(*eyePosition)[1]+
                inverse[axis+8]*(*eyePosition)[2]+inverse[axis+12];
            light[axis]=source[axis]-center[axis];
        }
    }
    const float length=std::hypot(light[0],light[1],light[2]);
    const float radius=.54f*std::hypot(maximum[0]-minimum[0],maximum[1]-minimum[1],maximum[2]-minimum[2])+.05f;
    if(!std::isfinite(length)||length<.00001f||!std::isfinite(radius)||radius>500)return {};
    for(auto& value:light)value/=length;
    std::array<float,3> right{light[1],-light[0],0};
    float side=std::hypot(right[0],right[1]);
    if(side<.001f){right={1,0,0};side=1;}
    for(auto& value:right)value/=side;
    const std::array<float,3> up{light[1]*right[2]-light[2]*right[1],
        light[2]*right[0]-light[0]*right[2],light[0]*right[1]-light[1]*right[0]};
    if(!eyePosition)center=AeroShadowCenter(center,right,up,radius,resolution);
    else {
        if(length<=radius*1.01f)return {};
        const float nearPlane=std::max(length-radius,.001f);
        const float farPlane=length+radius;
        const float focal=std::sqrt(std::max(length*length-radius*radius,.000001f))/radius;
        const auto dotSource=[&](const auto& value) {
            return value[0]*source[0]+value[1]*source[1]+value[2]*source[2];
        };
        CAeroMoonShadowFrame result;
        result.view={right[0],up[0],light[0],0,right[1],up[1],light[1],0,
            right[2],up[2],light[2],0,-dotSource(right),-dotSource(up),-dotSource(light),1};
        result.depthHalfExtent=radius;
        result.projection={focal,0,0,0,0,focal,0,0,0,0,-(farPlane+nearPlane)/(farPlane-nearPlane),-1,
            0,0,-2.0f*farPlane*nearPlane/(farPlane-nearPlane),0};
        return result;
    }
    const auto dot=[&](const auto& v){return v[0]*center[0]+v[1]*center[1]+v[2]*center[2];};
    CAeroMoonShadowFrame result;
    result.view={right[0],up[0],light[0],0,right[1],up[1],light[1],0,
        right[2],up[2],light[2],0,-dot(right),-dot(up),-dot(light),1};
    result.depthHalfExtent=radius*2.0f;
    result.projection={1/radius,0,0,0,0,1/radius,0,0,0,0,-1/result.depthHalfExtent,0,0,0,0,1};
    return result;
}
