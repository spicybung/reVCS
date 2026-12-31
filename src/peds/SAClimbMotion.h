// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/animation/AnimManager.h"
#include "PlayerMovement.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

inline bool ValidateSaClimbBank(CAnimFile& animation,std::string& error) {
    using Action=eExtendedAction;
    for(const auto action:{Action::ClimbJump,Action::ClimbIdle,Action::ClimbPull,Action::ClimbStand,
        Action::ClimbFinish,Action::ClimbVault,Action::ClimbVaultFinish}) {
        const std::string name=ExtendedActionClip(action);
        const auto& clips=animation.clips();
        const auto clip=std::find_if(clips.begin(),clips.end(),
            [&](const CAnimClip& entry){return entry.name==name;});
        if(clip==clips.end()||!animation.setActiveClipIndex(clip->index)||!animation.hasDecodedMotion()) {
            error="The wall-climb animation bank is missing a decoded "+name+" clip.";
            return false;
        }
    }
    return true;
}

inline float SaClimbRootProgress(CAnimFile& animation,
    eExtendedAction action,float seconds) {
    const bool vertical=action==eExtendedAction::ClimbPull ||
        action==eExtendedAction::ClimbStand;
    if(!vertical && action!=eExtendedAction::ClimbVault)
        return std::numeric_limits<float>::quiet_NaN();
    if(!std::isfinite(seconds))return std::numeric_limits<float>::quiet_NaN();
    const std::string name=ExtendedActionClip(action);
    for(const auto& clip:animation.clips()) {
        if(clip.name!=name)continue;
        if(!animation.setActiveClipIndex(clip.index))break;
        for(const auto& track:animation.tracks()) {
            if(track.boneId!=0 || !(track.channelFlags&2u) || track.keys.size()<2)continue;
            const auto component=[&](const CAnimKey& key) {return vertical?key.tz:key.ty;};
            const float first=component(track.keys.front()),last=component(track.keys.back());
            if(!std::isfinite(first) || !std::isfinite(last) || std::fabs(last-first)<.001f)break;
            const float time=std::clamp(seconds,0.0f,clip.duration);
            if(time>=clip.duration)return 1.0f;
            const auto right=std::upper_bound(track.keys.begin(),track.keys.end(),time,
                [](float value,const CAnimKey& key) {return value<key.time;});
            float value=first;
            if(right==track.keys.end())value=last;
            else if(right!=track.keys.begin()) {
                const auto& left=*(right-1);
                const float weight=right->time>left.time?
                    std::clamp((time-left.time)/(right->time-left.time),0.0f,1.0f):0;
                value=component(left)+(component(*right)-component(left))*weight;
            }
            return std::clamp((value-first)/(last-first),0.0f,1.0f);
        }
        break;
    }
    return std::numeric_limits<float>::quiet_NaN();
}

inline CVector SaCrouchRollRootDelta(CAnimFile& animation,
    eExtendedAction action,float begin,float end) {
    if(action!=eExtendedAction::CrouchRollLeft&&
        action!=eExtendedAction::CrouchRollRight)return {};
    if(!std::isfinite(begin)||!std::isfinite(end)||end<=begin)return {};
    for(const auto& clip:animation.clips()) {
        if(clip.name!=ExtendedActionClip(action))continue;
        if(!animation.setActiveClipIndex(clip.index))break;
        for(const auto& track:animation.tracks()) {
            if(track.boneId!=0||!(track.channelFlags&2u)||track.keys.size()<2)continue;
            const auto sample=[&](float seconds) {
                const float time=std::clamp(seconds,0.0f,clip.duration);
                const auto point=[](const CAnimKey& key) {
                    return CVector{key.tx,key.ty,key.tz};
                };
                if(time>=clip.duration)return point(track.keys.back());
                const auto right=std::upper_bound(track.keys.begin(),track.keys.end(),time,
                    [](float value,const CAnimKey& key) {return value<key.time;});
                if(right==track.keys.begin())return point(track.keys.front());
                if(right==track.keys.end())return point(track.keys.back());
                const auto& left=*(right-1);
                const float weight=right->time>left.time?
                    std::clamp((time-left.time)/(right->time-left.time),0.0f,1.0f):0;
                return CVector{left.tx+(right->tx-left.tx)*weight,
                    left.ty+(right->ty-left.ty)*weight,left.tz+(right->tz-left.tz)*weight};
            };
            const auto first=sample(begin),last=sample(end);
            return {last.x-first.x,last.y-first.y,last.z-first.z};
        }
        break;
    }
    return {};
}
