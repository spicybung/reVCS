// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace VcsRainbow {

inline float fade(float start,float end,float value) {
    const float t=std::clamp((value-start)/(end-start),0.0f,1.0f);
    return t*t*(3.0f-2.0f*t);
}

enum class Game { None, Vcs };
enum class Kind { None, Vice, Night };

inline bool clearWeather(Game game,unsigned weather) {
    return weather==0 || weather==4 || (game==Game::Vcs&&weather==7);
}
inline bool unsettled(Game game,unsigned weather) {
    return weather==2 || weather==5 || (game==Game::Vcs&&weather==1);
}
inline Kind kindFor(Game game,float hour) {
    if(hour>=7.f&&hour<20.f) return game==Game::Vcs?Kind::Vice:Kind::None;
    if(game==Game::Vcs&&(hour>=21.f||hour<5.f)) return Kind::Night;
    return Kind::None;
}
inline unsigned chance(Kind kind) {
    return kind==Kind::Vice?6u:(kind==Kind::Night?2u:0u);
}

struct Observation {
    Game game=Game::None;
    bool enabled=false;
    unsigned previous=0,current=0;
    float blend=0,hour=12;
    uint32_t milliseconds=0,sessionSeed=0;
};

class WeatherBow {
public:
    void observe(const Observation& in) {
        if(in.game==Game::None||!std::isfinite(in.blend)||!std::isfinite(in.hour)) {
            *this={}; return;
        }
        const float blend=std::clamp(in.blend,0.f,1.f);
        if(!initialized||game!=in.game||in.milliseconds<lastTime) {
            *this={};
            initialized=true;
            random=in.sessionSeed;
        } else if(current!=in.current||previous!=in.previous) {
            selected=Kind::None;
            const bool mixed=in.game==Game::Vcs&&in.previous!=in.current;
            const auto from=mixed?in.previous:current;
            if(in.enabled&&clearWeather(in.game,in.current)&&unsettled(in.game,from)&&
               (!mixed||(in.previous==current&&blend<.5f))) {
                const Kind candidate=kindFor(in.game,in.hour);
                if(candidate!=Kind::None) {
                    // # Independent from native gameplay/weather RNG. Exactly one roll per clearing.
                    random+=0x9e3779b9u;
                    uint32_t bits=random^(candidate==Kind::Night?0x3d2af265u:0u);
                    bits=(bits^(bits>>16))*0x21f0aaadu;
                    bits=(bits^(bits>>15))*0x735a2d97u;
                    bits^=bits>>15;
                    if((uint64_t(bits)*100u>>32)<chance(candidate)) selected=candidate;
                    nativeBlend=mixed;
                    started=in.milliseconds;
                }
            }
        } else if(blend<lastBlend&&nativeBlend) {
            selected=Kind::None;
        }

        if((nativeBlend&&blend>=.5f)||(!nativeBlend&&in.milliseconds-started>=25000u)||
           kindFor(in.game,in.hour)!=selected)
            selected=Kind::None;
        game=in.game;
        lastBlend=blend;
        lastTime=in.milliseconds;
        previous=in.previous;
        current=in.current;
        visible=in.enabled&&selected!=Kind::None;
    }

    Kind kind() const { return visible?selected:Kind::None; }
    float opacity() const {
        if(!visible) return 0.f;
        if(nativeBlend) return fade(.025f,.12f,lastBlend)*(1.f-fade(.27f,.5f,lastBlend));
        const float seconds=float(lastTime-started)*.001f;
        return fade(0.f,3.f,seconds)*(1.f-fade(13.f,25.f,seconds));
    }

private:
    Game game=Game::None;
    Kind selected=Kind::None;
    bool initialized=false,visible=false,nativeBlend=false;
    unsigned previous=0,current=0;
    uint32_t random=0,lastTime=0,started=0;
    float lastBlend=0;
};

using Vec3=std::array<float,3>;
inline constexpr unsigned SpectrumSteps=16, ArcSteps=64;
inline constexpr float HalfWidth=.031f, Angle=.733f;

// # Violet inside, red outside, with distinct intermediate orange/cyan/blue hues.
inline Vec3 spectrum(Kind kind,float width) {
    constexpr std::array<Vec3,9> colors{{
        {{.55f,.14f,1.f}},{{.32f,.24f,1.f}},{{.12f,.47f,1.f}},
        {{.13f,.88f,1.f}},{{.20f,.96f,.46f}},{{.83f,1.f,.22f}},
        {{1.f,.84f,.19f}},{{1.f,.47f,.12f}},{{1.f,.19f,.22f}}
    }};
    const float band=std::clamp(width,0.f,1.f)*float(colors.size()-1);
    const unsigned index=std::min(unsigned(band),unsigned(colors.size()-2));
    Vec3 result{};
    for(unsigned channel=0;channel<3;++channel)
        result[channel]=colors[index][channel]+(colors[index+1][channel]-colors[index][channel])*(band-index);
    if(kind==Kind::Night) {
        result[0]*=.59f; result[1]*=.78f; result[2]*=.88f;
    }
    return result;
}
inline float bandOpacity(Kind kind,float width) {
    const float edge=.19f;
    return (kind==Kind::Night?.28f:.55f)*
        fade(0.f,edge,width)*fade(0.f,edge,1.f-width);
}

struct ArcFrame {
    Vec3 center{},right{},up{};
};
inline ArcFrame frame(Vec3 light) {
    const float horizontal=std::hypot(light[0],light[1]);
    const float x=horizontal>.0001f?-light[0]/horizontal:0.f;
    const float y=horizontal>.0001f?-light[1]/horizontal:1.f;
    // # A full-sized game bow remains recognizable at midday while its azimuth still follows the anti-solar (or anti-lunar) bearing.
    const float elevation=-std::clamp(std::atan2(std::abs(light[2]),horizontal),.075f,.37f);
    const float h=std::cos(elevation), z=std::sin(elevation);
    return {{x*h,y*h,z},{-y,x,0.f},{-x*z,-y*z,h}};
}
inline Vec3 point(const ArcFrame& f,float along,float width) {
    const float theta=(along-.5f)*3.14159265359f;
    const float angle=Angle+(width-.5f)*2.f*HalfWidth;
    const float a=std::cos(angle),b=std::sin(angle)*std::sin(theta),c=std::sin(angle)*std::cos(theta);
    return {a*f.center[0]+b*f.right[0]+c*f.up[0],
        a*f.center[1]+b*f.right[1]+c*f.up[1],
        a*f.center[2]+c*f.up[2]};
}
inline float horizonOpacity(float elevation) { return fade(.01f,.075f,elevation); }

}
