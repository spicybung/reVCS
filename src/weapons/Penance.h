// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/animation/PlayerReactions.h"
#include "src/audio/CharacterAudio.h"
#include <algorithm>
#include <cmath>

struct CPenance {
    static constexpr float ignition=.85f;
    static constexpr float fullHeat=1.5f;
    static constexpr float hold=1.f;
    static constexpr float cooling=1.72f+hold;
    static constexpr float ash=2.01f+hold;
    static constexpr float reveal=2.12f+hold;
    static constexpr float impact=2.35f+hold;
    int32_t slot=-1;
    bool voiceTriggered=false;
    uint64_t identity=0;
    float start=0;
    bool request=false;
    bool enabled=false;
    bool flameTriggered=false;
    bool screamTriggered=false;

    static float smooth(float value) {
        const float t=std::clamp(value,0.f,1.f);
        return t*t*(3.f-2.f*t);
    }
    template<class Runtime>
    bool active(const Runtime& runtime) const {
        if(!enabled||slot<0||size_t(slot)>=runtime.pedestrians.size()||
            runtime.skidFlameHeightCm<=0||runtime.health<=0||runtime.busted||runtime.wastedActive||
            runtime.occupiedVehicle>=0||runtime.elapsed<start||runtime.elapsed-start>impact+.25f)
            return false;
        const auto& ped=runtime.pedestrians[size_t(slot)];
        const auto& grip=runtime.playerReaction;
        return ped.speechIdentity==identity&&ped.health>0&&ped.scriptHandle<0&&
            grip.action==ePlayerReaction::GrabHold&&
            grip.target.kind==eReactionTargetKind::Ambient&&
            grip.target.handle==slot&&grip.target.model==ped.stats.modelId;
    }
    template<class Runtime>
    bool update(Runtime& runtime,const CReactionTarget& target,bool allowed) {
        if(!allowed||!target.eligible||target.kind!=eReactionTargetKind::Ambient||
            target.handle<0||size_t(target.handle)>=runtime.pedestrians.size()||
            runtime.playerReaction.action!=ePlayerReaction::GrabHold) {
            slot=-1;
        } else if(request&&slot<0) {
            slot=target.handle;
            auto& speaker=runtime.pedestrians[size_t(slot)].speechIdentity;
            if(!speaker)speaker=NewCharacterSpeechIdentity();
            identity=speaker;
            start=runtime.elapsed;
            voiceTriggered=flameTriggered=screamTriggered=false;
        }
        request=false;
        if(!active(runtime))slot=-1;
        return slot>=0;
    }
    template<class Runtime>
    float eyeTime(const Runtime& runtime,size_t index) const {
        if(index>=runtime.pedestrians.size())return 0;
        const auto& ped=runtime.pedestrians[index];
        if(ped.penanceDeath&&ped.health<=0)return impact;
        if(index!=size_t(slot)||!active(runtime))return 0;
        return runtime.elapsed-start;
    }
    template<class Runtime>
    bool hidePlayer(const Runtime& runtime) const {
        if(!active(runtime))return false;
        const float time=runtime.elapsed-start;
        return time>=.65f&&time<reveal;
    }
    template<class Runtime>
    CVector eyePosition(const Runtime& runtime) const {
        const auto& ped=runtime.pedestrians[size_t(slot)];
        auto focus=runtime.playerReaction.target.position;
        if(ped.headValid&&std::isfinite(ped.head.z)&&
           std::hypot(ped.head.x-focus.x,ped.head.y-focus.y)<.6f) {
            focus=ped.head;
            focus.z+=.085f;
        } else focus.z+=1.60f;
        return focus;
    }
    template<class Runtime,class Camera>
    void frame(const Runtime& runtime,Camera& camera) const {
        if(!active(runtime)||camera.deathCameraActive)return;
        const float time=runtime.elapsed-start;
        const float weight=smooth(time/.32f)*(1.f-smooth((time-ash)/(impact-ash)));
        const float push=smooth((time-.32f)/.82f);
        const auto& grip=runtime.playerReaction;
        const float angle=grip.heading*.01745329251994f;
        const float x=std::cos(angle),y=std::sin(angle);
        const auto focus=eyePosition(runtime);
        const float distance=2.05f-1.68f*push;
        const float shoulder=.19f*(1.f-push);
        const auto mix=[weight](float& a,float b){a+=(b-a)*weight;};
        mix(camera.eye.x,focus.x-x*distance-y*shoulder);
        mix(camera.eye.y,focus.y-y*distance+x*shoulder);
        mix(camera.eye.z,focus.z+.14f*(1.f-push));
        mix(camera.target.x,focus.x);mix(camera.target.y,focus.y);mix(camera.target.z,focus.z);
        mix(camera.fieldOfView,60.f-13.f*push);
        camera.aimLocked=true;
        camera.aimTarget=camera.target;
    }
};
