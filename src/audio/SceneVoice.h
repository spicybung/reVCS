// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "RiderVoice.h"
#include "SpeechPitch.h"
#include <atomic>
#include <memory>
#include <utility>
#include <vector>

struct CDialogueCue {
    uint32_t start=0,end=0;
    bool victor=false;
};
using Dialogue=std::vector<CDialogueCue>;

struct CSceneSpeech {
    explicit CSceneSpeech(Dialogue lines): cues(std::move(lines)) {}
    const Dialogue cues;
    std::atomic<unsigned> flags{0};
    void enable(bool rider,bool tiny) {
        flags.store((rider?1u:0u)|(tiny?2u:0u),std::memory_order_relaxed);
    }
};

class CSceneVoice {
    std::shared_ptr<CSceneSpeech> speech;
    CSpeechPitch tinyVoice;
    CRiderVoice riderVoice;
    uint64_t frame=0;
    size_t index=0;
    unsigned rate=0,mode=0;
    float previous=0,highpass=0,body=0,level=0,sideLevel=0;
    float dcAlpha=0,toneAlpha=0,attack=0,release=0;

    void clearLayers() {
        tinyVoice.reset();
        riderVoice.reset(rate);
        previous=highpass=body=level=sideLevel=0;
        mode=0;
    }
public:
    CSceneVoice(std::shared_ptr<CSceneSpeech> settings,uint32_t hz,uint32_t start=0):
        speech(std::move(settings)) { reset(hz,start); }
    CSceneVoice(Dialogue lines,uint32_t hz,uint32_t start=0):
        CSceneVoice(std::make_shared<CSceneSpeech>(std::move(lines)),hz,start) {}
    void reset(uint32_t hz,uint32_t startMilliseconds) {
        rate=std::max(1u,hz);
        frame=uint64_t(startMilliseconds)*rate;
        index=0;
        dcAlpha=std::exp(-6.2831853f*78.f/rate);
        toneAlpha=1.f-std::exp(-6.2831853f*4600.f/rate);
        attack=1.f-std::exp(-1.f/(.003f*rate));
        release=1.f-std::exp(-1.f/(.032f*rate));
        clearLayers();
    }
    void enable(bool rider,bool tiny) { speech->enable(rider,tiny); }

    // # Follow the output sample clock. Streaming prefetch and paused wall time do not count.
    void process(float& left,float& right) {
        const auto& lines=speech->cues;
        const auto time=frame;
        frame+=1000;
        while(index<lines.size()&&time>=uint64_t(lines[index].end)*rate) {
            if(mode)clearLayers();
            ++index;
        }
        if(index==lines.size())return;
        const auto& line=lines[index];
        const auto begin=uint64_t(line.start)*rate;
        if(time<begin)return;
        const unsigned active=speech->flags.load(std::memory_order_relaxed)&(line.victor?3u:2u);
        if(active!=mode) {
            clearLayers();
            mode=active;
        }
        if(!active)return;

        // # Both retail encodes carry centred dialogue in a stereo scene mix. Modify only the voice band of the centre and preserve the stereo difference.
        const float centre=.5f*(left+right);
        highpass=dcAlpha*(highpass+centre-previous);
        previous=centre;
        body+=toneAlpha*(highpass-body);
        const auto follow=[&](float& value,float input) {
            const float magnitude=std::fabs(input);
            value+=(magnitude>value?attack:release)*(magnitude-value);
        };
        follow(level,body);
        follow(sideLevel,.5f*(left-right));
        const float clarity=std::clamp((level-1.25f*sideLevel-.004f)*48.f,0.f,1.f);
        float voice=body,mirror=voice;
        if(active&2u)tinyVoice.process(voice,mirror,rate,true);
        if(active&1u)riderVoice.process(voice,mirror);
        const auto until=uint64_t(line.end)*rate-time;
        const float fade=std::min(1.f,float(std::min(time-begin,until))/(12.f*rate));
        const float change=(voice-body)*clarity*fade;
        const float offset=std::clamp(change,-1.f-std::min(left,right),1.f-std::max(left,right));
        left+=offset;
        right+=offset;
    }
};
