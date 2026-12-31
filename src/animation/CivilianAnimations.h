// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "RageIvIfp.h"

struct CCivilianAnimations {
    std::array<CPlayerRunClip,2> walks;
    std::array<CPlayerRunClip,3> endings;
    std::array<std::vector<CAnimTrack>,2> freeArms;
    float chatDuration=0;

    bool available() const {return chatDuration>0;}

    bool load(const std::filesystem::path& path) {
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        if(!file)return false;
        const std::streamoff size=file.tellg();
        if(size<36||size>256*1024)return false;
        std::vector<uint8_t> bytes(static_cast<size_t>(size));
        file.seekg(0);
        if(!file.read(reinterpret_cast<char*>(bytes.data()),size))return false;
        VcsRageIV::Clips clips;
        for(auto name:{"walk_civi","woman_walknorm","idle_chat","endchat_01","endchat_02","endchat_03"})
            clips.try_emplace(name);
        if(!VcsRageIV::Reader(bytes).decodeSubset("couples",clips))return false;
        for(const auto& entry:clips) {
            const auto& clip=entry.second;
            for(unsigned bone:{22u,23u,24u,32u,33u,34u})if(!clip.track(bone))return false;
        }
        if(clips.at("walk_civi").stride<=0||clips.at("woman_walknorm").stride<=0)return false;
        walks[0]=std::move(clips.at("walk_civi"));
        walks[1]=std::move(clips.at("woman_walknorm"));
        endings[0]=std::move(clips.at("endchat_01"));
        endings[1]=std::move(clips.at("endchat_02"));
        endings[2]=std::move(clips.at("endchat_03"));
        const auto& chat=clips.at("idle_chat");
        chatDuration=chat.duration;
        freeArms={};
        for(const auto& track:chat.tracks) {
            if(track.boneId>=21&&track.boneId<=25)freeArms[0].push_back(track);
            if(track.boneId>=31&&track.boneId<=35)freeArms[1].push_back(track);
        }
        return true;
    }
};
