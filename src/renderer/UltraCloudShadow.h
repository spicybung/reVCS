// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "UltraTemporal.h"
#include <limits>

inline float CloudFraction(float value) {return value-std::floor(value);}
inline float CloudBlend(float first,float second,float weight) {return first+(second-first)*weight;}
inline float CloudSmooth(float first,float second,float value) {
    const float weight=std::clamp((value-first)/(second-first),0.f,1.f);
    return weight*weight*(3-2*weight);
}
inline float CloudHash(std::array<float,3> position) {
    for(float& value:position)value=CloudFraction(value*.1031f);
    const float shift=position[0]*(position[1]+33.33f)+position[1]*(position[2]+33.33f)+position[2]*(position[0]+33.33f);
    for(float& value:position)value+=shift;
    return CloudFraction((position[0]+position[1])*position[2]);
}
inline float CloudNoise(const std::array<float,3>& position) {
    std::array<float,3> cell{},blend{};
    for(unsigned axis=0;axis<3;++axis) {
        cell[axis]=std::floor(position[axis]);const float fraction=CloudFraction(position[axis]);
        blend[axis]=fraction*fraction*(3-2*fraction);
    }
    const auto hash=[&](float x,float y,float z){return CloudHash({cell[0]+x,cell[1]+y,cell[2]+z});};
    const float lower=CloudBlend(CloudBlend(hash(0,0,0),hash(1,0,0),blend[0]),
        CloudBlend(hash(0,1,0),hash(1,1,0),blend[0]),blend[1]);
    const float upper=CloudBlend(CloudBlend(hash(0,0,1),hash(1,0,1),blend[0]),
        CloudBlend(hash(0,1,1),hash(1,1,1),blend[0]),blend[1]);
    return CloudBlend(lower,upper,blend[2]);
}
inline float CloudDensity(const std::array<float,3>& position,const std::array<float,4>& weather) {
    const float height=(position[2]-210)/470;
    const float envelope=CloudSmooth(0,.18f,height)*(1-CloudSmooth(.65f,1,height));
    if(envelope<=0||weather[3]<=.005f)return 0;
    std::array<float,3> coordinates{position[0]*.0042f,position[1]*.0042f,position[2]*.007f};
    const float advection=weather[0]*(.3f+.7f*std::clamp(weather[1],0.f,1.f));
    coordinates[0]+=.0018f*advection;coordinates[1]+=.00073f*advection;
    const float broad=CloudNoise(coordinates);
    const float detail=CloudNoise({coordinates[0]*2.07f+4.7f,coordinates[1]*2.07f+9.2f,coordinates[2]*2.07f+2.8f});
    const float threshold=CloudBlend(.73f,.26f,std::clamp(weather[3],0.f,1.f));
    return envelope*CloudSmooth(threshold,threshold+.23f,.77f*broad+.23f*detail)*
        (.72f+.56f*std::clamp(weather[2],0.f,1.f));
}
inline float CloudTransmission(const std::array<float,3>& position,
    const std::array<float,3>& sun,const std::array<float,4>& weather) {
    if(sun[2]<=.035f||weather[3]<=.005f||position[2]>=680)return 1;
    const float entry=std::max(0.f,(210-position[2])/sun[2]);
    const float exit=std::max(0.f,(680-position[2])/sun[2]);
    const float step=std::min((exit-entry)*.25f,900.f);
    float opticalDepth=0;
    for(unsigned sample=0;sample<4;++sample) {
        const float distance=entry+(float(sample)+.5f)*step;
        opticalDepth+=CloudDensity({position[0]+sun[0]*distance,position[1]+sun[1]*distance,
            position[2]+sun[2]*distance},weather)*step;
    }
    return .14f+.86f*std::exp(-.018f*opticalDepth);
}

struct CUltraCloudShadowState {
    static constexpr unsigned Resolution=64,RowsPerFrame=4;
    static constexpr float TexelWorld=8,Span=Resolution*TexelWorld;
    std::array<uint8_t,Resolution*Resolution*4> rgba{};
    std::array<float,4> origin{},projection{},previousWeather{};
    std::array<float,3> previousSun{};
    uint64_t generation=1;
    float previousSeconds=std::numeric_limits<float>::lowest();
    unsigned nextRow=0;
    bool initialized=false,enabled=false;

