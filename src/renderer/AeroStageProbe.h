// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "NRComparison.h"
#include <array>
#include <cmath>
#include <string>

namespace VcsAeroStageProbe {
using Rgb=std::array<int,3>;
inline constexpr unsigned side=NrComparison::side;
inline constexpr unsigned samples=side*side;

inline std::string depthSummary(const unsigned char* bytes) {
    unsigned nearCount=0,geometryCount=0,invalid=0;
    for(unsigned i=0;i<samples;++i) {
        const auto* alpha=bytes+i*8+6;
        const unsigned packed=unsigned(alpha[0])|(unsigned(alpha[1])<<8u);
        const unsigned exponent=(packed>>10u)&31u;
        if(exponent==31u||(packed&0x8000u)) {++invalid;continue;}
        const float depth=exponent?std::ldexp(float(1024u+(packed&1023u)),int(exponent)-25):
            std::ldexp(float(packed&1023u),-24);
        nearCount+=depth<=20.f;
        geometryCount+=depth<59999.f;
    }
    std::string result=std::to_string(nearCount)+" within 20 m, "+std::to_string(geometryCount)+
        "/"+std::to_string(samples)+" non-sky";
    if(invalid)result+=", "+std::to_string(invalid)+" invalid";
    return result;
}

inline Rgb pixel(const unsigned char* data,bool half) {
    Rgb result{};
    for(unsigned channel=0;channel<3;++channel)
        result[channel]=half?NrComparison::displayByte(data+channel*2):int(data[channel]);
    return result;
}

inline std::string summarize(const unsigned char* bytes,bool half) {
    std::array<Rgb,samples> colors{};
    unsigned invalid=0,best=0,maxPeers=0;
    for(unsigned i=0;i<samples;++i) {
        colors[i]=pixel(bytes+i*(half?8:4),half);
        invalid+=colors[i][0]<0||colors[i][1]<0||colors[i][2]<0;
    }
    for(unsigned i=0;i<samples;++i) {
        const auto& a=colors[i];
        if(a[0]<0||a[1]<0||a[2]<0)continue;
        unsigned peers=0;
        for(const auto& b:colors) {
            bool match=true;
            for(unsigned c=0;c<3;++c)match=match&&b[c]>=0&&std::abs(a[c]-b[c])<=3;
            peers+=match;
        }
        if(peers>maxPeers) {maxPeers=peers;best=i;}
    }
    std::string result=maxPeers?
        std::to_string(colors[best][0])+"/"+std::to_string(colors[best][1])+"/"+std::to_string(colors[best][2])+
            " ("+std::to_string(maxPeers)+"/"+std::to_string(samples)+" similar)":"no finite samples";
    if(invalid)result+="; "+std::to_string(invalid)+" invalid";
    return result;
}
}
