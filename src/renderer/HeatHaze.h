// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/WeatherWetRoads.h"
#include <algorithm>
#include <array>
#include <cmath>

struct CHeatHazeFrame {
    float airCelsius=0, surfaceCelsius=0;
    float strength=0, seconds=0, drift=0;
    float horizon=.5f, slope=0;
    float depthNumerator=0, depthBias=0;
};

inline float HeatFade(float start,float end,float value) {
    const float t=std::clamp((value-start)/(end-start),0.f,1.f);
    return t*t*(3.f-2.f*t);
}

template<class Sky,class Weather,class MatrixValue>
CHeatHazeFrame HeatHazeFrame(bool ultraHigh,bool extended,bool vcs,
    bool outdoors,bool submerged,bool winter,float hour,float seconds,const Sky& sky,
    const Weather& weather,const MatrixValue* projection,const MatrixValue* view) {
    CHeatHazeFrame frame;
    if(!(ultraHigh||extended)||!std::isfinite(seconds)||!std::isfinite(hour))return frame;
    for(float value:{sky.sunDirectionZ,sky.windStrength,sky.windX,sky.windY,sky.cloudOpacity,
        sky.snowIntensity,sky.rainIntensity,weather.rain,weather.interpolation})
        if(!std::isfinite(value))return frame;
    const float blend=std::clamp(weather.interpolation,0.f,1.f);
    const auto exposure=[vcs](int type) {
        if(type==3)return 0.f;
        if(type==1)return .45f;
        if(type==4||(type==7))return 1.12f;
        return 1.f;
    };
    const float sun=std::clamp(sky.sunDirectionZ,0.f,1.f);
    const float wind=std::clamp(sky.windStrength,0.f,2.f);
    const float wet=std::clamp(std::max({sky.rainIntensity,weather.rain,
        NativeWetRoads(weather,vcs)}),0.f,1.f);
    const float clear=std::clamp(1.1f-.84f*sky.cloudOpacity,0.f,1.f)*
        ((1.f-blend)*exposure(weather.previous)+blend*exposure(weather.current));
    // # Air peaks after noon. Exposed pavement responds faster to sunlight and rain.
    const float afternoon=std::cos((hour-14.5f)*.261799388f);
    const float heating=std::sqrt(sun)*clear*(1.f-wet);
    frame.airCelsius=(winter?-4.f:25.f)+5.f*afternoon+3.f*heating-4.f*wet;
    frame.surfaceCelsius=frame.airCelsius+(winter?2.f:18.f)*heating/(1.f+.6f*wind)-3.f*wet;
    if(!outdoors||submerged||winter||sky.snowIntensity>0||!projection||!view)return frame;
    const float intensity=HeatFade(29.f,46.f,frame.surfaceCelsius)*
        HeatFade(1.f,10.f,frame.surfaceCelsius-frame.airCelsius)*
        HeatFade(.015f,.22f,sun)*(1.f-wet)/(1.f+.42f*wind);
    if(!std::isfinite(intensity)||intensity<.005f)return frame;
    for(int i=0;i<16;++i)
        if(!std::isfinite(projection[i])||!std::isfinite(view[i]))return frame;
    const float scale=float(std::hypot(view[0],view[1],view[2]));
    if(!std::isfinite(scale)||scale<1.e-6f||std::abs(view[9])<.05f*scale||
        std::abs(projection[0])<1.e-6||std::abs(projection[5])<1.e-6||
        std::abs(projection[11]+1.)>.001||std::abs(projection[15])>.001)return frame;
    frame.depthNumerator=float(-.5*projection[14]/scale);
    frame.depthBias=float(.5*(1.-projection[10]));
    frame.horizon=float(.5*(1.-projection[9]+projection[5]*(view[10]-view[8]*projection[8]/projection[0])/view[9]));
    frame.slope=float(-projection[5]*view[8]/(projection[0]*view[9]));
    if(!(frame.depthNumerator>0&&frame.depthBias>=1.f)||
        !std::isfinite(frame.depthNumerator+frame.depthBias+frame.horizon+frame.slope)||
        std::abs(frame.horizon-.5f)>.735f+.5f*std::abs(frame.slope))return frame;
    frame.seconds=seconds;
    frame.drift=std::clamp(float(sky.windX*view[0]+sky.windY*view[4])/scale,-1.f,1.f);
    if(std::isfinite(frame.drift))frame.strength=intensity;
    return frame;
}

inline constexpr unsigned HeatHazeMaxColumns=96;

struct CHeatHazeVertex {
    float x,y,u,v;
};

template<class DrawStrip>
void HeatHazeMesh(const CHeatHazeFrame& frame,int width,int height,DrawStrip draw) {
    if(!(frame.strength>0)||width<2||height<2||
        !std::isfinite(frame.strength+frame.seconds+frame.horizon+frame.slope+frame.drift))return;
    const float aspect=float(width)/float(height);
    const unsigned columns=unsigned(std::clamp(std::ceil(26.f*aspect),16.f,float(HeatHazeMaxColumns)));
    constexpr unsigned rows=128;
    const float t=frame.seconds;
    const float extent=.235f+.5f*std::abs(frame.slope);
    const int bottom=int(std::floor(std::clamp(frame.horizon-extent,0.f,1.f)*rows));
    const int top=int(std::ceil(std::clamp(frame.horizon+extent,0.f,1.f)*rows));
    std::array<CHeatHazeVertex,2*(HeatHazeMaxColumns+1)> strip;
    for(int row=bottom;row<=top;++row) {
        const float y=float(row)/rows;
        for(unsigned column=0;column<=columns;++column) {
            const float x=float(column)/columns;
            const float h=y-frame.horizon-frame.slope*(x-.5f);
            const float w=(x-.5f)*aspect;
            const float gain=frame.strength*(1.f-HeatFade(.035f,.235f,std::abs(h)));
            const float a=std::sin(16*w+95*h-3.1f*t+1.1f*std::sin(8*w+21*h-frame.drift*t));
            const float b=std::sin(33*w-147*h+4.7f*t+1.4f*std::sin(43*h+1.6f*t));
            const float c=std::cos(9*w+218*h-6.2f*t+.75f*a);
            auto& upper=strip[2*column+1];
            if(row!=bottom)strip[2*column]=upper;
            upper={x,y,x+gain*(.00048f*a+.00032f*b)/aspect,
                y+gain*(.00142f*a+.00087f*b+.00055f*c)};
        }
        if(row!=bottom)draw(strip.data(),2*(columns+1));
    }
}
