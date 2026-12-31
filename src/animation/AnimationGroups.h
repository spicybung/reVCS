// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "AnimManager.h"
#include "src/modelinfo/NativeLayout.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <initializer_list>
#include <string>
#include <string_view>

struct CAnimationAssociation {
    std::string name;
    uint16_t flags=0;
};
struct CAnimationGroup {
    std::string name,bank;
    std::map<uint32_t,CAnimationAssociation> associations;
};
struct CAnimationGroups {
    std::map<uint32_t,CAnimationGroup> groups;
    bool vcsLayout=false;
    static std::string key(std::string value) {
        std::transform(value.begin(),value.end(),value.begin(),[](unsigned char ch){return char(std::tolower(ch));});
        return value;
    }
    static bool matchesKey(std::string_view value,std::string_view normalized) {
        if(value.size()!=normalized.size())return false;
        for(size_t index=0;index<value.size();++index)
            if(char(std::tolower(static_cast<unsigned char>(value[index])))!=normalized[index])return false;
        return true;
    }
    bool load(const std::vector<uint8_t>& bytes,bool vcs) {
        groups.clear();
        vcsLayout=vcs;

        if(bytes.size()<0x84)return false;
        const auto word=[&](size_t p)->uint32_t {
            if(p>bytes.size()||bytes.size()-p<4)return 0;
            return uint32_t(bytes[p])|(uint32_t(bytes[p+1])<<8)|(uint32_t(bytes[p+2])<<16)|(uint32_t(bytes[p+3])<<24);
        };
        const auto text=[&](size_t p,size_t length) {
            std::string value;
            for(size_t i=0;i<length&&p+i<bytes.size()&&bytes[p+i];++i) {
                if(bytes[p+i]<32||bytes[p+i]>126)return std::string{};
                value.push_back(char(bytes[p+i]));
            }
            return key(value);
        };
        const uint32_t manager=word(0x80);
        const size_t associations=size_t(manager)+200u*0x34u;
        const size_t counts=associations+990u*0x38u;
        if(!manager||counts+12>bytes.size())return false;
        const uint32_t groupCount=word(counts),associationCount=word(counts+4);
        if(!groupCount||groupCount>200||associationCount>990)return false;
        for(uint32_t index=0;index<groupCount;++index) {
            const size_t row=size_t(manager)+size_t(index)*0x34;
            CAnimationGroup group;
            group.name=text(row,24);group.bank=text(row+24,20);
            const uint32_t first=word(row+44),count=word(row+48);
            if(group.name.empty()||group.bank.empty()||uint64_t(first)+count>associationCount)continue;
            for(uint32_t clip=first;clip<first+count;++clip) {
                const size_t entry=associations+size_t(clip)*0x38;
                const auto name=text(entry+4,44);
                if(!name.empty())group.associations.emplace(word(entry),CAnimationAssociation{name,uint16_t(word(entry+52))});
            }
            groups.emplace(index,std::move(group));
        }
        return !groups.empty();
    }

    const CAnimationAssociation* find(uint32_t group,uint32_t id) const {
        const auto found=groups.find(group);
        if(found==groups.end())return nullptr;
        const auto association=found->second.associations.find(id);
        return association==found->second.associations.end()?nullptr:&association->second;
    }
    uint32_t resolve(uint32_t group,uint32_t id,const std::vector<CAnimClip>& clips) const {
        const auto found=groups.find(group);
        if(found==groups.end())return UINT32_MAX;
        const auto association=found->second.associations.find(id);
        if(association==found->second.associations.end())return UINT32_MAX;
        for(const auto& clip:clips)
            if(matchesKey(clip.bankName,found->second.bank)&&matchesKey(clip.name,association->second.name))return clip.index;
        return UINT32_MAX;
    }
};
