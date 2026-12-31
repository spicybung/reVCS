// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "ScriptCorona.h"
#include <map>
#include <utility>

struct CScriptCoronaRegistration {
    std::array<float,3> position{};
    std::array<uint8_t,3> color{};
    float size=1;
    int type=0,flareType=0;
};

struct CScriptCoronaSlot {
    CScriptCoronaRegistration corona;
    float alpha=0,range=150;
    bool registered=false;
};

struct CScriptCoronaFrame {
    using Key=std::pair<uintptr_t,int32_t>;
    std::map<Key,CScriptCoronaSlot> slots;
    uint32_t milliseconds=0;
    bool initialized=false,vcs=true;
};

template<class Retained,class Transient>
void UpdateScriptCoronaFrame(CScriptCoronaFrame& frame,const Retained& retained,
    const Transient& transient,bool vcs,uint32_t milliseconds,float nativeTimeStep,
    const float* view,const float* projection) {
    if((frame.initialized&&milliseconds<frame.milliseconds)||frame.vcs!=vcs)frame={};
    const float elapsed=float(milliseconds-frame.milliseconds)/1000.0f;
    const bool newTick=milliseconds!=frame.milliseconds;
    const float change=(newTick?15.0f*std::max(0.0f,nativeTimeStep):0.0f);
    frame.vcs=vcs;frame.milliseconds=milliseconds;frame.initialized=true;
    for(auto& entry:frame.slots)entry.second.registered=false;
    const auto registerCorona=[&](CScriptCoronaFrame::Key key,const auto& corona,float range) {
        if(!CoronaInRegistrationRange(corona.position,view,range))return;
        if(!frame.slots.count(key)) {
            CCoronaProjection projected;
            if(frame.slots.size()>=56||!ProjectCorona(corona.position,view,projection,projected,range)||
                !projected.onScreen)return;
        }
        auto& slot=frame.slots[key];
        slot.corona={corona.position,corona.color,corona.size,corona.type,corona.flareType};
        slot.range=range;slot.registered=true;
    };
    {
        for(auto entry=retained.rbegin();entry!=retained.rend();++entry)
            registerCorona({1,entry->first},entry->second,450);
    }
    for(const auto& entry:transient)registerCorona(entry.first,entry.second,150.f);
    for(auto entry=frame.slots.begin();entry!=frame.slots.end();) {
        auto& slot=entry->second;
        CCoronaProjection projected;
        const bool onScreen=slot.registered&&ProjectCorona(slot.corona.position,view,projection,
            projected,slot.range)&&projected.onScreen;
        const float nextAlpha=std::clamp(slot.alpha+(onScreen?change:-change),0.0f,255.0f);
        slot.alpha=float(uint8_t(nextAlpha));
        if(!onScreen&&slot.alpha<=0)entry=frame.slots.erase(entry);else ++entry;
    }
}

struct CScriptCoronaSprite {
    std::array<float,3> position{},color{};
    float halfWidth=0,halfHeight=0,rotation=0;
    int texture=0;
};

template<class DrawSprite>
void ForEachScriptCoronaSprite(const CScriptCoronaFrame& frame,
    const float* view,const float* projection,int viewportHeight,float spriteSize,float fogginess,
    DrawSprite draw) {
    if(viewportHeight<=0||std::fabs(projection[5])<1.0e-6f)return;
    for(const auto& entry:frame.slots) {
        const auto& slot=entry.second;
        const auto& corona=slot.corona;
        CCoronaProjection projected;
        if(!ProjectCorona(corona.position,view,projection,projected,slot.range))continue;
        const float alpha=slot.alpha/255.0f*CoronaDistanceFade(projected.depth,slot.range);
        if(alpha<=0)continue;
        const uint8_t nativeAlpha=CoronaFadedAlpha(uint8_t(slot.alpha),projected.depth,slot.range);
        const float fogScale=CoronaFogScale(projected.depth,fogginess);
        const float registeredSize=(corona.size>0?corona.size*spriteSize:-corona.size);
        const float projectionScale=2/std::fabs(projection[5]);
        const float size=(registeredSize)*projected.depthScale*projectionScale*fogScale;
        CScriptCoronaSprite sprite;
        sprite.position=projected.center;sprite.texture=corona.type;
        sprite.halfWidth=size*(corona.type==8?6.5f:1);
        sprite.halfHeight=size*(corona.type==8?.15f:1);
        sprite.rotation=corona.type==8?0:20.0f/projected.depth;
        sprite.color=CoronaSpriteColor(CoronaFogColor(corona.color,fogScale),
            nativeAlpha,projected.biasedDepth,corona.type!=8);
        draw(sprite);
        size_t count=0;
        const auto& flares=CoronaFlares(corona.flareType,count,frame.vcs);
        for(size_t index=0;index<count;++index) {
            const auto& flare=flares[index];
            CScriptCoronaSprite ghost;
            const float x=projected.cameraX*(flare.position-1)*projected.depthScale;
            const float y=projected.cameraY*(flare.position-1)*projected.depthScale;
            for(size_t axis=0;axis<3;++axis)
                ghost.position[axis]=projected.center[axis]+view[axis*4]*x+view[axis*4+1]*y;
            ghost.halfWidth=ghost.halfHeight=8*flare.size*projected.biasedDepth/
                ((448)*std::fabs(projection[5]));
            ghost.texture=flare.texture;
            ghost.color=CoronaFlareColor(corona.color,nativeAlpha,flare);
            draw(ghost);
        }
    }
}
