// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace RetailDebugMenu {
struct Entry {
    uint32_t thread=0;
    size_t buttons=0;
};

// # Follow the retail launcher and check the controller test inside DEBMENU.
inline Entry locate(const std::vector<uint8_t>& bytes,size_t begin,bool vcs) {
    if(bytes.size()<8)return {};
    auto label=[&](size_t pos) {
        uint64_t value=0;
        for(unsigned i=0;i<4;++i)value|=uint64_t(bytes[pos+i])<<(8*i);
        return value+8;
    };
    const size_t end=label(0);
    if(end>bytes.size()||begin>=end)return {};
    const std::vector<uint8_t> name=std::vector<uint8_t>{0x38,2,10,'D','E','B','M','E','N','U',0};
    const uint8_t key=0x7f;
    const std::vector<uint8_t> chord={key,0,1,7,9,key,0,1,7,17,key,0,1,7,6};
    Entry result;
    for(size_t pos=begin;pos+8<=end;++pos) {
        if(bytes[pos]!=(0x24)||bytes[pos+1]||bytes[pos+2]!=6||bytes[pos+7])continue;
        const auto start=label(pos+3);
        if(start<begin||start+name.size()>end||!std::equal(name.begin(),name.end(),bytes.begin()+start))continue;
        const auto limit=bytes.begin()+std::min<size_t>(end,start+1024);
        auto scan=bytes.begin()+start+name.size();
        {
            const std::vector<uint8_t> call={0x7b,3,0,0,26,6};
            auto site=std::search(scan,limit,call.begin(),call.end());
            if(limit-site<10)continue;
            const auto test=label(size_t(site-bytes.begin())+6);
            if(test<begin||test+4+chord.size()>end||bytes[test]!=0x78||bytes[test+1]||
                bytes[test+2]!=7||bytes[test+3]!=4)continue;
            scan=bytes.begin()+test+4;
            if(!std::equal(chord.begin(),chord.end(),scan))continue;
        }
        if(result.thread&&result.thread!=start)return {};
        result={uint32_t(start),size_t(scan-bytes.begin())};
    }
    return result;
}

// # Only the three original pad reads see the press. The release loop sees live input.
inline bool press(size_t& buttons,size_t pc,int pad,int key) {
    if(!buttons||pad!=0)return false;
    if((pc==buttons+5&&key==9)||(pc==buttons+10&&key==17))return true;
    if(pc!=buttons+15||key!=6)return false;
    buttons=0;
    return true;
}
}
