// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <cstddef>
#include <vector>

struct CVcsRainShelters {
    std::vector<std::array<int16_t,6>> bounds;

    void load(const std::vector<uint8_t>& bytes) {
        bounds.clear();
        if(bytes.size()<0xa0)return;
        const auto word=[&](size_t at) { return uint16_t(bytes[at]|uint16_t(bytes[at+1])<<8); };
        const auto dword=[&](size_t at) { return uint32_t(word(at))|uint32_t(word(at+2))<<16; };
        const size_t count=dword(0x98),base=dword(0x9c);
        if(base<0xa0||base>bytes.size()||count>(bytes.size()-base)/16)return;
        for(size_t index=0;index<count;++index) {
            const size_t record=base+index*16;
            if(!(word(record+12)&8))continue;
            std::array<int16_t,6> box{};
            for(size_t i=0;i<box.size();++i)box[i]=int16_t(word(record+i*2));
            bounds.push_back(box);
        }
    }

    bool contains(const std::array<float,3>& point) const {
        for(const auto& box:bounds)
            if(point[0]>box[0]&&point[0]<box[1]&&point[1]>box[2]&&point[1]<box[3]&&
                point[2]>box[4]&&point[2]<box[5])return true;
        return false;
    }
};

struct CVcsLightning {
    bool burst=false,flash=false,cameraSheltered=false,playerSheltered=false;
    bool initialized=false;
    uint32_t frame=0,changedAt=0,randomState=1;

    template<class Random>
    void update(uint32_t nextFrame,uint32_t milliseconds,bool rainy,
        const CVcsRainShelters& shelters,const std::array<float,3>& camera,
        const std::array<float,3>& player,Random random) {
        if(initialized&&nextFrame<frame)*this={};
        if(initialized&&nextFrame==frame)return;
        const auto passedPhase=[&](uint32_t phase) {
            return !initialized||nextFrame-frame>((nextFrame-phase)&7u);
        };
        if(passedPhase(2))cameraSheltered=shelters.contains(camera);
        if(passedPhase(6))playerSheltered=shelters.contains(player);
        initialized=true;
        frame=nextFrame;
        if(!rainy||cameraSheltered||playerSheltered) {
            burst=false;flash=false;
        } else if(!burst) {
            flash=(random(randomState)&0xffffu)<200u;
            if(flash) {burst=true;changedAt=milliseconds;}
        } else if((random(randomState)&0xffu)<32u) {
            burst=false;flash=false;
        } else if(milliseconds-changedAt>=51u) {
            const bool nextFlash=(random(randomState)&1u)!=0;
            if(flash!=nextFlash)changedAt=milliseconds;
            flash=nextFlash;
        }
    }
};
