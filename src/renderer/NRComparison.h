// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace NrComparison {

constexpr unsigned side=4;
constexpr unsigned sampleCount=side*side;

inline int displayByte(const unsigned char* packed) {
    const uint16_t half=uint16_t(packed[0])|uint16_t(uint16_t(packed[1])<<8u);
    const unsigned exponent=(half>>10u)&31u,fraction=half&1023u;
    if(exponent==31)return -1;
    if(half&0x8000u)return 0;
    if(exponent>=15)return 255;
    const double value=exponent ? std::ldexp(double(1024u+fraction),int(exponent)-25) :
        std::ldexp(double(fraction),-24);
    return int(std::lround(value*255.0));
}

// # Center in each viewport cell, then map its pixel-center back to the source texel sampled by the point sampler. Handles fractional viewports.
inline bool axisSample(unsigned index,float offset,float extent,unsigned texels,unsigned targetLimit,
    unsigned& target,unsigned& source) {
    if(index>=side||texels==0||targetLimit==0||
        !std::isfinite(offset)||!std::isfinite(extent)||extent<=0)return false;
    const double pixel=std::floor(double(offset)+(double(index)+.5)*extent/side);
    if(pixel<0||pixel>=targetLimit)return false;
    const double normalized=(pixel+.5-offset)/extent;
    if(normalized<0||normalized>=1)return false;
    target=unsigned(pixel);
    source=unsigned(normalized*texels);
    if(source>=texels)source=texels-1;
    return true;
}

struct Results {
    int rawChanged=0,rawDisplayChanged=0,rawInvalid=0,presentedChanged=0,presentedPeak=0;

    void measure(const unsigned char* native,const unsigned char* model,const unsigned char* presented) {
        rawChanged+=std::memcmp(native,model,6)!=0;
        int rawDelta=0,presentedDelta=0;
        bool modelValid=true;
        int reference[3]{},candidate[3]{};
        bool referenceValid=true;
        for(unsigned channel=0;channel<3;++channel) {
            reference[channel]=displayByte(native+channel*2);
            candidate[channel]=displayByte(model+channel*2);
            referenceValid=referenceValid&&reference[channel]>=0;
            modelValid=modelValid&&candidate[channel]>=0;
        }
        rawInvalid+=!modelValid;
        for(unsigned channel=0;channel<3;++channel) {
            const int level=referenceValid?reference[channel]:0;
            const int rawDifference=modelValid?std::abs(candidate[channel]-level):0;
            if(rawDifference>rawDelta)rawDelta=rawDifference;
            const int visibleDifference=presented?std::abs(int(presented[channel])-level):0;
            if(visibleDifference>presentedDelta)presentedDelta=visibleDifference;
        }
        // # A half-precision bit change is not necessarily a display change. Two 8-bit levels avoid classifying a rounding difference as a change.
        rawDisplayChanged+=rawDelta>=2;
        presentedChanged+=presentedDelta>=2;
        if(presentedDelta>presentedPeak)presentedPeak=presentedDelta;
    }
};

} // namespace NrComparison
