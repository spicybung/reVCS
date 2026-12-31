// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "AnimManager.h"
#include <algorithm>
#include <array>
#include <cmath>

struct CPlayerRunClip {
    float duration=0;
    float stride=0,phaseOffset=0;

    float secondsAt(float phase) const {
        const float cycle=phase+phaseOffset;
        return (cycle-std::floor(cycle))*duration;
    }
    std::vector<CAnimTrack> tracks;
    std::array<unsigned,56> indices{};

    const CAnimTrack* track(uint32_t bone) const {
        if(bone>=indices.size()||indices[bone]==0)return nullptr;
        return &tracks[indices[bone]-1];
    }
};

struct CPlayerRunBank {
    inline static constexpr std::array<const char*,8> names{
        "run_forward","run_backward","run_left","run_right",
        "sprint_forward","sprint_backward","sprint_left","sprint_right"
    };
    CAnimFile animation;
    CPlayerRunClip forwardWalk;
    std::array<CPlayerRunClip,names.size()> clips{};

    std::array<CPlayerRunClip,3> directionalWalk{};
    bool rageGait=false;

    const CPlayerRunClip* walkFor(unsigned direction) const {
        if(direction>directionalWalk.size())return nullptr;
        const auto& clip=direction?directionalWalk[direction-1]:forwardWalk;
        return clip.duration>0?&clip:nullptr;
    }

    bool available() const {
        return std::any_of(clips.begin(),clips.end(),[](const auto& clip){return clip.duration>0;});
    }

    bool validate(bool vcs,std::string& error) {
        clips={};
        forwardWalk={};
        directionalWalk={};
        rageGait=false;
        const uint32_t idFlag=8u;
        for(const auto& source:animation.clips()) {
            const auto name=std::find(names.begin(),names.end(),source.name);
            if(name==names.end()||!std::isfinite(source.duration)||source.duration<=0||
                !animation.setActiveClipIndex(source.index)||!animation.hasDecodedMotion())continue;
            CPlayerRunClip motion;
            for(const auto& track:animation.tracks()) {
                if(!(track.channelFlags&idFlag)||!(track.channelFlags&1u)||
                    track.boneId>=motion.indices.size()||motion.indices[track.boneId]||track.keys.empty())continue;
                motion.tracks.push_back(track);
                motion.indices[track.boneId]=unsigned(motion.tracks.size());
            }
            if(!motion.track(41)||!motion.track(51))continue;
            motion.duration=source.duration;
            clips[size_t(name-names.begin())]=std::move(motion);
        }
        if(!available()) {
            error="No player running or sprinting clips could be read for this game.";
            return false;
        }
        error.clear();
        return true;
    }

    const CPlayerRunClip* select(bool sprint,bool sideways,float amount) const {
        const size_t direction=sideways?(amount<0?2u:3u):(amount<0?1u:0u);
        const auto& clip=clips[(sprint?4u:0u)+direction];
        return clip.duration>0?&clip:nullptr;
    }
};
