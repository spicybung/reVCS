// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// # Parallel pitch layers stay on the original dialogue clock. Each voice owns its delay line.
class CRiderVoice {
    using Stereo=std::array<float,2>;
    static constexpr unsigned capacity=8192,mask=capacity-1;
    std::array<Stereo,capacity> history{};
    Stereo filtered{},dc{};
    unsigned write=0,available=0;
    float lowPhase=0,shadowPhase=.21f,window=0,lowStep=0,shadowStep=0;
    float cutoff=0,rumble=0,offset=0;
    Stereo delayed(float samples) const {
        const unsigned whole=unsigned(samples);
        if(whole+1>=available)return {};
        const auto& a=history[(write-whole)&mask];
        const auto& b=history[(write-whole-1)&mask];
        const float f=samples-float(whole);
        return {a[0]+(b[0]-a[0])*f,a[1]+(b[1]-a[1])*f};
    }
    Stereo layer(float& phase,float step,float latency) const {
        const float other=phase<.5f?phase+.5f:phase-.5f;
        const auto a=delayed(latency+window*phase);
        const auto b=delayed(latency+window*other);
        float weight=1.f-std::abs(phase*2.f-1.f);
        weight=weight*weight*(3.f-2.f*weight);
        phase+=step;
        if(phase>=1.f)phase-=1.f;
        return {b[0]+(a[0]-b[0])*weight,b[1]+(a[1]-b[1])*weight};
    }
public:
    explicit CRiderVoice(uint32_t rate=48000) {reset(rate);}
    void reset(uint32_t rate) {
        const float hz=float(std::clamp(rate,8000u,96000u));
        write=available=0;
        filtered=dc={};
        lowPhase=0;
        shadowPhase=.21f;
        window=.043f*hz;
        offset=.019f*hz;
        lowStep=(1.f-.70710678f)/window;
        shadowStep=.5f/window;
        cutoff=1.f-std::exp(-6.2831853f*3400.f/hz);
        rumble=1.f-std::exp(-6.2831853f*58.f/hz);
    }
    void process(float& left,float& right) {
        history[write]={left,right};
        if(available<capacity)++available;
        const auto deep=layer(lowPhase,lowStep,.34f*offset);
        const auto shadow=layer(shadowPhase,shadowStep,offset);
        const auto echo=delayed(3.7f*offset);
        const float fade=std::min(1.f,float(available)/window);
        const auto output=[&](unsigned c,float dry) {
            const float body=.58f*deep[c]+.31f*shadow[c]+.105f*echo[c];
            filtered[c]+=cutoff*(body-filtered[c]);
            dc[c]+=rumble*(filtered[c]-dc[c]);
            const float throat=filtered[c]-dc[c];
            const float wet=1.32f*throat/(1.f+.92f*std::abs(throat));
            const float combined=dry*(1.f-.29f*fade)+wet;
            const float peak=std::abs(combined);
            if(peak<=.82f)return combined;
            const float excess=peak-.82f;
            return std::copysign(.82f+.18f*excess/(.18f+excess),combined);
        };
        left=output(0,left);
        right=output(1,right);
        write=(write+1)&mask;
    }
};
