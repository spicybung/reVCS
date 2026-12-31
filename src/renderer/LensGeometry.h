// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/renderer/effects/ScreenDroplets.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

struct CLensVertex {
    std::array<float,2> position,mask,scene;
    std::array<float,4> color;
};

inline std::vector<CLensVertex> LensVertices(const CScreenDroplets& simulation,
        int width,int height,bool renderEmissive=false) {
    std::vector<CLensVertex> result;
    if(width<=0||height<=0)return result;
    result.reserve((simulation.count()+simulation.trailCount())*6);
    const float scale=float(height)/480.0f;
    const auto quad=[&](float x,float y,float acrossX,float acrossY,float alongX,float alongY,
            unsigned kind,uint32_t seed,float life,float opacity) {
        const std::array<float,4> attributes{float(kind)/8.f,float(seed%65521u)/65521.f,
            std::clamp(life,0.f,1.f),std::clamp(opacity,0.f,1.f)};
        constexpr float corners[][2]={{-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1}};
        for(const auto& corner:corners) {
            const float u=corner[0],v=corner[1];
            const float px=x+u*acrossX+v*alongX,py=y+u*acrossY+v*alongY;
            result.push_back({{px,py},{u*.5f+.5f,v*.5f+.5f},{px/width,1.f-py/height},attributes});
        }
    };
    for(const auto& trail:simulation.trails())if(trail.active&&trail.lifetime>0) {
        const float dx=trail.endX-trail.startX,dy=trail.endY-trail.startY;
        const float distance=std::hypot(dx,dy);
        if(distance<.1f)continue;
        const float life=std::clamp(trail.age/trail.lifetime,0.f,1.f);
        const float half=std::max(.45f,trail.width*scale*.5f)*(1.f-.42f*life);
        const float reach=.5f*distance+std::min(half,.32f*distance);
        const bool blood=trail.liquid==eScreenLiquid::Blood;
        quad((trail.startX+trail.endX)*.5f,(trail.startY+trail.endY)*.5f,
            dy*half/distance,-dx*half/distance,dx*reach/distance,dy*reach/distance,
            blood?3:2,trail.visualSeed,life,(1.f-life)*(blood?.69f:.62f));
    }
    for(const auto& drop:simulation.droplets())if(drop.active&&drop.color[3]) {
        if(drop.emissive()&&!renderEmissive)continue;
        const float life=std::clamp(drop.age/std::max(drop.lifetime,.001f),0.f,1.f);
        const float speed=std::hypot(drop.velocityX,drop.velocityY);
        const bool water=drop.liquid==eScreenLiquid::Water;
        const float flow=water?speed/(speed+8.f):std::clamp(speed/140.f,0.f,1.f);
        float ax=std::sin(drop.rotation)*(1.f-flow),ay=std::cos(drop.rotation)*(1.f-flow);
        if(speed>.001f){ax+=flow*drop.velocityX/speed;ay+=flow*drop.velocityY/speed;}
        const float length=std::hypot(ax,ay);
        if(length>.001f){ax/=length;ay/=length;}else{ax=0;ay=1;}
        const float radius=std::max(.75f,drop.size*scale*.5f);
        const float irregularity=float(drop.visualSeed>>16)/65535.f;
        const float stretch=water?1.03f+.19f*irregularity+.84f*speed/(speed+35.f):1.f+.48f*flow;
        unsigned kind=drop.liquid==eScreenLiquid::Blood?1:0;
        if(drop.emissive())kind=drop.liquid==eScreenLiquid::Lava?5:4;
        quad(drop.x,drop.y,ay*radius/stretch,-ax*radius/stretch,ax*radius*stretch,ay*radius*stretch,
            kind,drop.visualSeed,life,float(drop.color[3])/255.f);
    }
    return result;
}
