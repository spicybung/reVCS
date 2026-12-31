// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>
#include <algorithm>

namespace XmasSnowman {
constexpr uint64_t ScriptKey=uint64_t(1)<<63;
inline uint64_t scriptKey(int32_t handle) { return ScriptKey|uint32_t(handle); }

struct Melt {
    float x=0,y=0,z=0,heading=0;
    int32_t area=0;
    bool paid=false;

    template<class Archive> void saveState(Archive& archive) {
        archive(x,y,z,heading,area,paid);
    }
};
struct State {
    std::map<uint64_t,Melt> melted;
    std::vector<Melt> pendingRemoved;
    uint64_t revision=0;
    void retireScript(int32_t handle) {
        const auto found=melted.find(scriptKey(handle));
        if(found==melted.end())return;
        if(!found->second.paid)pendingRemoved.push_back(found->second);
        melted.erase(found);
        ++revision;
    }
    bool pending=false;
    template<class Archive> void saveState(Archive& archive) {
        archive(melted,pendingRemoved);
        if(archive.reading) {
            ++revision;
            pending=!pendingRemoved.empty()||std::any_of(melted.begin(),melted.end(),[](const auto& item){return !item.second.paid;});
        }
    }
    bool valid() const {
        for(const auto& item:melted) {
            const auto& m=item.second;
            if(!std::isfinite(m.x)||!std::isfinite(m.y)||!std::isfinite(m.z)||
                !std::isfinite(m.heading)||m.area<0||m.area>255)return false;
            if(item.first&ScriptKey) {
                if((item.first&~ScriptKey)>INT32_MAX||!(item.first&~ScriptKey))return false;
            } else if((item.first>>32)!=0x24u&&(item.first>>32)!=0x2cu)return false;
        }
        return true;
    }
};
}
