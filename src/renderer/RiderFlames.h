// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

inline bool RiderHeadLit(float health) {
    return health>=11.f;
}

template<class Runtime>
inline bool BlueRiderFlames(const Runtime& runtime) {
    return runtime.penance.enabled&&runtime.health>=100;
}

enum class eRiderHeadFire { Off, Orange, Blue };

inline eRiderHeadFire RiderHeadFire(float health,bool cutsceneRider,std::string_view scene) {
    // # JERA1 is Vic reporting for duty. The colour override ends with the actor's final frame.
    if(cutsceneRider&&scene=="JERA1")return eRiderHeadFire::Orange;
    if(!RiderHeadLit(health))return eRiderHeadFire::Off;
    return health>=100.f?eRiderHeadFire::Blue:eRiderHeadFire::Orange;
}

inline std::array<float,4> RiderFlameColor(std::array<float,4> warm,bool blue) {
    if(!blue)return warm;
    return {.016f+.72f*warm[2],.055f+.74f*warm[1],warm[0],warm[3]};
}

// # Local +Y faces forward. The origin follows the animated forehead.
template<class Emit>
inline void VisitRiderFlames(CVector center,uint32_t milliseconds,Emit emit,bool blue=false) {
    using Color=std::array<float,4>;
    constexpr float turn=6.28318530718f;
    const float time=float(milliseconds%60000u)*.001f;
    const float wind=.017f*std::sin(time*turn);
    const auto tongue=[&](float angle,float width,float bottom,float height,float radius,
                          float opacity,float wrap,float seed) {
        const float x=std::cos(angle),y=std::sin(angle);
        const float phase=angle*5.f+seed;
        const float pulse=std::sin(time*turn*2+phase);
        const float curl=std::cos(time*turn*3-phase*2);
        const float flicker=std::sin(angle*7.f+time*turn*4.f+seed);
        const float peak=height*(.74f+.14f*pulse+.06f*curl+.06f*flicker);
        const auto vertex=[&](float t,float side,Color color) {
            const float z=bottom+t*peak;
            const float taper=1.f-(.45f+.29f*curl)*t*t*(1.f-.67f*wrap);
            const float cheek=std::clamp(1.f+.85f*std::min(0.f,z),.77f,1.f);
            const float r=radius*taper*cheek;
            const float wave=std::sin(phase+time*turn*2+t*4);
            const float lateral=side*width+(.026f-.013f*wrap)*t*wave;
            color[3]*=opacity;
            emit(CVector{center.x+x*r-y*lateral+wind*t*(1.f-.65f*wrap),
                center.y+y*r*(1.f+.36f*wrap)+x*lateral-.033f*t*t*(1.f-wrap),
                center.z+z},RiderFlameColor(color,blue));
        };
        const Color clear{1.f,.12f,.002f,0};
        const Color ember{1.f,.22f,.012f,.36f};
        const Color hot{1.f,.74f,.17f,.63f+.085f*pulse};
        const Color orange{1.f,.27f,.008f,.44f};
        const Color red{1.f,.073f,.003f,.23f};
        const auto strip=[&](float a,float b,float wa,float wb,Color lower,Color upper) {
            vertex(a,-wa,lower);vertex(a,wa,lower);vertex(b,wb,upper);vertex(b,-wb,upper);
        };
        strip(0,.12f,.60f,.94f,clear,ember);
        strip(.12f,.32f,.94f,1,ember,hot);
        strip(.32f,.59f,1,.66f,hot,orange);
        strip(.59f,.82f,.66f,.31f,orange,red);
        strip(.82f,1,.31f,.012f,red,clear);
    };
    for(int i=0;i<15;++i) {
        const float angle=turn*i/15.f+1.7f;
        tongue(angle,.032f,-.006f+.027f*std::sin(angle),.263f,.112f,.92f,0,9.f);
    }
    for(int i=0;i<9;++i)tongue(turn*i/9.f+.96f,.034f,.042f,.288f,.065f,.9f,0,5.f);
    // # Two staggered rows rise from the jaw and nape, leaving the eye sockets legible.
    for(int layer=0;layer<2;++layer)for(int i=0;i<25;++i) {
        const float angle=turn*(i+.35f*layer)/25.f;
        const float forward=std::sin(angle);
        const float face=std::clamp((forward-.34f)/.60f,0.f,1.f);
        const float bottom=-.161f+layer*.078f+.014f*std::cos(5.f*angle);
        const float rise=(layer?.230f:.212f)*(1.f-.46f*face);
        const float opacity=(layer?.81f:.92f)*(1.f-.955f*face*face);
        tongue(angle,.028f,bottom,rise,.132f,opacity,1.f,3.7f+layer*5.83f);
    }
}
