// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/events/winter/ChristmasSnowBox.h"
#include "TransparentRender.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

inline uint32_t ChristmasSnowBoxHash(uint32_t value) {
    value^=value>>16;value*=0x7feb352du;
    value^=value>>15;value*=0x846ca68bu;
    return value^(value>>16);
}

inline bool ChristmasSnowBoxDrawable(const CChristmasSnowBox& box,
    const CVector& cameraEye) {
    if(!box.valid||!box.interior)return false;
    const std::array<float,3> low{box.minimum.x,box.minimum.y,box.minimum.z};
    const std::array<float,3> high{box.maximum.x,box.maximum.y,box.maximum.z};
    for(size_t axis=0;axis<low.size();++axis)
        if(!std::isfinite(low[axis])||!std::isfinite(high[axis])||
            !std::isfinite(high[axis]-low[axis])||high[axis]-low[axis]<.1f)return false;
    return std::isfinite(cameraEye.x)&&std::isfinite(cameraEye.y)&&std::isfinite(cameraEye.z);
}

template<class Flake>
void VisitChristmasSnowShells(const CChristmasSnowBox& box,uint32_t milliseconds,
    const CVector& cameraEye,const Flake& flake) {
    if(!ChristmasSnowBoxDrawable(box,cameraEye))return;
    const double seconds=double(milliseconds)*.001;
    const auto fraction=[](double value) {return float(value-std::floor(value));};
    const auto point=[](const std::array<float,3>& value) {
        return CVector{value[0],value[1],value[2]};
    };
    // # Both shells stay outside the fitted room; nothing falls through its walls.
    for(unsigned layer=0;layer<2;++layer) {
        const float padding=layer==0?0.0f:1.5f;
        const std::array<float,3> low{box.minimum.x-padding,box.minimum.y-padding,box.minimum.z-padding};
        const std::array<float,3> high{box.maximum.x+padding,box.maximum.y+padding,box.maximum.z+padding};
        for(unsigned face=0;face<6;++face) {
            const unsigned fixed=face/2,horizontal=fixed==0?1:0,vertical=fixed==2?1:2;
            const float width=high[horizontal]-low[horizontal],height=high[vertical]-low[vertical];
            const double area=double(width)*height;
            const unsigned count=unsigned(std::clamp(std::ceil(area*(layer==0?1.25:.75)),24.0,768.0));
            for(unsigned index=0;index<count;++index) {
                const uint32_t seed=ChristmasSnowBoxHash(index+1u+face*4099u+layer*65537u);
                const float startX=float(seed&65535u)/65536.0f;
                const float startY=float(seed>>16)/65536.0f;
                const float variation=float(ChristmasSnowBoxHash(seed)&65535u)/65535.0f;
                const float drift=.08f+.12f*variation,fall=.45f+.75f*variation;
                const float x=width*fraction(startX+seconds*drift/width);
                const float y=fixed==2?height*fraction(startY+seconds*.10/height):
                    height*(1.0f-fraction(startY+seconds*fall/height));
                std::array<float,3> center=low;
                center[fixed]=(face&1u)?high[fixed]:low[fixed];
                center[horizontal]+=x;center[vertical]+=y;
                const float distance=std::hypot(center[0]-cameraEye.x,center[1]-cameraEye.y,center[2]-cameraEye.z);
                const float radius=std::clamp(.028f+distance*.0008f,.028f,.11f)*(1.0f+.65f*variation);
                const float edge=std::min({x,width-x,y,height-y});
                float alpha=(layer==0?.65f:.43f)*std::clamp(edge/.3f,0.0f,1.0f);
                if(fixed==2) {
                    const float crossing=fraction(startY+seconds*(.35f+.25f*variation));
                    alpha*=std::sin(crossing*3.14159265358979323846f);
                }
                if(alpha<.001f)continue;
                // # Keep the full textured quad outside the fitted room, even at the inner shell.
                center[fixed]+=(face&1u?1.0f:-1.0f)*(radius*1.5f+.05f);
                flake(point(center),radius,alpha,seed,horizontal,vertical);
            }
        }
    }
}

// # Retain the legacy vertex visitor for callers of the original box renderer.
template<class Vertex>
void VisitChristmasSnowBox(const CChristmasSnowBox& box,uint32_t milliseconds,
    const CVector& cameraEye,const Vertex& vertex) {
    VisitChristmasSnowShells(box,milliseconds,cameraEye,
        [&](const CVector& center,float radius,float alpha,uint32_t,
            unsigned horizontal,unsigned vertical) {
            const std::array<float,3> origin{center.x,center.y,center.z};
            std::array<CVector,4> corners;
            constexpr std::array<std::array<float,2>,4> offsets{{{-1,-1},{1,-1},{1,1},{-1,1}}};
            for(size_t corner=0;corner<corners.size();++corner) {
                auto position=origin;
                position[horizontal]+=offsets[corner][0]*radius;
                position[vertical]+=offsets[corner][1]*radius;
                corners[corner]={position[0],position[1],position[2]};
            }
            for(size_t corner=0;corner<corners.size();++corner) {
                vertex(center,alpha);
                vertex(corners[corner],0.0f);
                vertex(corners[(corner+1u)%corners.size()],0.0f);
            }
        });
}

// # Include after the platform's GL declarations and Windows GL-to-DX dispatch.
template<class SelectTexture>
void VcsDrawChristmasSnowBox(const CChristmasSnowBox& box,uint32_t milliseconds,
    const CVector& cameraEye,bool multitexture,const SelectTexture& selectTexture) {
    if(!ChristmasSnowBoxDrawable(box,cameraEye))return;
    glPushAttrib(GL_LIGHTING_BIT);
    const auto state=VcsBeginTransparentPass(multitexture,selectTexture);
    glShadeModel(GL_SMOOTH);
    glBegin(GL_TRIANGLES);
    VisitChristmasSnowBox(box,milliseconds,cameraEye,[](const CVector& position,float alpha) {
        glColor4f(.92f,.96f,1.0f,alpha);
        glVertex3f(position.x,position.y,position.z);
    });
    glEnd();
    VcsEndTransparentPass(state,selectTexture);
    glPopAttrib();
}
