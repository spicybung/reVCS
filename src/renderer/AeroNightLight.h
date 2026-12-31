// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "AeroCelestial.h"
#include "AeroQuality.h"

struct CAeroNightLight {
    std::array<float,3> direction{},direct{},ambient{};
    float visibility=0,shadowStrength=0;
    bool active=false;
};

template<class Sky>
inline CAeroNightLight VcsAeroNightLight(const Sky& sky) {
    CAeroNightLight moon;
    if(!std::isfinite(sky.sunDirectionZ)||!std::isfinite(sky.moon.a)||!std::isfinite(sky.rainIntensity)||
        !std::isfinite(sky.cloudOpacity)||!std::isfinite(sky.shadowStrength))return moon;
    const std::array<float,3> position{sky.moonDirectionX,sky.moonDirectionY,sky.moonDirectionZ};
    const float length=std::hypot(position[0],position[1],position[2]);
    if(!std::isfinite(length)||length<.0001f)return moon;
    for(unsigned i=0;i<3;++i)moon.direction[i]=position[i]/length;
    const std::array<float,3> color{sky.moon.r,sky.moon.g,sky.moon.b};
    for(float channel:color)if(!std::isfinite(channel))return moon;
    const auto celestial=VcsAeroCelestial(sky.sunDirectionZ,moon.direction[2],sky.moon.a,sky.rainIntensity);
    // # The native PS2 moon stays near 8.5 degrees. Its RGB carries the fractional phase/weather brightness while its alpha is a binary flag.
    const float elevation=AeroSmoothUnit((moon.direction[2]-.008f)/.14f);
    const float cloud=AeroSmoothUnit((std::clamp(sky.cloudOpacity,0.0f,1.0f)-.20f)/.80f);
    const float rain=std::clamp(sky.rainIntensity,0.0f,1.0f);
    const float transmission=(1-.78f*cloud)*(1-.63f*rain);
    const float candidate=std::clamp(sky.moon.a,0.0f,1.0f)*elevation*celestial.night*transmission;
    const float luminance=.2126f*color[0]+.7152f*color[1]+.0722f*color[2];
    const float moonEnergy=.48f*candidate*luminance;
    // # Use the actual lunar direction only after the waning sun has become dim. A bright moon must not switch off a still-bright sun at the crossover.
    constexpr float lastSunlight=.025f;
    if(moonEnergy<=celestial.sun||moonEnergy<=.0001f||celestial.sun>=lastSunlight)return moon;
    const float handoff=AeroSmoothUnit((moonEnergy-celestial.sun)/.035f)*
        AeroSmoothUnit(1.0f-celestial.sun/lastSunlight);
    moon.active=true;
    moon.visibility=candidate*handoff;
    const float authoredContrast=std::clamp(sky.shadowStrength/255.0f,0.0f,1.0f);
    moon.shadowStrength=handoff*transmission*elevation*std::clamp(2.1f*luminance*sky.moon.a,0.0f,1.0f)*
        (.50f+.50f*authoredContrast);
    const std::array<float,3> cool{.88f,.94f,1.0f};
    const std::array<float,3> ambient{sky.objectAmbient.r,sky.objectAmbient.g,sky.objectAmbient.b};
    const std::array<float,3> horizon{sky.horizon.r,sky.horizon.g,sky.horizon.b};
    for(unsigned i=0;i<3;++i) {
        moon.direct[i]=color[i]*cool[i]*.48f*moon.visibility;
        moon.ambient[i]=std::max(ambient[i],std::clamp(horizon[i],0.0f,1.0f)*.15f*celestial.night);
    }
    return moon;
}

struct CAeroMoonShadowFrame {
    std::array<float,16> view{},projection{};
    float depthHalfExtent=0;
};

inline CAeroMoonShadowFrame AeroMoonShadowFrame(const std::array<float,3>& focus,
    const std::array<float,3>& direction,float radius,int resolution) {
    CAeroMoonShadowFrame result;
    if(radius<=0||!std::isfinite(radius)||resolution<=0)return result;
    const float len=std::hypot(direction[0],direction[1],direction[2]);
    if(!std::isfinite(len)||len<.0001f||direction[2]<=0)return result;
    const float x=direction[0]/len,y=direction[1]/len,z=direction[2]/len;
    // # This orthonormal basis is continuous from the horizon through zenith.
    const float a=1/(1+z),b=-x*y*a;
    const std::array<float,3> right{1-x*x*a,b,-x},up{b,1-y*y*a,-y},forward{x,y,z};
    const auto center=AeroShadowCenter(focus,right,up,radius,resolution);
    const auto dot=[&](const auto& v){return v[0]*center[0]+v[1]*center[1]+v[2]*center[2];};
    result.view={right[0],up[0],x,0,right[1],up[1],y,0,right[2],up[2],z,0,-dot(right),-dot(up),-dot(forward),1};
    // # Keep near buildings on either side of the focus in range, without spending most of the depth precision on the empty sky behind them.
    result.depthHalfExtent=radius*2.5f;
    result.projection={1/radius,0,0,0,0,1/radius,0,0,0,0,-1/result.depthHalfExtent,0,0,0,0,1};
    return result;
}
