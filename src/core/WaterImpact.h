// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Camera.h"
#include "src/weapons/WeaponTypes.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

inline bool WaterSurfaceImpact(const CWorld& world,
    const CVector& start,const CVector& end,
    float solidFraction,CVector& impact) {
    const float dx=end.x-start.x,dy=end.y-start.y,fall=start.z-end.z;
    if(!world.waterEnabled||!std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(fall)||
        fall<=0||!std::isfinite(solidFraction)||solidFraction<=0)return false;
    float surface=0;
    if(NativeWaterHeight(world,start.x,start.y,surface)&&start.z<=surface)return false;

    // # The collision trace returns 1 for an unobstructed segment. A hit exactly at that endpoint counts, but a tie with solid geometry does not.
    float nearest=solidFraction<1?solidFraction:std::numeric_limits<float>::infinity();
    bool found=false;
    const auto consider=[&](float height) {
        const float t=(start.z-height)/fall;
        if(!(t>0&&t<=1&&t<nearest))return;
        const float x=start.x+dx*t,y=start.y+dy*t;
        float actual=0;
        if(!NativeWaterHeight(world,x,y,actual)||actual!=height)return;
        nearest=t;
        impact={x,y,actual};
        found=true;
    };

    const auto& grid=world.waterGrid;
    const bool pspWaves=world.nativePsp&&world.pspWaterSurface.active;
    if(pspWaves) {
        // # VCS PSP displaces each 2 m square separately. Visit crossed squares in order, including a partial first or last square at the shore.
        const auto nextBoundary=[](float origin,float delta) {
            if(delta==0)return std::numeric_limits<float>::infinity();
            const float edge=std::floor(origin*.5f)*2.0f+(delta>0?2.0f:0.0f);
            return (edge-origin)/delta;
        };
        float tx=nextBoundary(start.x,dx),ty=nextBoundary(start.y,dy);
        const float limit=std::min(1.0f,solidFraction);
        float from=0;
        for(unsigned cell=0;cell<4096&&from<limit&&from<nearest;++cell) {
            const float to=std::min({tx,ty,limit});
            const float mid=(from+to)*.5f;
            if(NativeWaterHeight(world,start.x+dx*mid,start.y+dy*mid,surface))
                consider(surface);
            if(tx==to)tx+=2.0f/std::abs(dx);
            if(ty==to)ty+=2.0f/std::abs(dy);
            from=to;
        }
        if(limit==1&&NativeWaterHeight(world,end.x,end.y,surface))consider(surface);
    } else if(grid.valid) {
        for(size_t index=0;index<grid.heightCount;++index)consider(grid.heights[index]);
        if(world.nativePsp)consider(6.0f);
    } else {
        for(const auto& region:world.water)consider(region.height);
    }
    if(!found)return false;
    uint8_t material=0;
    return TraceNativeGround(world,{impact.x,impact.y,impact.z+.08f},
        {impact.x,impact.y,impact.z-.08f},material)>=1.0f;
}

inline void EmitWaterImpact(std::vector<CParticle>& particles,
    const CVector& impact,bool vcs) {
    if(particles.size()>=2048)return;
    CParticle ring;
    ring.kind=eParticleKind::Water;
    ring.position={impact.x,impact.y,impact.z+.018f};
    ring.nativeVcs=vcs;
    ring.nativeType=77;
    ring.swimmingParticle=true;
    ring.waterSurface=true;
    ring.waterImpulsePending=true;
    ring.size=.18f;
    ring.lifetime=ring.remaining=.55f;
    particles.push_back(ring);

    if(particles.size()>=2048)return;
    CParticle splash;
    splash.kind=eParticleKind::Water;
    splash.position={impact.x,impact.y,impact.z+.035f};
    splash.velocity.z=1.5f;
    splash.nativeVcs=vcs;
    splash.nativeType=37;
    splash.swimmingParticle=true;
    splash.size=.13f;
    splash.lifetime=splash.remaining=.30f;
    particles.push_back(splash);
}
