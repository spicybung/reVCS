// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/textures/Texture.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace VcsAlexiaSkin {

enum class Raster { Other, BareSkin, Foot, HispanicFace, BlackFace, BlondeFace, HattedFace };

inline Raster raster(std::string_view name) {
    if(name=="hfobe_head")return Raster::HispanicFace;
    if(name=="bfybe_head")return Raster::BlackFace;
    if(name=="wfybe_head")return Raster::BlondeFace;
    if(name=="wfobe_head")return Raster::HattedFace;
    for(auto bare:{"hfobe_limbs","bfybe_limbs","wfybe_limbs","wfobe_limbs",
            "hfobe_flesh","bfybe_flesh","wfybe_flesh","wfobe_flesh",
            "hispanic_hand_base_32","black_hand_base_32","white_hand_base_32"})
        if(name==bare)return Raster::BareSkin;
    for(auto foot:{"hfobe_foot","bfybe_foot","wfybe_foot","wfobe_foot"})
        if(name==foot)return Raster::Foot;
    return Raster::Other;
}

struct Uv { float u,v; };
template<size_t N>
inline bool inside(float u,float v,const std::array<Uv,N>& polygon) {
    bool in=false;
    for(size_t i=0,j=N-1;i<N;j=i++) {
        const auto a=polygon[i],b=polygon[j];
        if((a.v>v)!=(b.v>v)&&u<(b.u-a.u)*(v-a.v)/(b.v-a.v)+a.u)in=!in;
    }
    return in;
}

inline bool portrait(Raster region,float u,float v,const uint8_t* color) {
    static constexpr std::array<Uv,18> hispanic{{{0,43},{11,41},{17,39},{15,36},{13,34},{13,28},
        {16,26},{19,27},{20,32},{24,31},{24,25},{26,21},{32,17},{43,16},{48,14},{64,15},{65,65},{-1,65}}};
    static constexpr std::array<Uv,15> dark{{{8,54},{14,51},{18,46},{18,35},{20,33},
        {24,33},{25,26},{27,19},{31,16},{39,14},{52,13},{65,13},{65,65},{8,65},{8,58}}};
    static constexpr std::array<Uv,15> blonde{{{8,64},{8,52},{15,48},{18,44},{18,39},{20,36},
        {21,34},{24,35},{24,26},{26,20},{31,16},{39,14},{65,13},{65,65},{8,65}}};
    static constexpr std::array<Uv,15> hatted{{{0,45},{10,43},{15,40},{16,35},{19,33},
        {20,34},{21,36},{23,35},{24,29},{28,24},{35,20},{47,15},{65,12},{65,65},{-1,65}}};
    const bool face=region==Raster::HispanicFace?inside(u,v,hispanic):
        region==Raster::BlackFace?inside(u,v,dark):
        region==Raster::BlondeFace?inside(u,v,blonde):inside(u,v,hatted);
    if(!face)return false;
    if(region==Raster::BlondeFace&&color[0]*79<color[1]*100)return false;
    if((region==Raster::HispanicFace||region==Raster::HattedFace)&&color[0]<47)return false;
    if(region==Raster::BlackFace&&color[0]<18)return false;
    static constexpr std::array<Uv,8> eye{{{39,25},{43,23},{51,23},{56,25},{58,27},{54,30},{47,31},{41,29}}};
    static constexpr std::array<Uv,6> brow{{{40,22},{44,20},{52,20},{58,22},{57,23},{45,22}}};
    static constexpr std::array<Uv,6> lips{{{51,44},{55,42},{65,41},{65,48},{56,48},{52,46}}};
    const float eyeY=v-(region==Raster::BlackFace?1.5f:0.f);
    if(inside(u,eyeY,eye)||inside(u,eyeY,brow))return false;
    return !inside(u,v,lips);
}

inline bool recolor(Raster region,const RgbaImage& source,RgbaImage& result) {
    if(region==Raster::Other||source.width<=0||source.height<=0||
        source.rgba.size()!=size_t(source.width)*size_t(source.height)*4)return false;
    result=source;
    for(int y=0;y<source.height;++y)for(int x=0;x<source.width;++x) {
        const size_t i=(size_t(y)*source.width+x)*4;
        const uint8_t* rgb=&source.rgba[i];
        if(!rgb[3])continue;
        if(region==Raster::Foot) {
            if(rgb[0]<rgb[1]+4||rgb[1]<rgb[2]+2)continue;
        } else if(region!=Raster::BareSkin&&
            !portrait(region,64.f*(x+.5f)/source.width,64.f*(y+.5f)/source.height,rgb))continue;
        const unsigned luma=(54u*rgb[0]+183u*rgb[1]+19u*rgb[2]+128u)>>8;
        result.rgba[i]=uint8_t((luma*200u+128u)/256u+8u);
        result.rgba[i+1]=uint8_t((luma*226u+128u)/256u+16u);
        result.rgba[i+2]=uint8_t(std::min(255u,(luma*242u+128u)/256u+28u));
    }
    return true;
}
}