    void reset() {initialized=false;enabled=false;previousSeconds=std::numeric_limits<float>::lowest();nextRow=0;++generation;}
    bool update(const CUltraFrame& frame) {
        for(float value:frame.weather)if(!std::isfinite(value)){enabled=false;return false;}
        for(float value:frame.camera)if(!std::isfinite(value)||std::abs(value)>1.e7f){enabled=false;return false;}
        float squared=0;for(float value:frame.sunDirection)squared+=value*value;
        if(!std::isfinite(squared)||squared<1.e-6f){enabled=false;return false;}
        const float inverse=1/std::sqrt(squared);
        std::array<float,3> sun{};for(unsigned axis=0;axis<3;++axis)sun[axis]=frame.sunDirection[axis]*inverse;
        enabled=frame.outdoors&&sun[2]>.035f&&frame.weather[3]>.005f;
        if(!enabled)return false;
        const std::array<float,2> projected{frame.camera[0]-frame.camera[2]*sun[0]/sun[2],
            frame.camera[1]-frame.camera[2]*sun[1]/sun[2]};
        const std::array<float,4> bounds{std::floor(projected[0]/128)*128-Span*.5f,
            std::floor(projected[1]/128)*128-Span*.5f,1/Span,1};
        float weatherChange=0,directionChange=0;
        for(unsigned component=1;component<4;++component)weatherChange=std::max(weatherChange,std::abs(frame.weather[component]-previousWeather[component]));
        for(unsigned axis=0;axis<3;++axis)directionChange+=std::abs(sun[axis]-previousSun[axis]);
        const bool moved=bounds[0]!=origin[0]||bounds[1]!=origin[1];
        const bool resetField=!initialized||frame.seconds<previousSeconds||frame.seconds-previousSeconds>1||
            weatherChange>.15f||directionChange>.03f;
        if(!resetField&&!moved&&frame.seconds==previousSeconds)return false;
        if(resetField||moved) {
            const auto previous=rgba;
            const int shiftX=int(std::lround((bounds[0]-origin[0])/TexelWorld));
            const int shiftY=int(std::lround((bounds[1]-origin[1])/TexelWorld));
            for(unsigned y=0;y<Resolution;++y)for(unsigned x=0;x<Resolution;++x) {
                const size_t pixel=(size_t(y)*Resolution+x)*4;
                const int oldX=int(x)+shiftX,oldY=int(y)+shiftY;
                const bool preserve=!resetField&&oldX>=0&&oldY>=0&&oldX<int(Resolution)&&oldY<int(Resolution);
                if(preserve)std::copy_n(previous.data()+(size_t(oldY)*Resolution+unsigned(oldX))*4,4,rgba.data()+pixel);
                else {rgba[pixel]=rgba[pixel+1]=rgba[pixel+2]=255;rgba[pixel+3]=0;}
            }
            nextRow=unsigned(std::clamp(int((projected[1]-bounds[1])/TexelWorld)-2,0,int(Resolution-RowsPerFrame)));
            nextRow-=nextRow%RowsPerFrame;
        }
        origin=bounds;projection={sun[0]/sun[2],sun[1]/sun[2],210,1};
        const unsigned first=nextRow,count=RowsPerFrame;
        for(unsigned row=first;row<first+count;++row)for(unsigned column=0;column<Resolution;++column) {
            const float light=CloudTransmission({origin[0]+(float(column)+.5f)*TexelWorld,
                origin[1]+(float(row)+.5f)*TexelWorld,0},sun,frame.weather);
            const uint8_t value=uint8_t(std::lround(std::clamp(light,0.f,1.f)*255));
            const size_t pixel=(size_t(row)*Resolution+column)*4;
            rgba[pixel]=rgba[pixel+1]=rgba[pixel+2]=value;rgba[pixel+3]=255;
        }
        nextRow=(first+count)%Resolution;previousSeconds=frame.seconds;
        previousWeather=frame.weather;previousSun=sun;initialized=true;++generation;
        return true;
    }
};

inline CUltraCloudShadowState VcsUltraCloudShadow;
