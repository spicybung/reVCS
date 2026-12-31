// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/media/Media.h"
#include "SpeechPitch.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace VcsSeveredVoice {
inline constexpr unsigned DurationMs=180;
inline constexpr unsigned FadeMs=15;

// # Native voice banks can contain silence ahead of the recorded reaction.
inline void cut(std::vector<int16_t>& pcm,unsigned sampleRate,unsigned channels) {
    if(!sampleRate || !channels) {
        pcm.clear();
        return;
    }
    const size_t total=pcm.size()/channels;
    const size_t framesPerMs=std::max<size_t>(1,sampleRate/1000);
    size_t audible=0,consecutive=0;
    for(size_t frame=0;frame<total;++frame) {
        int amplitude=0;
        for(unsigned channel=0;channel<channels;++channel)
            amplitude=std::max(amplitude,std::abs(int(pcm[frame*channels+channel])));
        consecutive=amplitude>=96?consecutive+1:0;
        if(consecutive>=std::max<size_t>(2,framesPerMs/4)) {
            audible=frame+1-consecutive;
            break;
        }
    }
    const size_t leading=audible>3*framesPerMs?audible-3*framesPerMs:0;
    const size_t frames=std::min(total-leading,size_t(sampleRate)*DurationMs/1000);
    if(leading)
        std::move(pcm.begin()+leading*channels,pcm.begin()+(leading+frames)*channels,pcm.begin());
    pcm.resize(frames*channels);
    const size_t fade=std::min(frames,std::max<size_t>(1,size_t(sampleRate)*FadeMs/1000));
    for(size_t index=0;index<fade;++index) {
        const float gain=float(fade-1-index)/float(std::max<size_t>(1,fade-1));
        for(unsigned channel=0;channel<channels;++channel) {
            auto& value=pcm[(frames-fade+index)*channels+channel];
            value=int16_t(std::lround(float(value)*gain));
        }
    }
}

// # Both hosts build this on their decode thread before submitting one positioned sound.
inline void compose(CMediaClip& voice,const CMediaClip* box,bool highVoice,
    float voiceGain=1.0f,float boxGain=1.0f) {
    constexpr unsigned rate=32000;
    cut(voice.pcm,voice.sampleRate,voice.channels);
    std::vector<int16_t> output;
    const auto append=[&](const CMediaClip& source,float gain,bool vocal) {
        if(!source.sampleRate || (source.channels!=1 && source.channels!=2))return;
        const size_t frames=source.pcm.size()/source.channels;
        if(!frames)return;
        const size_t count=size_t((uint64_t(frames)*rate+source.sampleRate/2)/source.sampleRate);
        const size_t fade=std::min(count,size_t(rate)*FadeMs/1000);
        CSpeechPitch effect;
        output.reserve(output.size()+count*2);
        for(size_t i=0;i<count;++i) {
            const uint64_t position=uint64_t(i)*source.sampleRate;
            const size_t first=std::min(size_t(position/rate),frames-1);
            const size_t second=std::min(first+1,frames-1);
            const float blend=float(position%rate)/rate;
            float stereo[2];
            for(size_t channel=0;channel<2;++channel) {
                const size_t ch=source.channels==1?0:channel;
                const float a=source.pcm[first*source.channels+ch];
                stereo[channel]=a+(source.pcm[second*source.channels+ch]-a)*blend;
            }
            float level=gain;
            if(vocal && highVoice) {
                effect.process(stereo[0],stereo[1],rate,true);
                if(i+fade>=count)level*=float(count-i-1)/float(std::max<size_t>(1,fade-1));
            }
            for(float value:stereo)
                output.push_back(int16_t(std::clamp(std::lround(value*level),-32768L,32767L)));
        }
    };
    append(voice,voiceGain,true);
    if(box)append(*box,boxGain,false);
    voice.pcm=std::move(output);
    voice.channels=2;
    voice.sampleRate=rate;
    voice.loopStartFrame=voice.loopEndFrame=-1;
    voice.durationSeconds=double(voice.pcm.size())/(rate*2);
}

inline float pan(float dx,float dy,float lookX,float lookY) {
    const float headingLength=std::hypot(lookX,lookY);
    if(headingLength<0.001f)return 0;
    const float distance=std::max(1.0f,std::hypot(dx,dy));
    return std::clamp((dx*lookY-dy*lookX)/(distance*headingLength),-1.0f,1.0f);
}
}
