// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace LeedsVehiclePaint {
inline int marker(uint32_t color) {
    const auto rgb=color&0xffffffu;
    if(rgb==0x00ff3cu||rgb==0xff00ffu)return 0;
    if(rgb==0xaf00ffu||rgb==0x00ffffu)return 1;
    return -1;
}

inline bool contains(std::string_view name,std::string_view word) {
    return std::search(name.begin(),name.end(),word.begin(),word.end(),[](char a,char b) {
        return (a>='A'&&a<='Z'?a+32:a)==b;
    })!=name.end();
}

inline bool fixedSurface(std::string_view name) {
    for(auto word:{"glass","shatter","window","light","lamp","siren","tyre","tire","license",
                   "plate","interior","decal","badge","seat","tread","rubber","windscreen","shadow"})
        if(contains(name,word))return true;
    return false;
}

inline bool body(std::string_view name) {
    for(auto word:{"body","paint","grunge","chassis","bonnet","door","boot","fairing","tank","fender"})
        if(contains(name,word))return true;
    return false;
}

inline bool trim(std::string_view name) {
    for(auto word:{"chrome","exhaust","bump","metaltrim","grille","alloy","rim_","fork","handlebar","silencer"})
        if(contains(name,word))return true;
    return false;
}

// # Keep native pointers authoritative. A shared texture can have several paint slots.
template<class Names,class Faces>
void complete(std::vector<int8_t>& slots,const Names& names,const std::vector<uint32_t>& colors,const Faces& faces) {
    slots.resize(std::max(names.size(),colors.size()),-1);
    std::vector<unsigned> uses(slots.size());
    std::vector<int8_t> part(slots.size(),-1);
    for(const auto& face:faces) {
        const auto i=face.materialIndex;
        if(i>=slots.size()||face.vehicleWheel||slots[i]>=0)continue;
        if(uses[i]++==0) {
            if(trim(face.vehiclePart))part[i]=1;
            else if(body(face.vehiclePart))part[i]=0;
        }
    }
    size_t best=slots.size();
    for(size_t i=0;i<slots.size();++i) {
        if(slots[i]>=0)continue;
        const auto color=i<colors.size()?colors[i]:0xffffffffu;
        const std::string_view name=i<names.size()?std::string_view(names[i]):std::string_view{};
        if((color>>24)!=255||fixedSurface(name))continue;
        const int tag=marker(color);
        if(tag>=0)slots[i]=int8_t(tag);
        else if(!uses[i])continue;
        else if(trim(name))slots[i]=1;
        else if(body(name))slots[i]=part[i]==1?1:0;
        else if(best==slots.size()||part[i]>part[best]||
            (part[i]==part[best]&&uses[i]>uses[best]))best=i;
    }
    // # Unmarked single-atlas conversions still need a primary panel.
    if(best<slots.size()&&std::find(slots.begin(),slots.end(),0)==slots.end())slots[best]=0;
}
}
