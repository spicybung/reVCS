// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "NativeSpeech.h"
#include "src/core/NativeRandom.h"
#include "SpeechAudio.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

constexpr uint16_t NoCharacterSpeech=0xEF;
constexpr uint64_t PlayerSpeechIdentity=1;

inline bool CharacterVoiceAvailable(bool vcs,bool enabled,bool alive,uint16_t event) {
    return enabled && (alive || event==(0x66));
}

inline bool CarjackSpeechEvent(bool vcs, uint16_t event) {
    return event == 0x78 || event == 0x7A;
}

inline uint64_t NewCharacterSpeechIdentity() {
    static std::atomic<uint64_t> next{2};
    return next.fetch_add(1,std::memory_order_relaxed);
}

struct CCharacterSpeechTiming {
    uint32_t nextDelay,nextRandom,repeatDelay,repeatRandom,sharedDelay;
};
inline constexpr std::array<CCharacterSpeechTiming,58> VcsCharacterSpeechTiming={{
#include "SpeechTiming.h"
}};

struct CCharacterSpeechQueue {
    uint16_t pending=NoCharacterSpeech,lastEvent=NoCharacterSpeech;
    uint32_t lastStarted=0,nextAllowed=0;
};
struct CCharacterSpeechGlobal {
    std::array<uint32_t,58> nextAllowed{};
    uint32_t random=1;
    uint32_t nextRandom() { return VcsNativeRandom(random); }
};
struct CCharacterSpeechState : CSpeechState {
    CCharacterSpeechQueue queue;
    int pendingAudioSample=-1;
    uint16_t pendingAudioEvent=NoCharacterSpeech;
    uint32_t pendingAudioFrequency=0;

    bool admitPlayerSpeech(bool vcs, uint16_t event) {
        return playerGate(event);
    }
};
struct CCharacterSpeechService {
    bool suppressedAnimation=false,suppressedPedType=false,burning=false;
    bool fireSpeechDisabled=false,player=false;
};
struct CCharacterSpeechCamera {
    std::array<float,3> previous{};
    float accumulatedDistance=0,averageDisplacement=0;
    uint32_t previousTime=0,elapsedMilliseconds=0;
    unsigned updates=0;
    bool initialized=false,timed=false;

    void update(float x,float y,float z) {
        if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))return;
        if(!initialized||timed) {
            previous={x,y,z};initialized=true;timed=false;
            accumulatedDistance=averageDisplacement=0;updates=0;
            return;
        }
        const float distance=std::hypot(x-previous[0],y-previous[1],z-previous[2]);
        previous={x,y,z};
        accumulatedDistance+=distance;
        if(++updates==4) {
            averageDisplacement=accumulatedDistance*.25f;
            accumulatedDistance=0;updates=0;
        }
    }
    void update(float x,float y,float z,uint32_t milliseconds) {
        if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))return;
        const uint32_t elapsed=milliseconds-previousTime;
        if(!initialized||!timed||elapsed>1000) {
            previous={x,y,z};previousTime=milliseconds;initialized=timed=true;
            accumulatedDistance=averageDisplacement=0;elapsedMilliseconds=updates=0;
            return;
        }
        if(elapsed==0)return;
        const float distance=std::hypot(x-previous[0],y-previous[1],z-previous[2]);
        previous={x,y,z};previousTime=milliseconds;
        accumulatedDistance+=distance;elapsedMilliseconds+=elapsed;
        // # Retail averages four 30 Hz camera steps. Scale the measured path to one native step when the renderer runs at a different frame rate.
        if(elapsedMilliseconds>=133) {
            averageDisplacement=accumulatedDistance*(1000.0f/(30.0f*float(elapsedMilliseconds)));
            accumulatedDistance=0;elapsedMilliseconds=0;
        }
    }
};

inline bool VcsCharacterSpeechCameraAllows(uint16_t event,float displacement) {
    if(event<0x66||event>0x9F)return false;
    if(displacement>1.65f)return (event>=0x67&&event<0x6A)||event==0x9E;
    if(displacement>1.25f)return event<0x6A||event==0x88||event==0x8D||event==0x9E;
    if(displacement>.9f) {
        switch(event) {
        case 0x66:case 0x67:case 0x68:case 0x69:case 0x6B:case 0x77:
        case 0x88:case 0x8D:case 0x8F:case 0x90:case 0x91:case 0x9E:return true;
        default:return false;
        }
    }
    return true;
}
inline uint32_t CharacterSpeechJitter(uint32_t random,uint32_t bound) {
    return uint32_t(uint64_t(random&0x7FFFFFFFu)*bound>>31);
}
template<class Random>
bool QueueVcsCharacterSpeech(CCharacterSpeechQueue& queue,uint16_t event,
    uint32_t now,float pedZ,float cameraZ,float displacement,Random&& random) {
    if(!VcsCharacterSpeechCameraAllows(event,displacement)||pedZ>cameraZ+3.0f||event>=queue.pending)
        return false;
    if(event==queue.lastEvent&&event!=0x66) {
        const auto& timing=VcsCharacterSpeechTiming[event-0x66];
        const uint32_t threshold=queue.lastStarted+timing.repeatDelay+
            CharacterSpeechJitter(random(),timing.repeatRandom);
        if(now<threshold)return false;
    }
    queue.pending=event;return true;
}
template<class Random>
int ServiceVcsCharacterSpeech(CCharacterSpeechQueue& queue,
    CCharacterSpeechGlobal& global,uint32_t now,const CCharacterSpeechService& context,Random&& random) {
    if(context.suppressedAnimation||context.suppressedPedType)return -1;
    if(context.burning&&!context.fireSpeechDisabled)queue.pending=0x6B;
    if(queue.pending==NoCharacterSpeech)return -1;
    if(queue.pending==0x66)queue.nextAllowed=now-1u;
    if(!(queue.nextAllowed<now))return -1;
    const uint16_t event=queue.pending;
    queue.pending=NoCharacterSpeech;
    if(event<0x66||event>0x9F)return -1;
    const size_t index=event-0x66;
    if(!(global.nextAllowed[index]<now))return -1;
    const auto& timing=VcsCharacterSpeechTiming[index];
    queue.lastStarted=now;
    queue.nextAllowed=now+timing.nextDelay+CharacterSpeechJitter(random(),timing.nextRandom);
    if(event==0x7F&&context.player)queue.nextAllowed+=2000;
    global.nextAllowed[index]=now+timing.sharedDelay;
    queue.lastEvent=event;return event;
}
inline int CharacterDamageSpeech(bool vcs,int32_t weapon,bool fatal) {
    if(fatal)return int(eSpeechEvent::Death);
    return weapon==(47)?0x69:0;
}
inline bool CharacterSpeechAnimationSuppressed(int32_t animation) {
    return animation==0x135||animation==0x139||animation==0x137;
}
